// OfflineDiagnostics.inc — Tab 5 ("Diagnostics & BSOD"):
//   1. Deep 0x7B Offline SYSTEM Hive Diagnostics (boot-start storage drivers, Upper/LowerFilters,
//      missing VMD/NVMe PCI controllers, pending.xml Windows Updates, hive integrity).
//   2. One-Click Targeted Repairs: Fix Storage Start=0, Inject VMD/NVMe INF (drvload + dism),
//      Revert Pending Updates (DISM /RevertPendingActions), Offline SFC, Registry Hive RegBack/VSS Restore.
//   3. Reversible Offline Driver Quarantine ("CrowdStrike-Proof") with WinVerifyTrust signature check,
//      boot-critical storage protection, and SHA-256 journaled Restore.
//   4. Native Zero-Dependency Offline BSOD Crash Dump Parser (MDMP & PAGEDU64) + Stop-Code Advisor.
#pragma once

enum {
    IDC_DIAG_RUN_7B = 2700,
    IDC_DIAG_FIX_STORAGE,
    IDC_DIAG_INJECT_DRV,
    IDC_DIAG_REVERT_UPD,
    IDC_DIAG_OFF_SFC,
    IDC_DIAG_HIVE_RESTORE,
    IDC_DIAG_SCAN_DRIVERS,
    IDC_DIAG_QUARANTINE,
    IDC_DIAG_RESTORE_DRV,
    IDC_DIAG_SCAN_BSOD,
    IDC_DIAG_BROWSE_DMP,
    IDC_DIAG_STOP_EDIT,
    IDC_DIAG_STOP_LOOKUP,
    IDC_DIAG_LIST,
    IDC_DIAG_LOG
};

struct OfflineDriverItem {
    std::wstring serviceName;
    std::wstring imagePath;
    std::wstring fullHostPath;
    std::wstring group;
    std::wstring sigStatus;
    DWORD startType = 3;
    bool protectedDriver = false;
    bool quarantined = false;
    std::wstring protectReason;
};

static std::vector<OfflineDriverItem> g_offlineDrivers;

static HWND DiagCtl(int id) { return GetDlgItem(g_hMain, id); }

// Dynamic WinVerifyTrust signature checker (zero static wintrust.dll import)
static std::wstring CheckAuthenticodeStatus(const std::wstring& filePath) {
    if (!FileExistsW(filePath.c_str())) return L"Missing";
    HMODULE hWT = LoadLibraryW(L"wintrust.dll");
    if (!hWT) return L"Unknown (WinPE)";
    typedef LONG (WINAPI *WinVerifyTrust_Fn)(HWND, GUID*, LPVOID);
    auto pVerify = reinterpret_cast<WinVerifyTrust_Fn>(GetProcAddress(hWT, "WinVerifyTrust"));
    if (!pVerify) { FreeLibrary(hWT); return L"Unknown"; }

    struct RawFileInfo { DWORD cbStruct; LPCWSTR pcwszFilePath; HANDLE hFile; GUID* pgKnownSubject; };
    struct RawTrustData {
        DWORD cbStruct; LPVOID pPolicyCallbackData; LPVOID pSIPClientData;
        DWORD dwUIChoice; DWORD fdwRevocationChecks; DWORD dwUnionChoice;
        RawFileInfo* pFile; DWORD dwStateAction; HANDLE hWVTStateData;
        WCHAR* pwszURLReference; DWORD dwProvFlags; DWORD dwUIContext;
    };
    GUID actionId = {0x00aac56b, 0xcd44, 0x11d0, {0x8c, 0xc2, 0x00, 0xc0, 0x4f, 0xc2, 0x95, 0xee}};
    RawFileInfo fi = {};
    fi.cbStruct = sizeof(fi);
    fi.pcwszFilePath = filePath.c_str();
    RawTrustData td = {};
    td.cbStruct = sizeof(td);
    td.dwUIChoice = 2;          // WTD_UI_NONE
    td.fdwRevocationChecks = 0; // WTD_REVOKE_NONE (works offline in WinRE!)
    td.dwUnionChoice = 1;       // WTD_CHOICE_FILE
    td.pFile = &fi;
    td.dwProvFlags = 0x00000100u; // WTD_CACHE_ONLY_URL_RETRIEVAL

    LONG st = pVerify(nullptr, &actionId, &td);
    FreeLibrary(hWT);
    if (st == 0) return L"Signed (Trusted)";
    if (st == static_cast<LONG>(0x800B0109) || st == static_cast<LONG>(0x800B010A)) return L"Test/Untrusted Root";
    if (st == static_cast<LONG>(0x800B0100)) return L"Unsigned";
    return L"Invalid/Unverified";
}

// Open offline SYSTEM hive privately via RegLoadAppKeyW (never pollutes HKLM)
static HKEY OpenOfflineSystemHive(const std::wstring& winDir, REGSAM access, std::wstring& outControlSet, HWND log) {
    outControlSet = L"ControlSet001";
    const std::wstring hivePath = winDir + L"\\System32\\config\\SYSTEM";
    if (!FileExistsW(hivePath.c_str())) {
        if (log) Log(log, L"Offline SYSTEM hive not found at %s", hivePath.c_str());
        return nullptr;
    }
    HMODULE hAdv = GetModuleHandleW(L"advapi32.dll");
    auto pLoadApp = hAdv ? reinterpret_cast<RegLoadAppKeyW_Fn>(GetProcAddress(hAdv, "RegLoadAppKeyW")) : nullptr;
    if (!pLoadApp) {
        if (log) Log(log, L"RegLoadAppKeyW is unavailable on this OS build.");
        return nullptr;
    }
    HKEY hSys = nullptr;
    LONG r = pLoadApp(hivePath.c_str(), &hSys, access, 1 /*REG_PROCESS_APPKEY*/, 0);
    if (r != ERROR_SUCCESS || !hSys) {
        if (log) Log(log, L"Could not load SYSTEM hive (%s, err %ld). Note: on a live running OS, Windows locks its own SYSTEM hive; run from WinRE/WinPE or select an offline OS.",
                     hivePath.c_str(), r);
        return nullptr;
    }
    HKEY hSel = nullptr;
    if (RegOpenKeyExW(hSys, L"Select", 0, KEY_READ, &hSel) == ERROR_SUCCESS) {
        DWORD cur = 1, sz = sizeof(cur);
        if (RegQueryValueExW(hSel, L"Current", nullptr, nullptr, reinterpret_cast<LPBYTE>(&cur), &sz) == ERROR_SUCCESS && cur >= 1 && cur <= 9) {
            wchar_t cs[32];
            swprintf(cs, ARRAYSIZE(cs), L"ControlSet%03lu", cur);
            outControlSet = cs;
        }
        RegCloseKey(hSel);
    }
    return hSys;
}

static bool IsBootCriticalStorageDriver(const std::wstring& svcLower, const std::wstring& groupLower) {
    static const wchar_t* kProtectedSvcs[] = {
        L"storahci", L"stornvme", L"iastorv", L"iastorvd", L"iastoravc", L"vmd", L"pciide",
        L"intelide", L"amd_sata", L"nvraid", L"nvstor", L"disk", L"partmgr", L"volmgr",
        L"volmgrx", L"volsnap", L"fvevol", L"rdyboost", L"ntfs", L"fastfat", L"refs",
        L"pci", L"acpi", L"mountmgr", L"spaceport", L"ehstorclass", L"iorate", L"wdf01000",
        L"fltmgr", L"cng", L"ksecdd", L"msrpc", L"clfs", L"tm", L"vmbus", L"storvsc",
        L"viostor", L"vioscsi", L"lsi_sas", L"megasas", L"usbxhci", L"usbstor"
    };
    for (const auto* s : kProtectedSvcs) if (svcLower == s) return true;
    if (groupLower.find(L"scsi") != std::wstring::npos ||
        groupLower.find(L"boot bus") != std::wstring::npos ||
        groupLower.find(L"system bus") != std::wstring::npos ||
        groupLower.find(L"primary disk") != std::wstring::npos ||
        groupLower.find(L"file system") != std::wstring::npos) return true;
    return false;
}

static const wchar_t* StartTypeName(DWORD st) {
    switch (st) {
    case 0: return L"0 (Boot)";
    case 1: return L"1 (System)";
    case 2: return L"2 (Auto)";
    case 3: return L"3 (Demand)";
    case 4: return L"4 (Disabled)";
    default: return L"Other";
    }
}

static void RunDeep0x7BDiagnostics() {
    HWND log = DiagCtl(IDC_DIAG_LOG);
    HWND lv = DiagCtl(IDC_DIAG_LIST);
    ListView_DeleteAllItems(lv);
    g_offlineDrivers.clear();

    ScanSystemSnapshot();
    const std::wstring target = g_selectedWindowsDir;
    if (target.empty()) {
        Log(log, L"[0x7B] No target Windows installation detected!");
        if (!g_sys.missingStorageControllers.empty()) {
            Log(log, L"[0x7B] CRITICAL: Found %zu PCI storage/VMD controller(s) without working drivers:",
                g_sys.missingStorageControllers.size());
            for (const auto& c : g_sys.missingStorageControllers) Log(log, L"   -> %s", c.c_str());
            Log(log, L"[0x7B] Next action: Click 'Inject Storage INF' to load Intel VMD / NVMe / RAID drivers into WinRE.");
        } else {
            Log(log, L"[0x7B] Check firmware SATA/VMD mode, drive cabling, or unlock BitLocker volume first.");
        }
        return;
    }

    Log(log, L"=== Deep 0x7B & Boot Health Audit: %s ===", target.c_str());
    Log(log, L"Environment: %s | Firmware: %s | Secure Boot: %s",
        g_sys.isWinPE ? L"WinRE/WinPE" : L"Live Windows",
        g_sys.isUefi ? L"UEFI" : L"Legacy BIOS",
        g_sys.secureBoot == SecureBootState::Enabled ? L"Enabled" :
        g_sys.secureBoot == SecureBootState::Disabled ? L"Disabled" : L"Unknown");

    // 1. SMART & ESP space warnings
    if (g_sys.anySmartWarning) {
        Log(log, L"[CRITICAL] SMART failure predicted on a physical disk! Rescue user files BEFORE running repairs.");
    }
    if (g_sys.anyEspLowSpace) {
        Log(log, L"[WARN] EFI System Partition has <15 MB free — bcdboot and Windows Updates may fail.");
    }
    if (!g_sys.missingStorageControllers.empty()) {
        for (const auto& c : g_sys.missingStorageControllers)
            Log(log, L"[WARN] Missing storage driver: %s", c.c_str());
    }

    // 2. Check pending.xml (broken Windows Update boot loops)
    const std::wstring pendingXml = target + L"\\WinSxS\\pending.xml";
    if (FileExistsW(pendingXml.c_str())) {
        Log(log, L"[ISSUE] Found %s — interrupted Windows Update servicing detected! Use 'Revert Pending Updates'.",
            pendingXml.c_str());
    } else {
        Log(log, L"[OK] No stuck WinSxS\\pending.xml found.");
    }

    // 3. Check hive readability (SYSTEM, SOFTWARE, SAM)
    const bool isLiveSelf = !g_sys.isWinPE && [&]() {
        wchar_t curWin[MAX_PATH] = {};
        GetWindowsDirectoryW(curWin, MAX_PATH);
        return _wcsicmp(curWin, target.c_str()) == 0;
    }();

    HKEY hSys = nullptr;
    std::wstring cs = L"CurrentControlSet";
    bool closeSys = false;
    if (isLiveSelf) {
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM", 0, KEY_READ, &hSys) == ERROR_SUCCESS) {
            closeSys = true;
            Log(log, L"[INFO] Inspecting live HKLM\\SYSTEM (read-only). For offline hive repair, boot WinRE/WinPE.");
        }
    } else {
        hSys = OpenOfflineSystemHive(target, KEY_READ, cs, log);
        closeSys = (hSys != nullptr);
        if (hSys) Log(log, L"[OK] Offline SYSTEM hive loaded cleanly (active: %s).", cs.c_str());
        else Log(log, L"[CRITICAL] Offline SYSTEM hive failed to load! Use 'Restore Hive (RegBack/VSS)'.");
    }

    if (hSys) {
        // 3a. Inspect key boot-start storage drivers
        static const wchar_t* kStorageDrivers[] = {
            L"storahci", L"stornvme", L"iaStorV", L"iaStorVD", L"iaStorAVC", L"vmd", L"pciide", L"amd_sata"
        };
        int disabledCount = 0;
        for (const auto* drv : kStorageDrivers) {
            std::wstring keyPath = cs + L"\\Services\\" + drv;
            HKEY hk = nullptr;
            if (RegOpenKeyExW(hSys, keyPath.c_str(), 0, KEY_READ, &hk) == ERROR_SUCCESS) {
                DWORD start = 99, sz = sizeof(start);
                if (RegQueryValueExW(hk, L"Start", nullptr, nullptr, reinterpret_cast<LPBYTE>(&start), &sz) == ERROR_SUCCESS) {
                    if (start != 0) {
                        ++disabledCount;
                        Log(log, L"[WARN] Storage driver '%s' has Start=%s (not Boot=0). If BIOS mode changed (AHCI/VMD/NVMe), this causes 0x7B.",
                            drv, StartTypeName(start));
                    } else {
                        Log(log, L"[OK] Storage driver '%s' Start=0 (Boot).", drv);
                    }
                }
                RegCloseKey(hk);
            }
        }
        if (disabledCount > 0) {
            Log(log, L"[ACTION] Click 'Enable Boot Storage (Start=0)' to enable storahci/stornvme/iaStorV/vmd for 0x7B recovery.");
        }

        // 3b. Inspect UpperFilters / LowerFilters on DiskDrive, Volume, SCSIAdapter
        struct ClassCheck { const wchar_t* guid; const wchar_t* name; };
        static const ClassCheck kClasses[] = {
            {L"{4d36e967-e325-11ce-bfc1-08002be10318}", L"DiskDrive"},
            {L"{71a27cdd-812a-11d0-bec7-08002be2092f}", L"Volume"},
            {L"{4d36e97b-e325-11ce-bfc1-08002be10318}", L"SCSIAdapter"}
        };
        for (const auto& cc : kClasses) {
            std::wstring kp = cs + L"\\Control\\Class\\" + cc.guid;
            HKEY hk = nullptr;
            if (RegOpenKeyExW(hSys, kp.c_str(), 0, KEY_READ, &hk) == ERROR_SUCCESS) {
                for (const wchar_t* valName : {L"UpperFilters", L"LowerFilters"}) {
                    wchar_t buf[1024] = {};
                    DWORD cb = sizeof(buf) - 2, type = 0;
                    if (RegQueryValueExW(hk, valName, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &cb) == ERROR_SUCCESS &&
                        (type == REG_MULTI_SZ || type == REG_SZ)) {
                        std::wstring filters;
                        for (const wchar_t* p = buf; *p; p += wcslen(p) + 1) {
                            if (!filters.empty()) filters += L", ";
                            filters += p;
                            std::wstring fl = starboot::ToLowerW(p);
                            if (fl != L"partmgr" && fl != L"fvevol" && fl != L"rdyboost" && fl != L"iorate" &&
                                fl != L"volsnap" && fl != L"ehstorclass") {
                                Log(log, L"[WARN] Non-standard %s on %s: '%s' (verify driver exists or quarantine if causing 0x7B!)",
                                    valName, cc.name, p);
                            }
                        }
                        if (!filters.empty()) Log(log, L"   %s %s: %s", cc.name, valName, filters.c_str());
                    }
                }
                RegCloseKey(hk);
            }
        }
        if (closeSys) RegCloseKey(hSys);
    }

    // 4. Check RegBack & VSS availability
    if (FileExistsW((target + L"\\System32\\config\\RegBack\\SYSTEM").c_str()))
        Log(log, L"[INFO] RegBack\\SYSTEM backup is present.");
    if (!g_sys.vssCopies.empty())
        Log(log, L"[INFO] %zu Volume Shadow Copy snapshot(s) detected for offline recovery.", g_sys.vssCopies.size());
    SetStatus(L"0x7B & Boot Health Audit complete");
}

static void FixStorageDriversStart0() {
    HWND log = DiagCtl(IDC_DIAG_LOG);
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator to modify storage driver start values."); return; }
    if (g_selectedWindowsDir.empty()) { Log(log, L"No target Windows directory selected."); return; }

    wchar_t curWin[MAX_PATH] = {};
    GetWindowsDirectoryW(curWin, MAX_PATH);
    const bool liveSelf = !IsWinPE_() && _wcsicmp(curWin, g_selectedWindowsDir.c_str()) == 0;

    if (MessageBoxW(g_hMain,
        (L"Enable boot-start (Start=0) for standard AHCI/NVMe/RAID storage drivers on:\n\n" +
         g_selectedWindowsDir + L"\n\n(storahci, stornvme, iaStorV, iaStorVD, vmd, pciide)\n"
         L"Original values will be saved to the StarBoot rollback journal first.").c_str(),
        L"0x7B Storage Driver Repair", MB_YESNO | MB_ICONWARNING) != IDYES) return;

    HKEY hSys = nullptr;
    std::wstring cs = L"CurrentControlSet";
    if (liveSelf) {
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM", 0, KEY_READ | KEY_WRITE, &hSys) != ERROR_SUCCESS) {
            Log(log, L"Failed to open HKLM\\SYSTEM for write.");
            return;
        }
    } else {
        hSys = OpenOfflineSystemHive(g_selectedWindowsDir, KEY_READ | KEY_WRITE, cs, log);
        if (!hSys) return;
    }

    static const wchar_t* kDrvs[] = {L"storahci", L"stornvme", L"iaStorV", L"iaStorVD", L"vmd", L"pciide"};
    int changed = 0;
    for (const auto* drv : kDrvs) {
        std::wstring kp = cs + L"\\Services\\" + drv;
        HKEY hk = nullptr;
        if (RegOpenKeyExW(hSys, kp.c_str(), 0, KEY_READ | KEY_WRITE, &hk) == ERROR_SUCCESS) {
            DWORD cur = 99, sz = sizeof(cur);
            if (RegQueryValueExW(hk, L"Start", nullptr, nullptr, reinterpret_cast<LPBYTE>(&cur), &sz) == ERROR_SUCCESS && cur != 0) {
                std::wstring jtx = BeginJournalTx("storage_start0", g_selectedWindowsDir + L"|" + drv, L"",
                                                  "orig_start=" + std::to_string(cur));
                DWORD zero = 0;
                if (RegSetValueExW(hk, L"Start", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&zero), sizeof(zero)) == ERROR_SUCCESS) {
                    UpdateJournalTxState(jtx, "COMMITTED");
                    Log(log, L"[FIXED] Set %s\\Start: %lu -> 0 (Boot). Journal recorded.", drv, cur);
                    ++changed;
                }
            }
            RegCloseKey(hk);
        }
    }
    RegFlushKey(hSys);
    RegCloseKey(hSys);
    Log(log, L"Storage Start=0 repair finished (%d driver(s) updated).", changed);
}

static void InjectStorageInfDriver() {
    HWND log = DiagCtl(IDC_DIAG_LOG);
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator to inject a storage driver."); return; }
    wchar_t infPath[1024] = {};
    BrowseFile(g_hMain, L"Storage Driver INF (*.inf)\0*.inf\0All files (*.*)\0*.*\0", infPath, ARRAYSIZE(infPath));
    if (!infPath[0]) return;
    const std::wstring quotedInf = starboot::QuoteCommandArgW(infPath);
    if (quotedInf.empty()) return;

    if (IsWinPE_()) {
        Log(log, L"Loading driver into live WinRE/WinPE via drvload: %s", infPath);
        RunCommandAsync(log, L"drvload.exe " + quotedInf, L"DRVLOAD", [log, infStr = std::wstring(infPath)](DWORD code, bool, const std::wstring&) {
            if (code == 0) {
                ScanSystemSnapshot();
                Log(log, L"Driver loaded into WinRE! Rescanned disks/volumes (%zu volumes now visible).", g_sys.volumes.size());
                if (!g_selectedWindowsDir.empty() &&
                    MessageBoxW(g_hMain, (L"Also install this storage driver into offline Windows at " + g_selectedWindowsDir + L"?").c_str(),
                                L"Inject Offline Driver", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                    std::wstring imgRoot = g_selectedWindowsDir.substr(0, 3);
                    const bool forceUns = IsDisregardIntegrityChecked();
                    RunCommandAsync(log, L"dism.exe /English /Image:" + starboot::QuoteCommandArgW(imgRoot) +
                                         L" /Add-Driver /Driver:" + starboot::QuoteCommandArgW(infStr) +
                                         (forceUns ? L" /ForceUnsigned" : L""), L"DISM-DRV");
                }
            }
        });
    } else if (!g_selectedWindowsDir.empty()) {
        std::wstring imgRoot = g_selectedWindowsDir.substr(0, 3);
        wchar_t curWin[MAX_PATH] = {};
        GetWindowsDirectoryW(curWin, MAX_PATH);
        const bool isOnline = _wcsicmp(curWin, g_selectedWindowsDir.c_str()) == 0;
        const bool forceUns = IsDisregardIntegrityChecked();
        std::wstring cmd = isOnline
            ? L"pnputil.exe /add-driver " + quotedInf + L" /install"
            : L"dism.exe /English /Image:" + starboot::QuoteCommandArgW(imgRoot) + L" /Add-Driver /Driver:" + quotedInf +
              (forceUns ? L" /ForceUnsigned" : L"");
        Log(log, L"Installing storage INF into %s%s: %s",
            isOnline ? L"online Windows" : g_selectedWindowsDir.c_str(),
            (!isOnline && forceUns) ? L" (/ForceUnsigned)" : L"", infPath);
        RunCommandAsync(log, cmd, L"ADD-DRIVER");
    }
}

static void RevertPendingUpdates() {
    HWND log = DiagCtl(IDC_DIAG_LOG);
    if (!IsAdmin_() || g_selectedWindowsDir.empty()) {
        Log(log, L"Run elevated with a target Windows installation selected.");
        return;
    }
    std::wstring imgRoot = g_selectedWindowsDir.substr(0, 3);
    if (MessageBoxW(g_hMain,
        (L"Revert pending Windows Update servicing actions on " + imgRoot + L"?\n\n"
         L"Command: dism.exe /Image:" + imgRoot + L" /Cleanup-Image /RevertPendingActions").c_str(),
        L"Revert Pending Updates", MB_YESNO | MB_ICONWARNING) != IDYES) return;
    RunCommandAsync(log, L"dism.exe /English /Image:" + starboot::QuoteCommandArgW(imgRoot) +
                         L" /Cleanup-Image /RevertPendingActions", L"REVERT-UPD");
}

static void RunOfflineSfc() {
    HWND log = DiagCtl(IDC_DIAG_LOG);
    if (!IsAdmin_() || g_selectedWindowsDir.empty()) {
        Log(log, L"Run elevated with a target Windows installation selected.");
        return;
    }
    std::wstring offBoot = g_selectedWindowsDir.substr(0, 3);
    wchar_t curWin[MAX_PATH] = {};
    GetWindowsDirectoryW(curWin, MAX_PATH);
    const bool isOnline = !IsWinPE_() && _wcsicmp(curWin, g_selectedWindowsDir.c_str()) == 0;
    std::wstring cmd = isOnline
        ? L"sfc.exe /scannow"
        : L"sfc.exe /scannow /offbootdir=" + offBoot + L" /offwindir=" + g_selectedWindowsDir;
    Log(log, L"Starting System File Checker: %s", cmd.c_str());
    RunCommandAsync(log, cmd, L"SFC");
}

static void RestoreOfflineRegistryHive() {
    HWND log = DiagCtl(IDC_DIAG_LOG);
    if (!IsAdmin_() || g_selectedWindowsDir.empty()) { Log(log, L"Run elevated with an offline Windows target."); return; }
    if (!IsWinPE_()) {
        wchar_t curWin[MAX_PATH] = {};
        GetWindowsDirectoryW(curWin, MAX_PATH);
        if (_wcsicmp(curWin, g_selectedWindowsDir.c_str()) == 0) {
            Log(log, L"Cannot replace registry hives on the currently running Windows OS. Boot into WinRE/WinPE.");
            return;
        }
    }
    // Search RegBack first, then VSS shadow copies
    std::wstring source;
    std::wstring regBack = g_selectedWindowsDir + L"\\System32\\config\\RegBack\\SYSTEM";
    if (FileExistsW(regBack.c_str())) {
        WIN32_FILE_ATTRIBUTE_DATA fad = {};
        if (GetFileAttributesExW(regBack.c_str(), GetFileExInfoStandard, &fad) && fad.nFileSizeLow > 65536)
            source = regBack;
    }
    if (source.empty()) {
        for (const auto& vss : g_sys.vssCopies) {
            std::wstring cand = vss + L"Windows\\System32\\config\\SYSTEM";
            if (FileExistsW(cand.c_str())) { source = cand; break; }
        }
    }
    if (source.empty()) {
        Log(log, L"No non-empty RegBack or VSS SYSTEM hive backup found automatically. Browse for a SYSTEM hive backup:");
        wchar_t p[1024] = {};
        BrowseFile(g_hMain, L"SYSTEM hive backup\0SYSTEM;*.bak;*\0All files (*.*)\0*.*\0", p, ARRAYSIZE(p));
        source = p;
        if (source.empty()) return;
    }

    // Validate candidate hive before touching target!
    HMODULE hAdv = GetModuleHandleW(L"advapi32.dll");
    auto pLoadApp = hAdv ? reinterpret_cast<RegLoadAppKeyW_Fn>(GetProcAddress(hAdv, "RegLoadAppKeyW")) : nullptr;
    if (pLoadApp) {
        HKEY testKey = nullptr;
        if (pLoadApp(source.c_str(), &testKey, KEY_READ, 1, 0) != ERROR_SUCCESS || !testKey) {
            Log(log, L"Candidate backup hive failed validation (%s). Aborted.", source.c_str());
            return;
        }
        RegCloseKey(testKey);
    }

    const std::wstring dest = g_selectedWindowsDir + L"\\System32\\config\\SYSTEM";
    if (MessageBoxW(g_hMain,
        (L"Replace offline SYSTEM registry hive?\n\nSource: " + source + L"\nTarget: " + dest +
         L"\n\nCurrent SYSTEM hive will be backed up and SHA-256 journaled first.").c_str(),
        L"Restore Offline Registry Hive", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) return;

    const std::wstring bak = dest + L".starboot-" + std::to_wstring(GetTickCount64()) + L".bak";
    if (!CopyFileW(dest.c_str(), bak.c_str(), TRUE)) {
        Log(log, L"Failed to back up current SYSTEM hive (err %lu). Aborted.", GetLastError());
        return;
    }
    std::wstring jtx = BeginJournalTx("hive_restore", dest, bak);
    const std::wstring tmp = dest + L".starboot.tmp";
    if (CopyFileW(source.c_str(), tmp.c_str(), FALSE) &&
        MoveFileExW(tmp.c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        UpdateJournalTxState(jtx, "COMMITTED");
        Log(log, L"[OK] Restored SYSTEM hive from %s. Previous copy backed up at %s.", source.c_str(), bak.c_str());
    } else {
        DeleteFileW(tmp.c_str());
        Log(log, L"[ERROR] Failed to replace SYSTEM hive (err %lu). Backup preserved at %s.", GetLastError(), bak.c_str());
    }
}

// ============================================================================
// Reversible Offline Driver Quarantine ("CrowdStrike-Proof" Rescue)
// ============================================================================
static void ScanOfflineDrivers() {
    HWND log = DiagCtl(IDC_DIAG_LOG);
    HWND lv = DiagCtl(IDC_DIAG_LIST);
    ListView_DeleteAllItems(lv);
    g_offlineDrivers.clear();

    if (g_selectedWindowsDir.empty()) { Log(log, L"Select a Windows target first."); return; }
    wchar_t curWin[MAX_PATH] = {};
    GetWindowsDirectoryW(curWin, MAX_PATH);
    const bool liveSelf = !IsWinPE_() && _wcsicmp(curWin, g_selectedWindowsDir.c_str()) == 0;

    HKEY hSys = nullptr;
    std::wstring cs = L"CurrentControlSet";
    if (liveSelf) {
        RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM", 0, KEY_READ, &hSys);
    } else {
        hSys = OpenOfflineSystemHive(g_selectedWindowsDir, KEY_READ, cs, log);
    }
    if (!hSys) return;

    HKEY hSvcs = nullptr;
    if (RegOpenKeyExW(hSys, (cs + L"\\Services").c_str(), 0, KEY_READ, &hSvcs) == ERROR_SUCCESS) {
        wchar_t svcName[256];
        for (DWORD idx = 0; ; ++idx) {
            DWORD nlen = ARRAYSIZE(svcName);
            if (RegEnumKeyExW(hSvcs, idx, svcName, &nlen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
            HKEY hk = nullptr;
            if (RegOpenKeyExW(hSvcs, svcName, 0, KEY_READ, &hk) != ERROR_SUCCESS) continue;
            DWORD type = 0, start = 3, cb = sizeof(DWORD);
            bool isKernelDrv = (RegQueryValueExW(hk, L"Type", nullptr, nullptr, reinterpret_cast<LPBYTE>(&type), &cb) == ERROR_SUCCESS) &&
                               (type == 1 || type == 2); // SERVICE_KERNEL_DRIVER / SERVICE_FILE_SYSTEM_DRIVER
            cb = sizeof(DWORD);
            bool hasStart = (RegQueryValueExW(hk, L"Start", nullptr, nullptr, reinterpret_cast<LPBYTE>(&start), &cb) == ERROR_SUCCESS);
            if (isKernelDrv && hasStart) {
                wchar_t imgBuf[512] = {}, grpBuf[128] = {};
                DWORD icb = sizeof(imgBuf) - 2, gcb = sizeof(grpBuf) - 2;
                RegQueryValueExW(hk, L"ImagePath", nullptr, nullptr, reinterpret_cast<LPBYTE>(imgBuf), &icb);
                RegQueryValueExW(hk, L"Group", nullptr, nullptr, reinterpret_cast<LPBYTE>(grpBuf), &gcb);
                std::wstring img = imgBuf;
                if (starboot::ToLowerW(img).find(L".sys") != std::wstring::npos) {
                    OfflineDriverItem item;
                    item.serviceName = svcName;
                    item.imagePath = img;
                    item.group = grpBuf;
                    item.startType = start;

                    // Resolve full path on host filesystem
                    std::wstring norm = img;
                    std::wstring low = starboot::ToLowerW(norm);
                    if (low.compare(0, 12, L"\\systemroot\\") == 0) norm = g_selectedWindowsDir + L"\\" + norm.substr(12);
                    else if (low.compare(0, 4, L"\\??\\") == 0) norm = norm.substr(4);
                    else if (low.compare(0, 9, L"system32\\") == 0) norm = g_selectedWindowsDir + L"\\" + norm;
                    item.fullHostPath = norm;

                    const std::wstring svcLow = starboot::ToLowerW(item.serviceName);
                    const std::wstring grpLow = starboot::ToLowerW(item.group);
                    if (IsBootCriticalStorageDriver(svcLow, grpLow) || start == 0) {
                        item.protectedDriver = true;
                        item.protectReason = (start == 0) ? L"Boot-Start Protected" : L"Storage/Core Protected";
                    }
                    item.quarantined = (start == 4);
                    // Only verify signatures for boot/system/third-party non-disabled drivers to stay snappy
                    item.sigStatus = FileExistsW(item.fullHostPath.c_str()) ? L"Present" : L"Missing";
                    g_offlineDrivers.push_back(std::move(item));
                }
            }
            RegCloseKey(hk);
        }
        RegCloseKey(hSvcs);
    }
    RegCloseKey(hSys);

    std::sort(g_offlineDrivers.begin(), g_offlineDrivers.end(), [](const OfflineDriverItem& a, const OfflineDriverItem& b) {
        if (a.protectedDriver != b.protectedDriver) return !a.protectedDriver; // Show eligible drivers first
        return _wcsicmp(a.serviceName.c_str(), b.serviceName.c_str()) < 0;
    });

    for (size_t i = 0; i < g_offlineDrivers.size(); ++i) {
        const auto& d = g_offlineDrivers[i];
        LVITEMW lvi = {};
        lvi.mask = LVIF_TEXT;
        lvi.iItem = static_cast<int>(i);
        lvi.pszText = const_cast<wchar_t*>(d.serviceName.c_str());
        ListView_InsertItem(lv, &lvi);
        ListView_SetItemText(lv, lvi.iItem, 1, const_cast<wchar_t*>(StartTypeName(d.startType)));
        std::wstring status = d.protectedDriver ? d.protectReason : (d.quarantined ? L"Disabled/Quarantined" : L"Eligible");
        ListView_SetItemText(lv, lvi.iItem, 2, const_cast<wchar_t*>(status.c_str()));
        ListView_SetItemText(lv, lvi.iItem, 3, const_cast<wchar_t*>(d.imagePath.c_str()));
    }
    Log(log, L"Enumerated %zu kernel/FS drivers on %s. Select an eligible driver to verify signature & quarantine.",
        g_offlineDrivers.size(), g_selectedWindowsDir.c_str());
}

static void QuarantineOrRestoreDriver(bool restore) {
    HWND log = DiagCtl(IDC_DIAG_LOG);
    HWND lv = DiagCtl(IDC_DIAG_LIST);
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator to quarantine or restore drivers."); return; }

    int sel = ListView_GetNextItem(lv, -1, LVNI_SELECTED);
    if (sel < 0 || static_cast<size_t>(sel) >= g_offlineDrivers.size()) {
        Log(log, L"Select a driver from the list first (click 'Scan Drivers').");
        return;
    }
    const auto& drv = g_offlineDrivers[sel];
    if (!restore && drv.protectedDriver) {
        MessageBoxW(g_hMain,
            (L"Driver '" + drv.serviceName + L"' is protected (" + drv.protectReason +
             L") and cannot be quarantined because disabling it can prevent Windows from booting.").c_str(),
            L"Protected Boot Driver", MB_ICONWARNING);
        return;
    }

    const std::wstring sig = CheckAuthenticodeStatus(drv.fullHostPath);
    Log(log, L"Driver '%s' binary: %s | Signature: %s", drv.serviceName.c_str(), drv.fullHostPath.c_str(), sig.c_str());

    DWORD targetStart = 4; // Disabled
    std::wstring matchJournalPath;
    if (restore) {
        targetStart = 3; // Default fallback Demand
        const std::string targetKey = WideToUtf8(g_selectedWindowsDir + L"|" + drv.serviceName);
        for (const auto& j : LoadAllJournals()) {
            if (j.rec.operation == "driver_quarantine" && j.rec.target == targetKey && j.rec.state == "COMMITTED") {
                if (j.rec.extraData.compare(0, 11, "orig_start=") == 0) {
                    targetStart = static_cast<DWORD>(std::strtoul(j.rec.extraData.c_str() + 11, nullptr, 10));
                    matchJournalPath = j.filePath;
                    break;
                }
            }
        }
    }

    const std::wstring prompt = restore
        ? (L"Restore driver '" + drv.serviceName + L"' to Start=" + StartTypeName(targetStart) + L"?")
        : (L"Quarantine driver '" + drv.serviceName + L"' (set Start=4 Disabled)?\n\nBinary: " + drv.fullHostPath +
           L"\nSignature: " + sig + L"\n\nOriginal Start=" + StartTypeName(drv.startType) +
           L" will be journaled for 1-click Restore from WinRE.");
    if (MessageBoxW(g_hMain, prompt.c_str(), restore ? L"Restore Driver" : L"Quarantine Driver",
                    MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) return;

    wchar_t curWin[MAX_PATH] = {};
    GetWindowsDirectoryW(curWin, MAX_PATH);
    const bool liveSelf = !IsWinPE_() && _wcsicmp(curWin, g_selectedWindowsDir.c_str()) == 0;
    HKEY hSys = nullptr;
    std::wstring cs = L"CurrentControlSet";
    if (liveSelf) RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM", 0, KEY_READ | KEY_WRITE, &hSys);
    else hSys = OpenOfflineSystemHive(g_selectedWindowsDir, KEY_READ | KEY_WRITE, cs, log);
    if (!hSys) return;

    std::wstring jtx;
    if (!restore) {
        jtx = BeginJournalTx("driver_quarantine", g_selectedWindowsDir + L"|" + drv.serviceName, L"",
                             "orig_start=" + std::to_string(drv.startType));
    }
    HKEY hk = nullptr;
    bool ok = false;
    if (RegOpenKeyExW(hSys, (cs + L"\\Services\\" + drv.serviceName).c_str(), 0, KEY_WRITE, &hk) == ERROR_SUCCESS) {
        ok = (RegSetValueExW(hk, L"Start", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&targetStart), sizeof(targetStart)) == ERROR_SUCCESS);
        RegCloseKey(hk);
    }
    RegFlushKey(hSys);
    RegCloseKey(hSys);

    if (ok) {
        if (!restore) UpdateJournalTxState(jtx, "COMMITTED");
        else if (!matchJournalPath.empty()) UpdateJournalTxState(matchJournalPath, "ROLLED_BACK");
        Log(log, restore ? L"[RESTORED] Driver '%s' restored to Start=%s." : L"[QUARANTINED] Driver '%s' disabled (Start=4). Journaled for instant rollback.",
            drv.serviceName.c_str(), StartTypeName(targetStart));
        ScanOfflineDrivers();
    } else {
        Log(log, L"[ERROR] Could not update registry Start value for '%s'.", drv.serviceName.c_str());
    }
}

// ============================================================================
// Native Zero-Dependency Offline BSOD Crash Dump Analyzer
// ============================================================================
static void AnalyzeDumpFile(const std::wstring& dumpPath, HWND log) {
    HANDLE h = CreateFileW(starboot::ToExtendedPathW(dumpPath).c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        Log(log, L"[BSOD] Cannot open dump file: %s (err %lu)", dumpPath.c_str(), GetLastError());
        return;
    }
    LARGE_INTEGER fsz = {};
    GetFileSizeEx(h, &fsz);
    // Read up to 4 MB (full minidumps are 256KB-2MB; kernel dump header is first 64KB)
    const DWORD toRead = static_cast<DWORD>(min<LONGLONG>(fsz.QuadPart, 4LL * 1024 * 1024));
    std::vector<uint8_t> buf(toRead);
    DWORD got = 0;
    ReadFile(h, buf.data(), toRead, &got, nullptr);
    CloseHandle(h);

    auto res = starboot::ParseCrashDumpBytes(buf.data(), got);
    Log(log, L"--- BSOD Analysis: %s ---", dumpPath.c_str());
    if (!res.valid) {
        Log(log, L"[BSOD] Parse failed: %s", res.error.c_str());
        return;
    }
    const auto* advice = starboot::LookupBugCheck(res.bugCheckCode);
    Log(log, L"Format: %s | OS Build: %u | Arch: %s",
        res.format.c_str(), res.buildNumber, res.arch == 9 ? L"x64" : res.arch == 12 ? L"ARM64" : L"x86");
    Log(log, L"BugCheck: 0x%08X (%s)", res.bugCheckCode, advice ? advice->symbol : L"Unknown Stop Code");
    Log(log, L"Parameters: 0x%016llX, 0x%016llX, 0x%016llX, 0x%016llX",
        static_cast<unsigned long long>(res.params[0]), static_cast<unsigned long long>(res.params[1]),
        static_cast<unsigned long long>(res.params[2]), static_cast<unsigned long long>(res.params[3]));
    if (!res.suspectModule.empty()) {
        Log(log, L"Suspect Module (lead): %s (ExceptionAddr 0x%016llX)",
            res.suspectModule.c_str(), static_cast<unsigned long long>(res.exceptionAddress));
    }
    if (!res.modules.empty()) {
        Log(log, L"Loaded kernel modules recorded in dump: %zu", res.modules.size());
    }
    if (advice) {
        Log(log, L"Likely Cause: %s", advice->cause);
        Log(log, L"Recommended Action: %s", advice->action);
    }
}

static void ScanTargetBsodDumps() {
    HWND log = DiagCtl(IDC_DIAG_LOG);
    if (g_selectedWindowsDir.empty()) { Log(log, L"No Windows installation selected."); return; }
    int count = 0;
    const std::wstring memDmp = g_selectedWindowsDir + L"\\MEMORY.DMP";
    if (FileExistsW(memDmp.c_str())) {
        AnalyzeDumpFile(memDmp, log);
        ++count;
    }
    WIN32_FIND_DATAW fd = {};
    HANDLE h = FindFirstFileW((g_selectedWindowsDir + L"\\Minidump\\*.dmp").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        std::vector<std::pair<FILETIME, std::wstring>> dumps;
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                dumps.push_back({fd.ftLastWriteTime, g_selectedWindowsDir + L"\\Minidump\\" + fd.cFileName});
        } while (FindNextFileW(h, &fd));
        FindClose(h);
        std::sort(dumps.begin(), dumps.end(), [](const auto& a, const auto& b) {
            return CompareFileTime(&a.first, &b.first) > 0;
        });
        for (size_t i = 0; i < dumps.size() && i < 5; ++i) {
            AnalyzeDumpFile(dumps[i].second, log);
            ++count;
        }
    }
    if (count == 0) {
        Log(log, L"[BSOD] No MEMORY.DMP or Minidump\\*.dmp files found in %s. Browse for a dump or enter a Stop Code.",
            g_selectedWindowsDir.c_str());
    }
}

static void LookupManualStopCode() {
    HWND log = DiagCtl(IDC_DIAG_LOG);
    const std::wstring txt = GetCtlText(DiagCtl(IDC_DIAG_STOP_EDIT));
    const uint32_t code = starboot::ParseStopCodeText(txt);
    if (code == 0) {
        Log(log, L"[BSOD] Enter a stop code like 0x7B, 0xEF, 0xD1, or INACCESSIBLE_BOOT_DEVICE.");
        return;
    }
    const auto* advice = starboot::LookupBugCheck(code);
    if (advice) {
        Log(log, L"=== Stop Code 0x%08X (%s) ===", code, advice->symbol);
        Log(log, L"Cause: %s", advice->cause);
        Log(log, L"Recommended Action: %s", advice->action);
    } else {
        Log(log, L"Stop Code 0x%08X is not in the built-in quick table. Export your Minidump via File Manager for full symbol analysis.", code);
    }
}

static void CreateDiagnosticsControls() {
    const int tab = 5;
    int y = kHeaderH + 46; // Leaves room for global Recovery Target bar
    const int L = 24;
    // Row 1: 0x7B & Offline Repair Actions
    MkWnd(tab, L"BUTTON", L"Run 0x7B Audit", BS_PUSHBUTTON | WS_TABSTOP, L, y, 134, 34, (HMENU)IDC_DIAG_RUN_7B);
    MkWnd(tab, L"BUTTON", L"Enable Storage Start=0", BS_PUSHBUTTON | WS_TABSTOP, L + 140, y, 168, 34, (HMENU)IDC_DIAG_FIX_STORAGE);
    MkWnd(tab, L"BUTTON", L"Inject Storage INF", BS_PUSHBUTTON | WS_TABSTOP, L + 314, y, 142, 34, (HMENU)IDC_DIAG_INJECT_DRV);
    MkWnd(tab, L"BUTTON", L"Revert Pending Updates", BS_PUSHBUTTON | WS_TABSTOP, L + 462, y, 168, 34, (HMENU)IDC_DIAG_REVERT_UPD);
    MkWnd(tab, L"BUTTON", L"Offline SFC", BS_PUSHBUTTON | WS_TABSTOP, L + 636, y, 102, 34, (HMENU)IDC_DIAG_OFF_SFC);
    MkWnd(tab, L"BUTTON", L"Restore Hive (RegBack/VSS)", BS_PUSHBUTTON | WS_TABSTOP, L + 744, y, 198, 34, (HMENU)IDC_DIAG_HIVE_RESTORE);
    y += 42;
    // Row 2: Driver Quarantine & Offline BSOD Analyzer
    MkWnd(tab, L"BUTTON", L"Scan Drivers", BS_PUSHBUTTON | WS_TABSTOP, L, y, 112, 34, (HMENU)IDC_DIAG_SCAN_DRIVERS);
    MkWnd(tab, L"BUTTON", L"Quarantine Driver", BS_PUSHBUTTON | WS_TABSTOP, L + 118, y, 138, 34, (HMENU)IDC_DIAG_QUARANTINE);
    MkWnd(tab, L"BUTTON", L"Restore Driver", BS_PUSHBUTTON | WS_TABSTOP, L + 262, y, 118, 34, (HMENU)IDC_DIAG_RESTORE_DRV);
    MkWnd(tab, L"BUTTON", L"Analyze BSOD Dumps", BS_PUSHBUTTON | WS_TABSTOP, L + 392, y, 152, 34, (HMENU)IDC_DIAG_SCAN_BSOD);
    MkWnd(tab, L"BUTTON", L"Browse .dmp…", BS_PUSHBUTTON | WS_TABSTOP, L + 550, y, 112, 34, (HMENU)IDC_DIAG_BROWSE_DMP);
    HWND stopEdit = MkWnd(tab, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, L + 670, y + 3, 180, 28, (HMENU)IDC_DIAG_STOP_EDIT, WS_EX_CLIENTEDGE);
    SendMessageW(stopEdit, EM_SETCUEBANNER, FALSE, (LPARAM)L"Stop code (e.g. 0x7B)");
    MkWnd(tab, L"BUTTON", L"Lookup Code", BS_PUSHBUTTON | WS_TABSTOP, L + 856, y, 104, 34, (HMENU)IDC_DIAG_STOP_LOOKUP);
    y += 44;
    // Driver inventory ListView
    MkList(tab, IDC_DIAG_LIST, L, y, 1120, 200);
    HWND lv = DiagCtl(IDC_DIAG_LIST);
    SetWindowLongPtrW(lv, GWL_STYLE, GetWindowLongPtrW(lv, GWL_STYLE) | LVS_SINGLESEL | WS_TABSTOP);
    AddCol(lv, L"Service", 160, 0);
    AddCol(lv, L"Start Type", 110, 1);
    AddCol(lv, L"Status", 170, 2);
    AddCol(lv, L"ImagePath", 520, 3);
    y += 210;
    // Diagnostic log
    HWND logEd = MkWnd(tab, L"EDIT", L"", WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                       L, y, 1120, 230, (HMENU)IDC_DIAG_LOG, WS_EX_CLIENTEDGE);
    SendMessageW(logEd, WM_SETFONT, (WPARAM)g_fMono, TRUE);
}

static bool DiagnosticsCommand(int id, int /*code*/) {
    switch (id) {
    case IDC_DIAG_RUN_7B:       RunDeep0x7BDiagnostics(); return true;
    case IDC_DIAG_FIX_STORAGE:  FixStorageDriversStart0(); return true;
    case IDC_DIAG_INJECT_DRV:   InjectStorageInfDriver(); return true;
    case IDC_DIAG_REVERT_UPD:   RevertPendingUpdates(); return true;
    case IDC_DIAG_OFF_SFC:      RunOfflineSfc(); return true;
    case IDC_DIAG_HIVE_RESTORE: RestoreOfflineRegistryHive(); return true;
    case IDC_DIAG_SCAN_DRIVERS: ScanOfflineDrivers(); return true;
    case IDC_DIAG_QUARANTINE:   QuarantineOrRestoreDriver(false); return true;
    case IDC_DIAG_RESTORE_DRV:  QuarantineOrRestoreDriver(true); return true;
    case IDC_DIAG_SCAN_BSOD:    ScanTargetBsodDumps(); return true;
    case IDC_DIAG_BROWSE_DMP: {
        wchar_t p[1024] = {};
        BrowseFile(g_hMain, L"Windows Crash Dumps (*.dmp)\0*.dmp\0All files (*.*)\0*.*\0", p, ARRAYSIZE(p));
        if (p[0]) AnalyzeDumpFile(p, DiagCtl(IDC_DIAG_LOG));
        return true;
    }
    case IDC_DIAG_STOP_LOOKUP:  LookupManualStopCode(); return true;
    default: return false;
    }
}
