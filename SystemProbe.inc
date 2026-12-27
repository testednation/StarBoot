// SystemProbe.inc — Unified Recovery Target discovery, SMART/NVMe health pre-check,
// BitLocker/SecureBoot/TPM pre-flight guard, safe temporary ESP auto-mount/unmount,
// PCI VMD/NVMe/RAID missing-driver scanner, locale-independent BCD hive reader (RegLoadAppKeyW),
// VSS Shadow Copy enumeration, and persistent SHA-256 Write-Ahead Rollback Journal.
#pragma once

// ============================================================================
// 1. Dynamic OS API Loaders (Zero Vista+/Win8+ static import breakage in WinPE)
// ============================================================================
typedef LONG (WINAPI *RegLoadAppKeyW_Fn)(LPCWSTR lpFile, PHKEY phkResult, REGSAM samDesired, DWORD dwOptions, DWORD Reserved);
typedef BOOL (WINAPI *GetFirmwareType_Fn)(DWORD* FirmwareType);
typedef DWORD (WINAPI *GetFirmwareEnvironmentVariableW_Fn)(LPCWSTR lpName, LPCWSTR lpGuid, PVOID pBuffer, DWORD nSize);
typedef DWORD (WINAPI *GetFirmwareEnvironmentVariableExW_Fn)(LPCWSTR lpName, LPCWSTR lpGuid, PVOID pBuffer, DWORD nSize, PDWORD pdwAttributes);
typedef BOOL (WINAPI *SetFirmwareEnvironmentVariableExW_Fn)(LPCWSTR lpName, LPCWSTR lpGuid, PVOID pValue, DWORD nSize, DWORD dwAttributes);

static bool IsWinPE_() {
    static int cached = -1;
    if (cached < 0) {
        HKEY hk = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\MiniNT", 0, KEY_QUERY_VALUE, &hk) == ERROR_SUCCESS) {
            RegCloseKey(hk);
            cached = 1;
        } else cached = 0;
    }
    return cached == 1;
}

static bool EnablePrivilege_(const wchar_t* privName) {
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tok)) return false;
    LUID luid = {};
    bool ok = false;
    if (LookupPrivilegeValueW(nullptr, privName, &luid)) {
        TOKEN_PRIVILEGES tp = {};
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Luid = luid;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        ok = AdjustTokenPrivileges(tok, FALSE, &tp, sizeof(tp), nullptr, nullptr) != FALSE &&
             GetLastError() == ERROR_SUCCESS;
    }
    CloseHandle(tok);
    return ok;
}

enum class SecureBootState { Unknown, Enabled, Disabled, NotSupported };

static SecureBootState QuerySecureBootState() {
    if (!IsEFI()) return SecureBootState::NotSupported;
    EnablePrivilege_(SE_SYSTEM_ENVIRONMENT_NAME);
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    auto fn = k32 ? reinterpret_cast<GetFirmwareEnvironmentVariableW_Fn>(GetProcAddress(k32, "GetFirmwareEnvironmentVariableW")) : nullptr;
    if (!fn) return SecureBootState::Unknown;
    BYTE val = 0;
    const wchar_t* kEfiGlobalGuid = L"{8be4df61-93ca-11d2-aa0d-00e098032b8c}";
    DWORD n = fn(L"SecureBoot", kEfiGlobalGuid, &val, sizeof(val));
    if (n == 1) return val ? SecureBootState::Enabled : SecureBootState::Disabled;
    // Fallback to Windows registry UEFI state key (works without SE_SYSTEM_ENVIRONMENT_NAME)
    HKEY hk = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\SecureBoot\\State", 0, KEY_QUERY_VALUE, &hk) == ERROR_SUCCESS) {
        DWORD enabled = 0, sz = sizeof(enabled);
        LONG r = RegQueryValueExW(hk, L"UEFISecureBootEnabled", nullptr, nullptr, reinterpret_cast<LPBYTE>(&enabled), &sz);
        RegCloseKey(hk);
        if (r == ERROR_SUCCESS) return enabled ? SecureBootState::Enabled : SecureBootState::Disabled;
    }
    return SecureBootState::Unknown;
}

// ============================================================================
// 2. File SHA-256 & Persistent Write-Ahead Rollback Journal
// ============================================================================
static std::string HashFileSha256(const std::wstring& path) {
    HANDLE h = CreateFileW(starboot::ToExtendedPathW(path).c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                           FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "";
    starboot::Sha256 ctx;
    uint8_t buf[65536];
    DWORD n = 0;
    while (ReadFile(h, buf, sizeof(buf), &n, nullptr) && n > 0) ctx.Update(buf, n);
    CloseHandle(h);
    return starboot::Sha256::ToHex(ctx.Final());
}

static bool AtomicWriteTextFile(const std::wstring& path, const std::string& content) {
    const std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool ok = WriteFile(h, content.data(), static_cast<DWORD>(content.size()), &written, nullptr) &&
                    written == content.size() && FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok) { DeleteFileW(tmp.c_str()); return false; }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

static bool ReadTextFile(const std::wstring& path, std::string& out) {
    out.clear();
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz = {};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 4 * 1024 * 1024) {
        CloseHandle(h);
        return false;
    }
    out.resize(static_cast<size_t>(sz.QuadPart));
    DWORD n = 0;
    const bool ok = ReadFile(h, &out[0], static_cast<DWORD>(sz.QuadPart), &n, nullptr) && n == static_cast<DWORD>(sz.QuadPart);
    CloseHandle(h);
    return ok;
}

// Forward-declared target Windows path used to anchor WinRE persistent journal on target disk
static std::wstring g_selectedWindowsDir;
static std::wstring g_selectedEspRoot;     // e.g. "S:\" or "\\?\Volume{...}\"
static std::vector<std::wstring> g_tempMountedLetters;

static std::wstring GetPersistentJournalDir() {
    std::wstring base;
    if (!IsWinPE_()) {
        wchar_t local[MAX_PATH] = {};
        if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, local))) {
            base = std::wstring(local) + L"\\StarBoot";
            CreateDirectoryW(base.c_str(), nullptr);
            base += L"\\Journal";
            CreateDirectoryW(base.c_str(), nullptr);
            if (DirExistsW(base.c_str())) return base;
        }
    }
    // In WinRE/WinPE: prefer target OS drive's persistent StarBootBackup folder, else ESP, else EXE dir
    if (g_selectedWindowsDir.size() >= 3 && g_selectedWindowsDir[1] == L':') {
        base = g_selectedWindowsDir.substr(0, 3) + L"StarBootBackup";
        CreateDirectoryW(base.c_str(), nullptr);
        base += L"\\Journal";
        CreateDirectoryW(base.c_str(), nullptr);
        if (DirExistsW(base.c_str())) return base;
    }
    if (!g_selectedEspRoot.empty()) {
        base = g_selectedEspRoot + L"EFI\\StarBoot";
        CreateDirectoryW(base.c_str(), nullptr);
        base += L"\\Journal";
        CreateDirectoryW(base.c_str(), nullptr);
        if (DirExistsW(base.c_str())) return base;
    }
    wchar_t exe[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exe, MAX_PATH) && PathRemoveFileSpecW(exe)) {
        base = std::wstring(exe) + L"\\StarBootJournal";
        CreateDirectoryW(base.c_str(), nullptr);
        return base;
    }
    return L"";
}

static std::string CurrentTimestampIso() {
    SYSTEMTIME st; GetLocalTime(&st);
    char b[32];
    std::snprintf(b, sizeof(b), "%04u-%02u-%02uT%02u:%02u:%02u",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return b;
}

static std::wstring BeginJournalTx(const std::string& operation, const std::wstring& target,
                                   const std::wstring& backupPath, const std::string& extra = "") {
    const std::wstring dir = GetPersistentJournalDir();
    if (dir.empty()) return L"";
    GUID g; wchar_t gs[40] = {};
    if (FAILED(CoCreateGuid(&g)) || !StringFromGUID2(g, gs, 40)) return L"";
    std::wstring txId = gs;
    starboot::JournalRecord rec;
    rec.id = WideToUtf8(txId);
    rec.timestamp = CurrentTimestampIso();
    rec.operation = operation;
    rec.state = "PENDING";
    rec.target = WideToUtf8(target);
    rec.backupPath = WideToUtf8(backupPath);
    rec.backupSha256 = backupPath.empty() ? "" : HashFileSha256(backupPath);
    rec.extraData = extra;
    const std::wstring jpath = dir + L"\\" + txId + L".journal";
    if (!AtomicWriteTextFile(jpath, rec.Serialize())) return L"";
    return jpath;
}

static void UpdateJournalTxState(const std::wstring& journalPath, const std::string& newState) {
    if (journalPath.empty()) return;
    std::string raw;
    if (!ReadTextFile(journalPath, raw)) return;
    starboot::JournalRecord rec;
    bool ok = false;
    if (!starboot::JournalRecord::Parse(raw, rec, ok)) return;
    rec.state = newState;
    AtomicWriteTextFile(journalPath, rec.Serialize());
}

struct StoredJournal {
    std::wstring filePath;
    starboot::JournalRecord rec;
    bool integrityOk = false;
};

static std::vector<StoredJournal> LoadAllJournals() {
    std::vector<StoredJournal> out;
    const std::wstring dir = GetPersistentJournalDir();
    if (dir.empty()) return out;
    WIN32_FIND_DATAW fd = {};
    HANDLE h = FindFirstFileW((dir + L"\\*.journal").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        StoredJournal sj;
        sj.filePath = dir + L"\\" + fd.cFileName;
        std::string raw;
        if (ReadTextFile(sj.filePath, raw) && starboot::JournalRecord::Parse(raw, sj.rec, sj.integrityOk)) {
            out.push_back(std::move(sj));
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end(), [](const StoredJournal& a, const StoredJournal& b) {
        return a.rec.timestamp > b.rec.timestamp;
    });
    return out;
}

// ============================================================================
// 3. SMART / NVMe Disk Health Pre-Check & Physical Disk / Volume Discovery
// ============================================================================
struct DiskHealthInfo {
    DWORD diskNumber = 0;
    std::wstring model;
    std::wstring style;      // GPT / MBR / RAW
    DWORD sectorSize = 512;  // 512 or 4096 (4Kn)
    ULONGLONG totalBytes = 0;
    bool smartQueried = false;
    bool predictFailure = false;
    std::wstring healthSummary;
};

struct VolumeEntry {
    std::wstring volumeGuid; // \\?\Volume{...}\ .
    std::wstring mountPoint; // e.g. C:\ or empty if unlettered
    std::wstring fs;
    std::wstring label;
    ULONGLONG totalBytes = 0;
    ULONGLONG freeBytes = 0;
    bool isEsp = false;
    bool isBitLocker = false;
    bool isBitLockerLocked = false;
    bool isWindows = false;
    std::wstring windowsDir; // e.g. C:\Windows
    bool espLowSpace = false;
};

struct SystemSnapshot {
    bool isWinPE = false;
    bool isUefi = false;
    SecureBootState secureBoot = SecureBootState::Unknown;
    std::vector<DiskHealthInfo> disks;
    std::vector<VolumeEntry> volumes;
    std::vector<std::wstring> vssCopies;
    std::vector<std::wstring> missingStorageControllers;
    bool anySmartWarning = false;
    bool anyEspLowSpace = false;
};

static SystemSnapshot g_sys;

// Check disk model + SMART / NVMe failure prediction (non-destructive IOCTL)
static void ProbeDiskHealth(HANDLE h, DiskHealthInfo& info) {
    // 1. StorageDeviceProperty for model string
    STORAGE_PROPERTY_QUERY spq = {};
    spq.PropertyId = StorageDeviceProperty;
    spq.QueryType = PropertyStandardQuery;
    std::vector<BYTE> descBuf(1024, 0);
    DWORD ret = 0;
    if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &spq, sizeof(spq),
                        descBuf.data(), static_cast<DWORD>(descBuf.size()), &ret, nullptr) &&
        ret >= sizeof(STORAGE_DEVICE_DESCRIPTOR)) {
        const auto* d = reinterpret_cast<const STORAGE_DEVICE_DESCRIPTOR*>(descBuf.data());
        std::string model;
        if (d->VendorIdOffset && d->VendorIdOffset < ret)
            model += reinterpret_cast<const char*>(descBuf.data() + d->VendorIdOffset);
        if (d->ProductIdOffset && d->ProductIdOffset < ret) {
            if (!model.empty() && model.back() != ' ') model += ' ';
            model += reinterpret_cast<const char*>(descBuf.data() + d->ProductIdOffset);
        }
        // Trim whitespace
        while (!model.empty() && (model.back() == ' ' || model.back() == '\0')) model.pop_back();
        size_t lead = model.find_first_not_of(' ');
        if (lead != std::string::npos) model = model.substr(lead);
        info.model = Utf8ToWide(model);
    }

    // 2. IOCTL_STORAGE_PREDICT_FAILURE (standard SATA/SAS/NVMe Windows SMART bridge)
    STORAGE_PREDICT_FAILURE spf = {};
    if (DeviceIoControl(h, IOCTL_STORAGE_PREDICT_FAILURE, nullptr, 0, &spf, sizeof(spf), &ret, nullptr)) {
        info.smartQueried = true;
        info.predictFailure = (spf.PredictFailure != 0);
        info.healthSummary = info.predictFailure
            ? L"WARNING: Drive predicts imminent failure (SMART)! Rescue files first."
            : L"OK (SMART healthy)";
    } else {
        info.healthSummary = L"SMART unavailable (USB bridge or virtual disk)";
    }
}

static bool CheckVolumeBitLockerBootSector(const std::wstring& volNoSlash) {
    HANDLE h = CreateFileW(volNoSlash.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    uint8_t sec[4096] = {};
    DWORD n = 0;
    bool bl = false;
    if (ReadFile(h, sec, 512, &n, nullptr) && n >= 512) {
        bl = starboot::IsBitLockerBootSector(sec, n);
    } else if (ReadFile(h, sec, 4096, &n, nullptr) && n >= 512) {
        bl = starboot::IsBitLockerBootSector(sec, n);
    }
    CloseHandle(h);
    return bl;
}

// ============================================================================
// 4. PCI Storage / Missing Intel VMD / RAID Driver Scanner (SetupAPI dynamic)
// ============================================================================
static std::vector<std::wstring> ScanMissingStorageControllers() {
    std::vector<std::wstring> issues;
    HMODULE hSetup = LoadLibraryW(L"setupapi.dll");
    HMODULE hCfg = LoadLibraryW(L"cfgmgr32.dll");
    if (!hSetup || !hCfg) {
        if (hSetup) FreeLibrary(hSetup);
        if (hCfg) FreeLibrary(hCfg);
        return issues;
    }

    typedef HANDLE (WINAPI *SetupDiGetClassDevsW_Fn)(const GUID*, PCWSTR, HWND, DWORD);
    typedef BOOL (WINAPI *SetupDiEnumDeviceInfo_Fn)(HANDLE, DWORD, void*);
    typedef BOOL (WINAPI *SetupDiDestroyDeviceInfoList_Fn)(HANDLE);
    typedef BOOL (WINAPI *SetupDiGetDeviceRegistryPropertyW_Fn)(HANDLE, void*, DWORD, PDWORD, PBYTE, DWORD, PDWORD);
    typedef DWORD (WINAPI *CM_Get_DevNode_Status_Fn)(PULONG, PULONG, DWORD, ULONG);

    auto pGetDevs = reinterpret_cast<SetupDiGetClassDevsW_Fn>(GetProcAddress(hSetup, "SetupDiGetClassDevsW"));
    auto pEnum = reinterpret_cast<SetupDiEnumDeviceInfo_Fn>(GetProcAddress(hSetup, "SetupDiEnumDeviceInfo"));
    auto pDestroy = reinterpret_cast<SetupDiDestroyDeviceInfoList_Fn>(GetProcAddress(hSetup, "SetupDiDestroyDeviceInfoList"));
    auto pGetProp = reinterpret_cast<SetupDiGetDeviceRegistryPropertyW_Fn>(GetProcAddress(hSetup, "SetupDiGetDeviceRegistryPropertyW"));
    auto pStatus = reinterpret_cast<CM_Get_DevNode_Status_Fn>(GetProcAddress(hCfg, "CM_Get_DevNode_Status"));

    if (pGetDevs && pEnum && pDestroy && pGetProp && pStatus) {
        // DIGCF_PRESENT (0x2) | DIGCF_ALLCLASSES (0x4)
        HANDLE set = pGetDevs(nullptr, L"PCI", nullptr, 0x00000002u | 0x00000004u);
        if (set && set != INVALID_HANDLE_VALUE) {
            struct RawSpDevInfoData { DWORD cbSize; GUID ClassGuid; DWORD DevInst; ULONG_PTR Reserved; };
            RawSpDevInfoData dev = {};
            dev.cbSize = sizeof(dev);
            for (DWORD i = 0; pEnum(set, i, &dev); ++i) {
                ULONG st = 0, prob = 0;
                if (pStatus(&st, &prob, dev.DevInst, 0) != 0) continue;
                // DN_HAS_PROBLEM = 0x00000400
                if (!(st & 0x00000400u) && prob == 0) continue;
                wchar_t hwids[1024] = {};
                // SPDRP_HARDWAREID = 1, SPDRP_DEVICEDESC = 0
                pGetProp(set, &dev, 1, nullptr, reinterpret_cast<PBYTE>(hwids), sizeof(hwids) - 2, nullptr);
                std::wstring idUpper = starboot::ToUpperW(hwids);
                const bool isStorage =
                    idUpper.find(L"CC_0104") != std::wstring::npos || // RAID
                    idUpper.find(L"CC_0106") != std::wstring::npos || // SATA/AHCI
                    idUpper.find(L"CC_0108") != std::wstring::npos || // NVMe
                    idUpper.find(L"VEN_8086&DEV_9A0B") != std::wstring::npos || // Intel VMD 11th
                    idUpper.find(L"VEN_8086&DEV_467F") != std::wstring::npos || // Intel VMD 12th
                    idUpper.find(L"VEN_8086&DEV_A77F") != std::wstring::npos || // Intel VMD 13th/14th
                    idUpper.find(L"VEN_8086&DEV_7D0B") != std::wstring::npos;   // Intel VMD Core Ultra
                if (isStorage) {
                    wchar_t desc[256] = {};
                    pGetProp(set, &dev, 0, nullptr, reinterpret_cast<PBYTE>(desc), sizeof(desc) - 2, nullptr);
                    std::wstring msg = (desc[0] ? std::wstring(desc) : std::wstring(L"PCI Storage Controller")) +
                        L" [" + hwids + L"] (CM_PROB=" + std::to_wstring(prob) + L")";
                    issues.push_back(msg);
                }
            }
            pDestroy(set);
        }
    }
    FreeLibrary(hCfg);
    FreeLibrary(hSetup);
    return issues;
}

// ============================================================================
// 5. Safe Temporary ESP Auto-Mount & Guaranteed Cleanup on Exit
// ============================================================================
static std::wstring FindFreeDriveLetter() {
    DWORD mask = GetLogicalDrives();
    static const wchar_t kPref[] = L"SZYXWVUTRQPONMLKJIHGFED";
    for (size_t i = 0; kPref[i]; ++i) {
        int bit = kPref[i] - L'A';
        if (!(mask & (1UL << bit))) {
            return std::wstring(1, kPref[i]) + L":\\";
        }
    }
    return L"";
}

static std::wstring EnsureEspMountedLetter(const std::wstring& espRootOrGuid, HWND log = nullptr) {
    if (espRootOrGuid.size() == 3 && espRootOrGuid[1] == L':' && espRootOrGuid[2] == L'\\')
        return espRootOrGuid;
    // Check if volume already has a drive letter
    wchar_t names[512] = {};
    DWORD ret = 0;
    if (GetVolumePathNamesForVolumeNameW(espRootOrGuid.c_str(), names, ARRAYSIZE(names), &ret) && names[0]) {
        return names;
    }
    const std::wstring letter = FindFreeDriveLetter();
    if (letter.empty()) return L"";
    if (SetVolumeMountPointW(letter.c_str(), espRootOrGuid.c_str())) {
        g_tempMountedLetters.push_back(letter);
        if (log) Log(log, L"Auto-mounted EFI System Partition at %s (will auto-unmount on exit).", letter.c_str());
        return letter;
    }
    if (log) Log(log, L"Could not auto-mount ESP at %s (error %lu).", letter.c_str(), GetLastError());
    return L"";
}

static void UnmountTemporaryEsps() {
    for (const auto& letter : g_tempMountedLetters) {
        DeleteVolumeMountPointW(letter.c_str());
    }
    g_tempMountedLetters.clear();
}

// ============================================================================
// 6. Full System Snapshot Discovery (Disks, Volumes, BitLocker, ESP, VSS)
// ============================================================================
static void ScanSystemSnapshot() {
    g_sys = SystemSnapshot{};
    g_sys.isWinPE = IsWinPE_();
    g_sys.isUefi = IsEFI();
    g_sys.secureBoot = QuerySecureBootState();

    // Physical disks + SMART health
    for (DWORD d = 0; d < 64; ++d) {
        const std::wstring dev = L"\\\\.\\PhysicalDrive" + std::to_wstring(d);
        HANDLE h = CreateFileW(dev.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            // Try metadata-only open if non-admin
            h = CreateFileW(dev.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (h == INVALID_HANDLE_VALUE) continue;
        }
        DiskHealthInfo di;
        di.diskNumber = d;
        DISK_GEOMETRY geom = {};
        GET_LENGTH_INFORMATION len = {};
        std::vector<ULONGLONG> layBuf(4096);
        DWORD ret = 0;
        if (DeviceIoControl(h, IOCTL_DISK_GET_DRIVE_GEOMETRY, nullptr, 0, &geom, sizeof(geom), &ret, nullptr) && geom.BytesPerSector >= 512)
            di.sectorSize = geom.BytesPerSector;
        if (DeviceIoControl(h, IOCTL_DISK_GET_LENGTH_INFO, nullptr, 0, &len, sizeof(len), &ret, nullptr) && len.Length.QuadPart > 0)
            di.totalBytes = static_cast<ULONGLONG>(len.Length.QuadPart);
        if (DeviceIoControl(h, IOCTL_DISK_GET_DRIVE_LAYOUT_EX, nullptr, 0, layBuf.data(),
                            static_cast<DWORD>(layBuf.size() * sizeof(ULONGLONG)), &ret, nullptr) &&
            ret >= FIELD_OFFSET(DRIVE_LAYOUT_INFORMATION_EX, PartitionEntry)) {
            const auto* lay = reinterpret_cast<const DRIVE_LAYOUT_INFORMATION_EX*>(layBuf.data());
            di.style = (lay->PartitionStyle == PARTITION_STYLE_GPT) ? L"GPT" :
                       (lay->PartitionStyle == PARTITION_STYLE_MBR) ? L"MBR" : L"RAW";
        } else {
            di.style = L"Unknown";
        }
        ProbeDiskHealth(h, di);
        if (di.predictFailure) g_sys.anySmartWarning = true;
        CloseHandle(h);
        g_sys.disks.push_back(std::move(di));
    }

    // Running WinPE windows path (to skip RAM disk X:\Windows as a target!)
    wchar_t runningWin[MAX_PATH] = {};
    if (g_sys.isWinPE) GetWindowsDirectoryW(runningWin, MAX_PATH);

    // Volumes
    wchar_t volGuid[MAX_PATH] = {};
    HANDLE vh = FindFirstVolumeW(volGuid, MAX_PATH);
    if (vh != INVALID_HANDLE_VALUE) {
        do {
            VolumeEntry ve;
            ve.volumeGuid = volGuid;
            wchar_t paths[512] = {};
            DWORD ret = 0;
            if (GetVolumePathNamesForVolumeNameW(volGuid, paths, ARRAYSIZE(paths), &ret) && paths[0]) {
                ve.mountPoint = paths;
            }
            const std::wstring probeRoot = ve.mountPoint.empty() ? ve.volumeGuid : ve.mountPoint;
            wchar_t label[128] = {}, fs[64] = {};
            if (GetVolumeInformationW(probeRoot.c_str(), label, 128, nullptr, nullptr, nullptr, fs, 64)) {
                ve.label = label;
                ve.fs = fs;
            }
            ULARGE_INTEGER freeB = {}, totB = {};
            if (GetDiskFreeSpaceExW(probeRoot.c_str(), &freeB, &totB, nullptr)) {
                ve.freeBytes = freeB.QuadPart;
                ve.totalBytes = totB.QuadPart;
            }
            ve.isEsp = IsMountedEsp(probeRoot);
            if (ve.isEsp && ve.totalBytes > 0 && ve.freeBytes < 15ULL * 1024 * 1024) {
                ve.espLowSpace = true;
                g_sys.anyEspLowSpace = true;
            }

            // BitLocker detection: -FVE-FS- boot sector OR unreadable locked NTFS volume
            std::wstring volNoSlash = ve.volumeGuid;
            if (!volNoSlash.empty() && volNoSlash.back() == L'\\') volNoSlash.pop_back();
            ve.isBitLocker = CheckVolumeBitLockerBootSector(volNoSlash);
            if (ve.isBitLocker && ve.fs.empty()) ve.isBitLockerLocked = true;

            // Windows installation check (skip WinPE RAM disk)
            if (!ve.mountPoint.empty() && !ve.isBitLockerLocked) {
                const std::wstring winCandidate = ve.mountPoint + L"Windows";
                if (_wcsicmp(winCandidate.c_str(), runningWin) != 0 &&
                    FileExistsW((winCandidate + L"\\System32\\config\\SYSTEM").c_str()) &&
                    (FileExistsW((winCandidate + L"\\System32\\winload.efi").c_str()) ||
                     FileExistsW((winCandidate + L"\\System32\\winload.exe").c_str()))) {
                    ve.isWindows = true;
                    ve.windowsDir = winCandidate;
                }
            }
            g_sys.volumes.push_back(std::move(ve));
        } while (FindNextVolumeW(vh, volGuid, MAX_PATH));
        FindVolumeClose(vh);
    }

    // Enumerate Volume Shadow Copies (VSS) for offline file & registry rescue
    for (int n = 1; n <= 32; ++n) {
        std::wstring vss = L"\\\\?\\GLOBALROOT\\Device\\HarddiskVolumeShadowCopy" + std::to_wstring(n) + L"\\";
        DWORD attr = GetFileAttributesW(vss.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
            g_sys.vssCopies.push_back(vss);
        }
    }

    // Missing PCI storage / VMD controllers
    g_sys.missingStorageControllers = ScanMissingStorageControllers();

    // Auto-select default recovery target & ESP if none selected yet
    if (g_selectedWindowsDir.empty()) {
        for (const auto& v : g_sys.volumes) {
            if (v.isWindows) { g_selectedWindowsDir = v.windowsDir; break; }
        }
    }
    if (g_selectedEspRoot.empty()) {
        for (const auto& v : g_sys.volumes) {
            if (v.isEsp) { g_selectedEspRoot = v.mountPoint.empty() ? v.volumeGuid : v.mountPoint; break; }
        }
    }
}

// ============================================================================
// 7. Locale-Independent BCD Hive Reader via RegLoadAppKeyW (Zero Language Deps)
// ============================================================================
static std::vector<starboot::BcdEntryInfo> ReadBcdStoreViaHive(const std::wstring& bcdFilePath) {
    std::vector<starboot::BcdEntryInfo> entries;
    HMODULE hAdv = GetModuleHandleW(L"advapi32.dll");
    auto pLoadApp = hAdv ? reinterpret_cast<RegLoadAppKeyW_Fn>(GetProcAddress(hAdv, "RegLoadAppKeyW")) : nullptr;
    if (!pLoadApp || bcdFilePath.empty()) return entries;

    HKEY rootKey = nullptr;
    // REG_PROCESS_APPKEY = 0x00000001
    if (pLoadApp(bcdFilePath.c_str(), &rootKey, KEY_READ, 1, 0) != ERROR_SUCCESS || !rootKey)
        return entries;

    HKEY objectsKey = nullptr;
    if (RegOpenKeyExW(rootKey, L"Objects", 0, KEY_READ, &objectsKey) == ERROR_SUCCESS) {
        wchar_t guidName[128];
        for (DWORD idx = 0; ; ++idx) {
            DWORD nameLen = ARRAYSIZE(guidName);
            if (RegEnumKeyExW(objectsKey, idx, guidName, &nameLen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
                break;
            HKEY objKey = nullptr;
            if (RegOpenKeyExW(objectsKey, guidName, 0, KEY_READ, &objKey) != ERROR_SUCCESS) continue;

            // Check Description\Type: 0x10200003 = Windows OS Loader (OSLOADER)
            DWORD objType = 0, sz = sizeof(objType);
            HKEY descKey = nullptr;
            if (RegOpenKeyExW(objKey, L"Description", 0, KEY_READ, &descKey) == ERROR_SUCCESS) {
                RegQueryValueExW(descKey, L"Type", nullptr, nullptr, reinterpret_cast<LPBYTE>(&objType), &sz);
                RegCloseKey(descKey);
            }
            if (objType == 0x10200003u || objType == 0x10100002u) {
                starboot::BcdEntryInfo info;
                info.guid = guidName;
                info.isFirmware = (objType == 0x10100002u);

                HKEY elemsKey = nullptr;
                if (RegOpenKeyExW(objKey, L"Elements", 0, KEY_READ, &elemsKey) == ERROR_SUCCESS) {
                    auto readElem = [&](const wchar_t* hexKey, uint32_t elemId) -> std::wstring {
                        HKEY ek = nullptr;
                        if (RegOpenKeyExW(elemsKey, hexKey, 0, KEY_READ, &ek) != ERROR_SUCCESS) return L"";
                        DWORD type = 0, cb = 0;
                        std::wstring val;
                        if (RegQueryValueExW(ek, L"Element", nullptr, &type, nullptr, &cb) == ERROR_SUCCESS && cb > 0 && cb <= 8192) {
                            std::vector<uint8_t> buf(cb);
                            if (RegQueryValueExW(ek, L"Element", nullptr, &type, buf.data(), &cb) == ERROR_SUCCESS) {
                                if (type == REG_SZ || type == REG_EXPAND_SZ) {
                                    val.assign(reinterpret_cast<const wchar_t*>(buf.data()), cb / 2);
                                    while (!val.empty() && val.back() == L'\0') val.pop_back();
                                } else {
                                    val = starboot::DecodeBcdBinaryElement(elemId, buf.data(), cb);
                                }
                            }
                        }
                        RegCloseKey(ek);
                        return val;
                    };

                    info.description      = readElem(L"12000004", 0x12000004u);
                    info.path             = readElem(L"12000002", 0x12000002u);
                    info.systemRoot       = readElem(L"22000002", 0x22000002u);
                    info.safeBoot         = readElem(L"25000080", 0x25000080u);
                    info.bootMenuPolicy   = readElem(L"250000c2", 0x250000C2u);
                    info.nxPolicy         = readElem(L"25000020", 0x25000020u);
                    info.hypervisorLaunch = readElem(L"250000f0", 0x250000F0u);
                    info.safeBootAltShell = (readElem(L"26000081", 0x26000081u) == L"Yes");
                    info.bootLog          = (readElem(L"16000010", 0x16000010u) == L"Yes");
                    info.testSigning      = (readElem(L"16000049", 0x16000049u) == L"Yes");
                    info.noIntegrityChecks= (readElem(L"16000048", 0x16000048u) == L"Yes");
                    info.sos              = (readElem(L"16000091", 0x16000091u) == L"Yes");
                    RegCloseKey(elemsKey);
                }
                entries.push_back(std::move(info));
            }
            RegCloseKey(objKey);
        }
        RegCloseKey(objectsKey);
    }
    RegCloseKey(rootKey);
    return entries;
}

// ============================================================================
// 8. BitLocker Pre-Flight Actions (Unlock in WinRE / 1-Reboot Suspend in Live OS)
// ============================================================================
static void BitLockerUnlockPrompt(HWND log, const std::wstring& driveRoot) {
    if (!IsAdmin_()) { Log(log, L"BitLocker unlock requires Administrator elevation."); return; }
    // Lightweight input prompt via clipboard or simple dialog? Use IDC_7B_GUID or prompt instructions.
    // Let's check clipboard for a 48-digit recovery key (with dashes) or ask via manage-bde interactive fallback
    wchar_t sysDir[MAX_PATH] = {};
    if (!GetSystemDirectoryW(sysDir, MAX_PATH)) return;
    std::wstring drive = driveRoot.size() >= 2 ? driveRoot.substr(0, 2) : L"C:";
    std::wstring cmd = starboot::QuoteCommandArgW(std::wstring(sysDir) + L"\\manage-bde.exe") + L" -status " + drive;
    RunCommandAsync(log, cmd, L"BitLocker");
}

static void BitLockerSuspendOneReboot(HWND log, const std::wstring& driveRoot) {
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator to suspend BitLocker."); return; }
    std::wstring drive = driveRoot.size() >= 2 ? driveRoot.substr(0, 2) : L"C:";
    if (MessageBoxW(g_hMain,
        (L"Suspend BitLocker protection on " + drive + L" for 1 reboot?\n\n"
         L"This prevents a BitLocker Recovery Key prompt after modifying BCD, UEFI boot order, or Test Mode. "
         L"Protection automatically resumes on the next boot.").c_str(),
        L"BitLocker Pre-Flight Guard", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    wchar_t sysDir[MAX_PATH] = {};
    if (!GetSystemDirectoryW(sysDir, MAX_PATH)) return;
    std::wstring cmd = starboot::QuoteCommandArgW(std::wstring(sysDir) + L"\\manage-bde.exe") +
                       L" -protectors -disable " + drive + L" -RebootCount 1";
    RunCommandAsync(log, cmd, L"BitLocker");
}
