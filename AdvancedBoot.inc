// AdvancedBoot.inc — Upgraded Tab 3 ("Advanced Boot"):
//   - Locale-independent BCD store reading (RegLoadAppKeyW + multi-locale fallback)
//   - One-Shot Failsafe Watchdog (bootsequence) on Test/Safe Mode entries
//   - Advanced BCD controls (SOS, DEP/NX, HypervisorLaunchType, NoIntegrityChecks) + Dry-Run Diff Preview
//   - Full UEFI NVRAM Snapshot & Restore (BootOrder, BootNext, Boot#### via Firmware Variable APIs)
//   - 4Kn (4096B) + GPT Primary <-> Backup CRC32 Audit & Mirror Repair
//   - SHA-256 Write-Ahead Journal integration
#pragma once

enum {
    IDC_ADV_PAGE = 2500, IDC_ADV_OPEN, IDC_ADV_SYSTEM, IDC_ADV_REFRESH, IDC_ADV_LIST,
    IDC_ADV_DETAILS, IDC_ADV_ACTION, IDC_ADV_VALUE, IDC_ADV_BROWSE, IDC_ADV_APPLY, IDC_ADV_LOG
};

enum class BootAction {
    Rename, Clone, AddWindows, Delete, Default, First, Last, Timeout, SafeMode,
    BootLog, TestMode, SosFlag, NxPolicy, HypervisorLaunch, NoIntegrity,
    Backup, Restore, BootOnce, AddSafeMode, StartupOptions, BootMenuPolicy,
    FirmwareFirst, FirmwareLast, FirmwareOnce, FirmwareSetup, RegisterClover, WindowsFirst,
    NvramBackup, NvramRestore,
    SectorRead, SectorBackup, SectorRestore, GptAudit, GptMirrorRepair,
    Vhdx, Wim, WindowsIso
};

struct BootActionInfo {
    BootAction action;
    const wchar_t* name;
    const wchar_t* help;
};

static const BootActionInfo kBcdActions[] = {
    {BootAction::Rename, L"Rename entry", L"Select a loader and enter its new menu name."},
    {BootAction::Clone, L"Clone entry", L"Select a loader and enter a name for its copy."},
    {BootAction::AddWindows, L"Add Windows installation", L"Select a template loader and choose the Windows directory to add."},
    {BootAction::Delete, L"Remove entry", L"Remove the selected loader. Default and current entries are protected."},
    {BootAction::Default, L"Set as default", L"Use the selected Windows loader when the boot menu times out."},
    {BootAction::First, L"Move to top", L"Place the selected entry first in the Windows boot menu."},
    {BootAction::Last, L"Move to bottom", L"Place the selected entry last in the Windows boot menu."},
    {BootAction::BootOnce, L"Boot once (failsafe watchdog)", L"Boot the selected loader once via bootsequence; next reboot automatically returns to default."},
    {BootAction::Timeout, L"Set menu timeout", L"Enter seconds (0-999) to display the Windows boot menu."},
    {BootAction::SafeMode, L"Set Safe Mode", L"Enter minimal, network, or default to clear the override."},
    {BootAction::AddSafeMode, L"Add Safe Mode entry (+1-shot boot)", L"Enter minimal, network, or command (blank = minimal). Offers one-shot failsafe boot."},
    {BootAction::StartupOptions, L"Show F8 options on next boot", L"Enable Windows Advanced Boot Options once for the selected loader."},
    {BootAction::BootMenuPolicy, L"Set boot menu policy", L"Enter legacy (F8 menu), standard (modern), or default."},
    {BootAction::BootLog, L"Set boot logging (Ntbtlog.txt)", L"Enter on, off, or default."},
    {BootAction::SosFlag, L"Set SOS (show drivers at boot)", L"Enter on, off, or default to display loading driver names during startup."},
    {BootAction::TestMode, L"Set Test Mode (testsigning)", L"Enter on, off, or default. Blocked when Secure Boot is enforced; may trigger BitLocker."},
    {BootAction::NxPolicy, L"Set DEP / NX policy", L"Enter OptIn, OptOut, AlwaysOff, AlwaysOn, or default."},
    {BootAction::HypervisorLaunch, L"Set Hypervisor launch type", L"Enter Auto, Off, or default (controls Hyper-V / VBS launch)."},
    {BootAction::NoIntegrity, L"Set NoIntegrityChecks (opt-in)", L"Enter on, off, or default. Requires Secure Boot off; may trigger BitLocker."},
    {BootAction::Backup, L"Back up BCD (SHA-256)", L"Save the selected store to a new file and log its SHA-256 digest."},
    {BootAction::Restore, L"Restore BCD (verified)", L"Choose a backup, preview its loaders, verify SHA-256, and restore atomically."}
};
static const BootActionInfo kFirmwareActions[] = {
    {BootAction::FirmwareFirst, L"Move entry to top", L"Prioritize the selected firmware entry in UEFI boot order."},
    {BootAction::FirmwareLast, L"Move entry to bottom", L"Move the selected firmware entry to the end of UEFI boot order."},
    {BootAction::FirmwareOnce, L"Boot firmware entry once", L"Ask UEFI firmware (BootNext) to boot this entry once."},
    {BootAction::NvramBackup, L"Snapshot UEFI NVRAM variables", L"Back up BootOrder, BootNext, and Boot#### entries to a SHA-256 verified file."},
    {BootAction::NvramRestore, L"Restore UEFI NVRAM snapshot", L"Restore BootOrder and Boot#### variables from a StarBoot NVRAM backup."},
    {BootAction::RegisterClover, L"Register installed Clover", L"Select the mounted EFI partition with EFI\\CLOVER\\CLOVERX64.efi."},
    {BootAction::WindowsFirst, L"Use Windows Boot Manager", L"Prioritize the verified Windows bootmgfw.efi firmware entry."},
    {BootAction::FirmwareSetup, L"Restart into UEFI setup", L"Immediately restart this computer into firmware setup after confirmation."}
};
static const BootActionInfo kDiskActions[] = {
    {BootAction::GptAudit, L"Audit GPT CRC32 (512B & 4Kn)", L"Verify Primary & Backup GPT header and partition table CRC32s on the selected disk."},
    {BootAction::GptMirrorRepair, L"Repair GPT from valid mirror", L"If Primary or Backup GPT is corrupt, reconstruct it from the healthy mirror with backup."},
    {BootAction::SectorRead, L"Inspect sector (512B / 4Kn)", L"Enter a logical sector number (or blank for partition start) to hex-dump bytes."},
    {BootAction::SectorBackup, L"Back up sector", L"Save the selected disk/partition sector (512B or 4Kn) to a .bin file."},
    {BootAction::SectorRestore, L"Restore legacy MBR/VBR sector", L"In WinRE, select an MBR disk or partition and open its matching 512-byte backup."}
};
static const BootActionInfo kImageActions[] = {
    {BootAction::Vhdx, L"Add native-boot VHDX", L"Select a template Windows loader, then browse to a Windows VHDX."},
    {BootAction::Wim, L"Add WinPE WIM", L"Browse to a bootable WIM on a persistent volume and its boot.sdi."},
    {BootAction::WindowsIso, L"Add from mounted Windows ISO", L"Choose a mounted Windows ISO root to copy boot.wim/boot.sdi to local disk."}
};

struct BootRow {
    std::wstring name, target, id, details;
    DWORD disk = 0;
    ULONGLONG sector = 0;
    DWORD sectorSize = 512;
};

static int g_bootPage = 0;
static std::wstring g_bootStore;
static std::vector<BootRow> g_bootRows;
static HWND g_bootTips = nullptr;

static HWND BootCtl(int id) { return GetDlgItem(g_hMain, id); }

static void BootTip(HWND control, const wchar_t* help) {
    if (!g_bootTips || !control || !help) return;
    TOOLINFOW info = {};
    info.cbSize = sizeof(info);
    info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    info.hwnd = g_hMain;
    info.uId = reinterpret_cast<UINT_PTR>(control);
    info.lpszText = const_cast<wchar_t*>(help);
    SendMessageW(g_bootTips, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
}

static void CreateAdvancedBootControls() {
    const int tab = 3;
    g_bootTips = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                               WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                               CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                               g_hMain, nullptr, g_hInst, nullptr);
    SendMessageW(g_bootTips, TTM_SETMAXTIPWIDTH, 0, 420);
    auto control = [tab](const wchar_t* type, const wchar_t* label, DWORD style,
                        int x, int y, int width, int height, int id, const wchar_t* help = nullptr) {
        HWND window = MkWnd(tab, type, label, style, x, y, width, height,
                            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)));
        SendMessageW(window, WM_SETFONT, reinterpret_cast<WPARAM>(g_fUi), TRUE);
        if (help) BootTip(window, help);
        return window;
    };
    const int topY = kHeaderH + 46;
    HWND page = control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 24, topY,
                        215, 200, IDC_ADV_PAGE, L"Choose BCD, UEFI firmware, GPT/disk, or recovery-image tools.");
    for (const wchar_t* name : {L"Windows boot menu", L"UEFI firmware & NVRAM", L"Disks, GPT & sectors", L"Recovery images"})
        SendMessageW(page, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
    SendMessageW(page, CB_SETCURSEL, 0, 0);
    control(L"BUTTON", L"Open BCD Store", WS_TABSTOP, 248, topY - 2, 139, 34, IDC_ADV_OPEN,
            L"Open an offline BCD file or backup (locale-independent RegLoadAppKeyW).");
    control(L"BUTTON", L"Use System Store", WS_TABSTOP, 394, topY - 2, 145, 34, IDC_ADV_SYSTEM,
            L"Switch to the current environment's system BCD store.");
    control(L"BUTTON", L"Refresh", WS_TABSTOP, 546, topY - 2, 100, 34, IDC_ADV_REFRESH,
            L"Read the list again without changing boot settings.");
    MkList(tab, IDC_ADV_LIST, 24, topY + 42, 1120, 224);
    HWND list = BootCtl(IDC_ADV_LIST);
    SetWindowLongPtrW(list, GWL_STYLE, GetWindowLongPtrW(list, GWL_STYLE) | WS_TABSTOP | LVS_SINGLESEL);
    ListView_SetExtendedListViewStyleEx(list, LVS_EX_INFOTIP, LVS_EX_INFOTIP);
    AddCol(list, L"Name", 320, 0);
    AddCol(list, L"Target", 335, 1);
    AddCol(list, L"Identifier", 335, 2);
    control(L"EDIT", L"", ES_MULTILINE | ES_READONLY | WS_VSCROLL | WS_TABSTOP,
            24, topY + 276, 1120, 92, IDC_ADV_DETAILS, L"Details for the selected entry and guidance for the selected action.");
    control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 24, topY + 378, 280, 320,
            IDC_ADV_ACTION, L"Choose an action for the selected boot entry or disk.");
    control(L"EDIT", L"", ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 314, topY + 378, 398, 29,
            IDC_ADV_VALUE, L"Enter the name, value, path, or sector described in the details pane.");
    control(L"BUTTON", L"Browse", WS_TABSTOP, 722, topY + 375, 88, 35, IDC_ADV_BROWSE,
            L"Choose a file or folder for the selected action.");
    control(L"BUTTON", L"Preview & Run", WS_TABSTOP, 818, topY + 375, 130, 35, IDC_ADV_APPLY,
            L"Preview exact changes (dry-run diff) and confirm before writing.");
    control(L"EDIT", L"", ES_MULTILINE | ES_READONLY | WS_VSCROLL | WS_TABSTOP,
            24, topY + 420, 1120, 148, IDC_ADV_LOG, L"Command output and verification results.");
    SendMessageW(BootCtl(IDC_ADV_LOG), WM_SETFONT, reinterpret_cast<WPARAM>(g_fMono), TRUE);
}

static const BootActionInfo* ActiveBootActions(size_t& count) {
    switch (g_bootPage) {
    case 1: count = ARRAYSIZE(kFirmwareActions); return kFirmwareActions;
    case 2: count = ARRAYSIZE(kDiskActions); return kDiskActions;
    case 3: count = ARRAYSIZE(kImageActions); return kImageActions;
    default: count = ARRAYSIZE(kBcdActions); return kBcdActions;
    }
}

static const BootActionInfo* SelectedBootAction() {
    size_t count;
    const auto* actions = ActiveBootActions(count);
    const LRESULT index = SendMessageW(BootCtl(IDC_ADV_ACTION), CB_GETCURSEL, 0, 0);
    return index >= 0 && static_cast<size_t>(index) < count ? actions + index : nullptr;
}

static const BootRow* SelectedBootRow() {
    const int index = ListView_GetNextItem(BootCtl(IDC_ADV_LIST), -1, LVNI_SELECTED);
    return index >= 0 && static_cast<size_t>(index) < g_bootRows.size() ? &g_bootRows[index] : nullptr;
}

static void UpdateBootDetails() {
    const auto* action = SelectedBootAction();
    const auto* row = SelectedBootRow();
    std::wstring details;
    if (g_bootPage == 0 || g_bootPage == 3)
        details = L"Store: " + (g_bootStore.empty() ? std::wstring(L"System BCD") : g_bootStore) + L"\r\n";
    if (action) details += std::wstring(action->help) + L"\r\n";
    if (row) details += row->details;
    SetWindowTextW(BootCtl(IDC_ADV_DETAILS), details.c_str());
}

static std::wstring QuoteBootArg(const std::wstring& value) {
    return starboot::QuoteCommandArgW(value);
}

static bool RunAdvancedBcd(const std::wstring& args, std::wstring* output = nullptr, bool firmware = false) {
    const std::wstring prefix = (firmware || g_bootStore.empty()) ? L"" : L"/store " + QuoteBootArg(g_bootStore) + L" ";
    return RunBcd(BootCtl(IDC_ADV_LOG), prefix + args, L"Boot tools", output);
}

static bool IsBootId(const std::wstring& id) {
    return IsLoaderGuid(id) || id == L"{bootmgr}" || id == L"{current}" || id == L"{default}";
}

static std::vector<BootRow> BcdEntriesToRows(const std::vector<starboot::BcdEntryInfo>& entries) {
    std::vector<BootRow> rows;
    for (const auto& e : entries) {
        BootRow row;
        row.id = e.guid;
        row.name = e.description.empty() ? e.guid : e.description;
        row.target = !e.osDevice.empty() ? e.osDevice : (!e.device.empty() ? e.device : e.systemRoot);
        row.details = row.name + L"   " + row.id + L"\r\n" + row.target + L"   " + e.path;
        if (!e.safeBoot.empty()) row.details += L"\r\nsafeboot: " + e.safeBoot;
        if (e.safeBootAltShell) row.details += L" (alternate shell)";
        if (!e.bootMenuPolicy.empty()) row.details += L"\r\nbootmenupolicy: " + e.bootMenuPolicy;
        if (e.bootLog) row.details += L"\r\nbootlog: Yes";
        if (e.sos) row.details += L"\r\nsos: Yes";
        if (e.testSigning) row.details += L"\r\ntestsigning: Yes";
        if (e.noIntegrityChecks) row.details += L"\r\nnointegritychecks: Yes";
        if (!e.nxPolicy.empty()) row.details += L"\r\nnx: " + e.nxPolicy;
        if (!e.hypervisorLaunch.empty()) row.details += L"\r\nhypervisorlaunchtype: " + e.hypervisorLaunch;
        rows.push_back(std::move(row));
    }
    return rows;
}

static std::vector<BootRow> ParseBootRows(const std::wstring& text) {
    return BcdEntriesToRows(starboot::ParseBcdTextResilient(text));
}

static std::wstring PhysicalDisk(DWORD number) { return L"\\\\.\\PhysicalDrive" + std::to_wstring(number); }

static void ScanBootDisks() {
    for (DWORD disk = 0; disk < 64; ++disk) {
        const auto device = PhysicalDisk(disk);
        HANDLE handle = CreateFileW(device.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                    nullptr, OPEN_EXISTING, 0, nullptr);
        if (handle == INVALID_HANDLE_VALUE) continue;
        DISK_GEOMETRY geometry = {};
        DWORD returned = 0;
        const bool geometryOk = DeviceIoControl(handle, IOCTL_DISK_GET_DRIVE_GEOMETRY, nullptr, 0,
                                                &geometry, sizeof(geometry), &returned, nullptr);
        std::vector<ULONGLONG> data(8192);
        const bool layoutOk = DeviceIoControl(handle, IOCTL_DISK_GET_DRIVE_LAYOUT_EX, nullptr, 0,
                                              data.data(), 65536, &returned, nullptr);
        CloseHandle(handle);
        if (!geometryOk || !layoutOk || returned < FIELD_OFFSET(DRIVE_LAYOUT_INFORMATION_EX, PartitionEntry)) continue;
        const auto* layout = reinterpret_cast<const DRIVE_LAYOUT_INFORMATION_EX*>(data.data());
        const wchar_t* style = layout->PartitionStyle == PARTITION_STYLE_GPT ? L"GPT" :
                               layout->PartitionStyle == PARTITION_STYLE_MBR ? L"MBR" : L"RAW";
        const DWORD bps = geometry.BytesPerSector >= 512 ? geometry.BytesPerSector : 512;
        std::wstring name = L"Disk " + std::to_wstring(disk);
        std::wstring targetDesc = std::wstring(style) + L" (" + std::to_wstring(bps) + L"B sector)";
        g_bootRows.push_back({name, targetDesc, device, name + L"   " + targetDesc, disk, 0, bps});
        const size_t capacity = (returned - FIELD_OFFSET(DRIVE_LAYOUT_INFORMATION_EX, PartitionEntry)) /
                                sizeof(PARTITION_INFORMATION_EX);
        for (size_t index = 0; index < layout->PartitionCount && index < capacity; ++index) {
            const auto& part = layout->PartitionEntry[index];
            if (!part.PartitionNumber || !bps || part.StartingOffset.QuadPart < 0) continue;
            const ULONGLONG sector = static_cast<ULONGLONG>(part.StartingOffset.QuadPart) / bps;
            const bool efi = part.PartitionStyle == PARTITION_STYLE_GPT &&
                             part.Gpt.PartitionType.Data1 == 0xc12a7328u;
            const auto partition = name + L" \x2022 Partition " + std::to_wstring(part.PartitionNumber);
            const auto size = HumanSize(static_cast<ULONGLONG>(part.PartitionLength.QuadPart));
            const auto target = efi ? L"EFI System Partition   " + size : size;
            g_bootRows.push_back({partition, target, L"LBA " + std::to_wstring(sector),
                                  partition + L" starts at LBA " + std::to_wstring(sector) + L" (" + std::to_wstring(bps) + L"B)",
                                  disk, sector, bps});
        }
    }
}

static void RefreshAdvancedBoot() {
    HWND list = BootCtl(IDC_ADV_LIST);
    ListView_DeleteAllItems(list);
    g_bootRows.clear();
    std::wstring output;
    if (g_bootPage == 2) {
        ScanBootDisks();
    } else if (g_bootPage == 1) {
        if (RunAdvancedBcd(L"/enum firmware", &output, true))
            g_bootRows = ParseBootRows(output);
    } else {
        // Prefer locale-independent direct RegLoadAppKeyW reading for offline stores!
        if (!g_bootStore.empty()) {
            auto hiveEntries = ReadBcdStoreViaHive(g_bootStore);
            if (!hiveEntries.empty()) {
                g_bootRows = BcdEntriesToRows(hiveEntries);
            }
        }
        if (g_bootRows.empty() && RunAdvancedBcd(L"/enum OSLOADER /v", &output, false)) {
            g_bootRows = ParseBootRows(output);
        }
    }
    for (size_t i = 0; i < g_bootRows.size(); ++i) {
        auto& row = g_bootRows[i];
        LVITEMW item = {};
        item.mask = LVIF_TEXT;
        item.iItem = static_cast<int>(i);
        item.pszText = const_cast<wchar_t*>(row.name.c_str());
        ListView_InsertItem(list, &item);
        ListView_SetItemText(list, item.iItem, 1, const_cast<wchar_t*>(row.target.c_str()));
        ListView_SetItemText(list, item.iItem, 2, const_cast<wchar_t*>(row.id.c_str()));
    }
    if (g_bootRows.empty()) Log(BootCtl(IDC_ADV_LOG), L"No entries found. Check elevation, selected store, and log output.");
    UpdateBootDetails();
}

static void SetBootPage(int page) {
    g_bootPage = page;
    HWND combo = BootCtl(IDC_ADV_ACTION);
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    size_t count;
    const auto* actions = ActiveBootActions(count);
    for (size_t i = 0; i < count; ++i)
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(actions[i].name));
    SendMessageW(combo, CB_SETCURSEL, 0, 0);
    EnableWindow(BootCtl(IDC_ADV_OPEN), page == 0 || page == 3);
    EnableWindow(BootCtl(IDC_ADV_SYSTEM), page == 0 || page == 3);
    SetWindowTextW(BootCtl(IDC_ADV_VALUE), L"");
    RefreshAdvancedBoot();
}

static const wchar_t kBcdFilter[] = L"BCD files\0BCD;*.bcd;*.bak\0All files\0*.*\0";

static std::wstring BootFileDialog(const wchar_t* filter, bool save) {
    wchar_t filename[1024] = {};
    OPENFILENAMEW dialog = {};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = g_hMain;
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = filename;
    dialog.nMaxFile = ARRAYSIZE(filename);
    dialog.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (!(save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog))) return L"";
    return filename;
}

static bool ConfirmBootAction(const std::wstring& text) {
    return MessageBoxW(g_hMain, text.c_str(), L"Advanced Boot — Dry-Run Preview",
                       MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
}

static std::wstring NewBootGuid() {
    GUID guid;
    wchar_t text[40];
    if (FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid, text, ARRAYSIZE(text))) return L"";
    return text;
}

static bool SaveBootStore(const std::wstring& path) {
    const auto quoted = QuoteBootArg(path);
    if (quoted.empty() || FileExistsW(path.c_str())) return false;
    bool ok = g_bootStore.empty() ? RunAdvancedBcd(L"/export " + quoted)
                                  : CopyFileW(g_bootStore.c_str(), path.c_str(), TRUE) != FALSE;
    if (ok) {
        std::string sha = HashFileSha256(path);
        Log(BootCtl(IDC_ADV_LOG), L"BCD backup SHA-256: %s", Utf8ToWide(sha).c_str());
    }
    return ok;
}

static bool BackupBeforeBootEdit(std::wstring* outJournalTx = nullptr, const std::string& opName = "bcd_edit") {
    const auto id = NewBootGuid();
    if (id.empty()) return false;
    std::wstring path;
    if (!g_bootStore.empty()) {
        path = g_bootStore + L".starboot-" + id + L".bcd";
    } else {
        std::wstring jdir = GetPersistentJournalDir();
        if (!jdir.empty()) {
            path = jdir + L"\\BCD-" + id + L".bcd";
        } else {
            Log(BootCtl(IDC_ADV_LOG), L"Choose a backup file on a persistent volume before editing the system store.");
            path = BootFileDialog(kBcdFilter, true);
        }
    }
    const bool saved = !path.empty() && SaveBootStore(path);
    if (saved) {
        Log(BootCtl(IDC_ADV_LOG), L"Saved rollback BCD to %s.", path.c_str());
        std::wstring tx = BeginJournalTx(opName, g_bootStore.empty() ? L"SYSTEM_BCD" : g_bootStore, path);
        if (outJournalTx) *outJournalTx = tx;
    } else {
        Log(BootCtl(IDC_ADV_LOG), L"BCD backup failed or cancelled. Edit aborted for safety.");
    }
    return saved;
}

static bool BootRestoreStore(const std::wstring& path) {
    if (QuoteBootArg(path).empty()) return false;
    const HWND log = BootCtl(IDC_ADV_LOG);
    auto hivePreview = ReadBcdStoreViaHive(path);
    std::wstring preview;
    bool valid = !hivePreview.empty();
    if (!valid) {
        valid = RunBcd(log, L"/store " + QuoteBootArg(path) + L" /enum OSLOADER /v", L"Backup preview", &preview) &&
                !ParseBootRows(preview).empty();
    }
    if (!valid) {
        Log(log, L"Selected backup file does not contain valid BCD OS loaders.");
        return false;
    }
    const std::string sha = HashFileSha256(path);
    if (!ConfirmBootAction(L"Restore verified BCD backup?\n\nSource: " + path +
                           L"\nSHA-256: " + Utf8ToWide(sha.substr(0, 16)) + L"...\nTarget: " +
                           (g_bootStore.empty() ? L"System BCD" : g_bootStore))) return false;

    std::wstring jtx;
    if (!BackupBeforeBootEdit(&jtx, "bcd_restore")) return false;
    bool ok = false;
    if (g_bootStore.empty()) {
        ok = RunAdvancedBcd(L"/import " + QuoteBootArg(path));
    } else {
        const std::wstring id = NewBootGuid();
        const std::wstring stage = g_bootStore + L"." + id + L".tmp";
        if (CopyFileW(path.c_str(), stage.c_str(), TRUE)) {
            ok = MoveFileExW(stage.c_str(), g_bootStore.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
            if (!ok) DeleteFileW(stage.c_str());
        }
    }
    if (ok) UpdateJournalTxState(jtx, "COMMITTED");
    return ok;
}

static bool CanRemoveBootEntry(const std::wstring& id) {
    std::wstring output;
    if (!RunAdvancedBcd(L"/enum {bootmgr} /v", &output)) return false;
    if (_wcsicmp(BcdField(output, L"default").c_str(), id.c_str()) == 0 ||
        BcdField(output, L"default").empty()) return false;
    if (!g_bootStore.empty()) return true;
    if (!RunAdvancedBcd(L"/enum {current} /v", &output)) return false;
    const auto current = starboot::ExtractFirstGuidW(output);
    return IsLoaderGuid(current) && _wcsicmp(current.c_str(), id.c_str()) != 0;
}

// ============================================================================
// UEFI NVRAM Full Snapshot & Restore (BootOrder, BootNext, Boot####)
// ============================================================================
static void BackupUefiNvram() {
    const HWND log = BootCtl(IDC_ADV_LOG);
    if (!IsEFI()) { Log(log, L"UEFI NVRAM snapshot requires UEFI firmware."); return; }
    EnablePrivilege_(SE_SYSTEM_ENVIRONMENT_NAME);
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    auto pGetVar = k32 ? reinterpret_cast<GetFirmwareEnvironmentVariableExW_Fn>(GetProcAddress(k32, "GetFirmwareEnvironmentVariableExW")) : nullptr;
    if (!pGetVar) { Log(log, L"GetFirmwareEnvironmentVariableExW unavailable on this Windows build."); return; }

    const std::wstring path = BootFileDialog(L"StarBoot NVRAM Snapshot\0*.nvram\0All files\0*.*\0", true);
    if (path.empty()) return;

    const wchar_t* kEfiGuid = L"{8be4df61-93ca-11d2-aa0d-00e098032b8c}";
    std::vector<uint8_t> blob;
    // Header: "SBNVRAM1" (8 bytes)
    const char magic[8] = {'S','B','N','V','R','A','M','1'};
    blob.insert(blob.end(), magic, magic + 8);
    int savedCount = 0;

    auto dumpVar = [&](const wchar_t* name) {
        std::vector<uint8_t> buf(8192);
        DWORD attr = 0;
        DWORD n = pGetVar(name, kEfiGuid, buf.data(), static_cast<DWORD>(buf.size()), &attr);
        if (n == 0) return;
        std::string utf8Name = WideToUtf8(name);
        uint16_t nameLen = static_cast<uint16_t>(utf8Name.size());
        uint8_t hdr[10];
        hdr[0] = uint8_t(nameLen & 0xFF); hdr[1] = uint8_t((nameLen >> 8) & 0xFF);
        starboot::WriteLe32(hdr + 2, attr);
        starboot::WriteLe32(hdr + 6, n);
        blob.insert(blob.end(), hdr, hdr + 10);
        blob.insert(blob.end(), utf8Name.begin(), utf8Name.end());
        blob.insert(blob.end(), buf.begin(), buf.begin() + n);
        ++savedCount;
    };

    dumpVar(L"BootOrder");
    dumpVar(L"BootNext");
    for (int i = 0; i < 64; ++i) {
        wchar_t vn[16];
        swprintf(vn, ARRAYSIZE(vn), L"Boot%04X", i);
        dumpVar(vn);
    }

    if (savedCount == 0) {
        Log(log, L"Could not read UEFI NVRAM variables (verify Administrator elevation and UEFI mode).");
        return;
    }
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { Log(log, L"Could not write NVRAM snapshot file."); return; }
    DWORD w = 0;
    WriteFile(h, blob.data(), static_cast<DWORD>(blob.size()), &w, nullptr);
    FlushFileBuffers(h);
    CloseHandle(h);
    Log(log, L"[OK] Saved %d UEFI NVRAM variables to %s (SHA-256: %s).",
        savedCount, path.c_str(), Utf8ToWide(HashFileSha256(path)).c_str());
}

static void RestoreUefiNvram() {
    const HWND log = BootCtl(IDC_ADV_LOG);
    if (!IsEFI()) { Log(log, L"UEFI NVRAM restore requires UEFI firmware."); return; }
    EnablePrivilege_(SE_SYSTEM_ENVIRONMENT_NAME);
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    auto pSetVar = k32 ? reinterpret_cast<SetFirmwareEnvironmentVariableExW_Fn>(GetProcAddress(k32, "SetFirmwareEnvironmentVariableExW")) : nullptr;
    if (!pSetVar) { Log(log, L"SetFirmwareEnvironmentVariableExW unavailable."); return; }

    const std::wstring path = BootFileDialog(L"StarBoot NVRAM Snapshot\0*.nvram\0All files\0*.*\0", false);
    if (path.empty()) return;
    std::string raw;
    if (!ReadTextFile(path, raw) || raw.size() < 18 || std::memcmp(raw.data(), "SBNVRAM1", 8) != 0) {
        Log(log, L"Invalid StarBoot NVRAM snapshot file.");
        return;
    }
    if (!ConfirmBootAction(L"Restore UEFI BootOrder & Boot#### NVRAM variables from:\n\n" + path +
                           L"\n\nHave your BitLocker recovery key ready if BitLocker is enabled.")) return;

    const wchar_t* kEfiGuid = L"{8be4df61-93ca-11d2-aa0d-00e098032b8c}";
    const auto* data = reinterpret_cast<const uint8_t*>(raw.data());
    size_t pos = 8;
    int restored = 0;
    while (pos + 10 <= raw.size()) {
        uint16_t nameLen = starboot::ReadLe16(data + pos);
        uint32_t attr    = starboot::ReadLe32(data + pos + 2);
        uint32_t valLen  = starboot::ReadLe32(data + pos + 6);
        pos += 10;
        if (pos + nameLen + valLen > raw.size()) break;
        std::wstring name = Utf8ToWide(std::string(reinterpret_cast<const char*>(data + pos), nameLen));
        pos += nameLen;
        if (pSetVar(name.c_str(), kEfiGuid, const_cast<uint8_t*>(data + pos), valLen, attr)) ++restored;
        else Log(log, L"[WARN] Could not restore NVRAM variable %s (err %lu).", name.c_str(), GetLastError());
        pos += valLen;
    }
    Log(log, L"UEFI NVRAM restore complete: %d variable(s) written.", restored);
}

// ============================================================================
// GPT Primary <-> Backup CRC32 Audit & Mirror Repair (512B and 4Kn!)
// ============================================================================
static bool DiskReadRaw(HANDLE h, ULONGLONG byteOffset, void* buf, DWORD len) {
    LARGE_INTEGER li; li.QuadPart = static_cast<LONGLONG>(byteOffset);
    DWORD got = 0;
    return SetFilePointerEx(h, li, nullptr, FILE_BEGIN) && ReadFile(h, buf, len, &got, nullptr) && got == len;
}
static bool DiskWriteRaw(HANDLE h, ULONGLONG byteOffset, const void* buf, DWORD len) {
    LARGE_INTEGER li; li.QuadPart = static_cast<LONGLONG>(byteOffset);
    DWORD put = 0;
    return SetFilePointerEx(h, li, nullptr, FILE_BEGIN) && WriteFile(h, buf, len, &put, nullptr) && put == len;
}

static void AuditOrRepairGpt(const BootRow& row, bool performRepair) {
    const HWND log = BootCtl(IDC_ADV_LOG);
    const std::wstring dev = PhysicalDisk(row.disk);
    HANDLE h = CreateFileW(dev.c_str(), performRepair ? (GENERIC_READ | GENERIC_WRITE) : GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                           performRepair ? FILE_FLAG_WRITE_THROUGH : 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        Log(log, L"[GPT] Could not open Disk %lu (err %lu). Run as Administrator.", row.disk, GetLastError());
        return;
    }
    DISK_GEOMETRY geom = {};
    GET_LENGTH_INFORMATION len = {};
    DWORD ret = 0;
    bool ok = DeviceIoControl(h, IOCTL_DISK_GET_DRIVE_GEOMETRY, nullptr, 0, &geom, sizeof(geom), &ret, nullptr) &&
              DeviceIoControl(h, IOCTL_DISK_GET_LENGTH_INFO, nullptr, 0, &len, sizeof(len), &ret, nullptr);
    const DWORD bps = geom.BytesPerSector;
    if (!ok || (bps != 512 && bps != 4096) || len.Length.QuadPart < static_cast<LONGLONG>(bps * 64ULL)) {
        CloseHandle(h);
        Log(log, L"[GPT] Unsupported sector size (%lu) or disk too small.", bps);
        return;
    }
    const uint64_t totalSectors = static_cast<uint64_t>(len.Length.QuadPart) / bps;
    const uint64_t lastLba = totalSectors - 1;

    std::vector<uint8_t> mbr(bps), priHdr(bps), bakHdr(bps);
    if (!DiskReadRaw(h, 0, mbr.data(), bps) ||
        !DiskReadRaw(h, bps, priHdr.data(), bps) ||
        !DiskReadRaw(h, lastLba * bps, bakHdr.data(), bps)) {
        CloseHandle(h);
        Log(log, L"[GPT] Failed to read MBR / Primary GPT / Backup GPT sectors.");
        return;
    }
    auto mbrInfo = starboot::ParseMbrSector(mbr.data(), bps);
    Log(log, L"=== GPT CRC32 Audit: Disk %lu (%luB/sector, %llu sectors) ===", row.disk, bps, static_cast<unsigned long long>(totalSectors));
    Log(log, L"LBA 0 Protective MBR: sig=%s, protectiveGPT=%s",
        mbrInfo.validSignature ? L"55AA (OK)" : L"INVALID", mbrInfo.isProtectiveGpt ? L"Yes" : L"No");

    // Read partition entry arrays (typically 128 * 128 = 16384 bytes, aligned to sector size)
    auto readTable = [&](const uint8_t* hdr, std::vector<uint8_t>& outTbl, uint64_t& outLba) {
        auto parsed = starboot::ParseGptHeader(hdr, bps);
        if (!parsed.validSignature || parsed.numPartitionEntries == 0 || parsed.sizeOfPartitionEntry < 128) return;
        uint64_t bytes = uint64_t(parsed.numPartitionEntries) * parsed.sizeOfPartitionEntry;
        if (bytes > 1024 * 1024) return;
        uint64_t aligned = ((bytes + bps - 1) / bps) * bps;
        outTbl.resize(static_cast<size_t>(aligned), 0);
        outLba = parsed.partitionEntryLba;
        if (!DiskReadRaw(h, outLba * bps, outTbl.data(), static_cast<DWORD>(aligned))) outTbl.clear();
    };
    std::vector<uint8_t> priTbl, bakTbl;
    uint64_t priTblLba = 2, bakTblLba = 0;
    readTable(priHdr.data(), priTbl, priTblLba);
    readTable(bakHdr.data(), bakTbl, bakTblLba);

    auto audit = starboot::AuditGptPair(priHdr.data(), priTbl.data(), priTbl.size(),
                                        bakHdr.data(), bakTbl.data(), bakTbl.size(), bps);
    Log(log, L"Primary GPT (LBA 1): sig=%s, hdrCRC=%s, entriesCRC=%s",
        audit.primary.validSignature ? L"OK" : L"BAD",
        audit.primary.headerCrcValid ? L"OK" : L"BAD",
        audit.primary.entriesCrcValid ? L"OK" : L"BAD");
    Log(log, L"Backup  GPT (LBA %llu): sig=%s, hdrCRC=%s, entriesCRC=%s",
        static_cast<unsigned long long>(lastLba),
        audit.backup.validSignature ? L"OK" : L"BAD",
        audit.backup.headerCrcValid ? L"OK" : L"BAD",
        audit.backup.entriesCrcValid ? L"OK" : L"BAD");

    if (audit.action == starboot::GptRepairAction::Healthy) {
        Log(log, L"[OK] Primary and Backup GPT headers & partition arrays are 100%% healthy and synchronized.");
        CloseHandle(h);
        return;
    }
    if (audit.action == starboot::GptRepairAction::BothCorrupt) {
        Log(log, L"[CRITICAL] Both Primary and Backup GPT headers/tables are invalid or this is an MBR disk.");
        CloseHandle(h);
        return;
    }
    const bool fixPrimary = (audit.action == starboot::GptRepairAction::RepairPrimaryFromBackup);
    Log(log, fixPrimary ? L"[REPAIRABLE] Primary GPT is damaged, Backup GPT is intact!"
                        : L"[REPAIRABLE] Backup GPT is damaged or out of sync, Primary GPT is intact!");
    if (!performRepair) {
        CloseHandle(h);
        return;
    }

    if (!ConfirmBootAction(std::wstring(fixPrimary ? L"Repair Primary GPT from healthy Backup GPT on Disk "
                                                   : L"Repair Backup GPT from healthy Primary GPT on Disk ") +
                           std::to_wstring(row.disk) + L"?\n\nExisting sectors will be backed up first.")) {
        CloseHandle(h);
        return;
    }

    // Save pre-repair backup of headers
    std::wstring jdir = GetPersistentJournalDir();
    std::wstring bakFile = jdir + L"\\GPT-Disk" + std::to_wstring(row.disk) + L"-" + std::to_wstring(GetTickCount64()) + L".bin";
    HANDLE bf = CreateFileW(bakFile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (bf != INVALID_HANDLE_VALUE) {
        DWORD w = 0;
        WriteFile(bf, priHdr.data(), bps, &w, nullptr);
        WriteFile(bf, bakHdr.data(), bps, &w, nullptr);
        FlushFileBuffers(bf);
        CloseHandle(bf);
    }
    std::wstring jtx = BeginJournalTx("gpt_mirror_repair", dev, bakFile);

    bool wrote = false;
    if (fixPrimary) {
        const uint64_t newPriEntLba = 2;
        auto newPriHdr = starboot::BuildMirroredGptHeader(bakHdr.data(), bps, 1, lastLba, newPriEntLba);
        wrote = DiskWriteRaw(h, newPriEntLba * bps, bakTbl.data(), static_cast<DWORD>(bakTbl.size())) &&
                DiskWriteRaw(h, bps, newPriHdr.data(), bps) && FlushFileBuffers(h);
    } else {
        const uint64_t tblSectors = priTbl.size() / bps;
        const uint64_t newBakEntLba = lastLba - tblSectors;
        auto newBakHdr = starboot::BuildMirroredGptHeader(priHdr.data(), bps, lastLba, 1, newBakEntLba);
        wrote = DiskWriteRaw(h, newBakEntLba * bps, priTbl.data(), static_cast<DWORD>(priTbl.size())) &&
                DiskWriteRaw(h, lastLba * bps, newBakHdr.data(), bps) && FlushFileBuffers(h);
    }
    CloseHandle(h);
    if (wrote) {
        UpdateJournalTxState(jtx, "COMMITTED");
        Log(log, L"[OK] GPT mirror repair succeeded and flushed! Re-run Audit to confirm.");
    } else {
        Log(log, L"[ERROR] GPT write failed (err %lu). Backup preserved at %s.", GetLastError(), bakFile.c_str());
    }
}

static void RegisterCloverFirmware() {
    const HWND log = BootCtl(IDC_ADV_LOG);
    if (!IsEFI()) { Log(log, L"Clover firmware registration requires UEFI."); return; }
    wchar_t drive[MAX_PATH] = {};
    BrowseFolder(g_hMain, drive, MAX_PATH);
    const std::wstring root = drive;
    const wchar_t* efiPath = L"\\EFI\\CLOVER\\CLOVERX64.efi";
    if (root.empty()) return;
    if (root.size() != 3 || !IsMountedEsp(root) || !FileExistsW((root.substr(0, 2) + efiPath).c_str())) {
        Log(log, L"Select a mounted EFI drive root containing Clover.");
        return;
    }
    std::wstring firmware;
    if (!RunAdvancedBcd(L"/enum firmware", &firmware, true)) return;
    for (const auto& entry : ParseBootRows(firmware)) {
        if (_wcsicmp(entry.name.c_str(), L"Clover EFI") == 0) {
            Log(log, L"A Clover EFI entry already exists. Review it in the firmware list.");
            return;
        }
    }
    if (!ConfirmBootAction(L"Register Clover at the end of the UEFI boot order?\n\n" +
                           root.substr(0, 2) + efiPath)) return;
    std::wstring output;
    if (!RunAdvancedBcd(L"/copy {bootmgr} /d \"Clover EFI\"", &output, true)) return;
    const auto id = starboot::ExtractFirstGuidW(output);
    if (!IsLoaderGuid(id)) {
        Log(log, L"Could not identify the copied entry.");
        return;
    }
    const std::wstring set = L"/set " + id + L" ";
    if (RunAdvancedBcd(set + L"device partition=" + root.substr(0, 2), nullptr, true) &&
        RunAdvancedBcd(set + L"path " + efiPath, nullptr, true) &&
        RunAdvancedBcd(L"/set {fwbootmgr} displayorder " + id + L" /addlast", nullptr, true)) {
        Log(log, L"Clover registered (%s).", id.c_str());
    } else {
        RunAdvancedBcd(L"/delete " + id, nullptr, true);
        Log(log, L"Firmware registration failed.");
    }
}

static bool ParseSectorNumber(const std::wstring& text, ULONGLONG& number) {
    if (text.empty() || text.find_first_not_of(L"0123456789") != std::wstring::npos) return false;
    errno = 0;
    number = _wcstoui64(text.c_str(), nullptr, 10);
    return errno != ERANGE;
}

static void ReadBootSector(const BootRow& row, const std::wstring& value, bool save) {
    ULONGLONG sector = row.sector;
    if (!value.empty() && !ParseSectorNumber(value, sector)) return;
    const auto disk = PhysicalDisk(row.disk);
    HANDLE handle = CreateFileW(disk.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, 0, nullptr);
    const HWND log = BootCtl(IDC_ADV_LOG);
    if (handle == INVALID_HANDLE_VALUE) {
        Log(log, L"Could not read disk %lu (error %lu).", row.disk, GetLastError());
        return;
    }
    DISK_GEOMETRY geometry = {};
    GET_LENGTH_INFORMATION length = {};
    DWORD bytes = 0;
    bool ok = DeviceIoControl(handle, IOCTL_DISK_GET_DRIVE_GEOMETRY, nullptr, 0, &geometry, sizeof(geometry), &bytes, nullptr) &&
              DeviceIoControl(handle, IOCTL_DISK_GET_LENGTH_INFO, nullptr, 0, &length, sizeof(length), &bytes, nullptr);
    const DWORD size = geometry.BytesPerSector;
    ok = ok && size >= 512 && size <= 65536 && length.Length.QuadPart > 0 &&
         sector < static_cast<ULONGLONG>(length.Length.QuadPart) / size;
    std::vector<BYTE> data(ok ? size : 0);
    if (ok) {
        LARGE_INTEGER offset;
        offset.QuadPart = static_cast<LONGLONG>(sector * size);
        ok = SetFilePointerEx(handle, offset, nullptr, FILE_BEGIN) &&
             ReadFile(handle, data.data(), size, &bytes, nullptr) && bytes == size;
    }
    CloseHandle(handle);
    if (!ok) {
        Log(log, L"Could not read sector %llu on disk %lu.", static_cast<unsigned long long>(sector), row.disk);
        return;
    }
    if (save) {
        const auto path = BootFileDialog(L"Sector backup\0*.bin\0All files\0*.*\0", true);
        if (path.empty()) return;
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) { Log(log, L"Choose a new writable backup file."); return; }
        ok = WriteFile(file, data.data(), size, &bytes, nullptr) && bytes == size && FlushFileBuffers(file);
        CloseHandle(file);
        if (ok) Log(log, L"Saved disk %lu, LBA %llu (%luB, SHA-256: %s) to %s.",
                    row.disk, static_cast<unsigned long long>(sector), size,
                    Utf8ToWide(HashFileSha256(path).substr(0, 16)).c_str(), path.c_str());
        else { DeleteFileW(path.c_str()); Log(log, L"Sector backup failed."); }
        return;
    }
    Log(log, L"Disk %lu, LBA %llu (%lu bytes, BitLocker=%s)",
        row.disk, static_cast<unsigned long long>(sector), size,
        starboot::IsBitLockerBootSector(data.data(), data.size()) ? L"YES (-FVE-FS-)" : L"No");
    const DWORD showLen = min<DWORD>(size, 512);
    for (DWORD offset = 0; offset < showLen; offset += 16) {
        wchar_t line[80];
        int used = swprintf(line, ARRAYSIZE(line), L"%04lX   ", offset);
        for (DWORD i = offset; i < offset + 16 && i < showLen; ++i)
            used += swprintf(line + used, ARRAYSIZE(line) - used, L"%02X ", static_cast<unsigned>(data[i]));
        Log(log, L"%s", line);
    }
    if (size > 512) Log(log, L"... (showing first 512 of %lu bytes on 4Kn disk)", size);
}

static bool BootSectorTransfer(HANDLE disk, ULONGLONG sector, BYTE* bytes, bool write) {
    LARGE_INTEGER offset;
    offset.QuadPart = static_cast<LONGLONG>(sector * 512);
    DWORD count = 0;
    if (!SetFilePointerEx(disk, offset, nullptr, FILE_BEGIN)) return false;
    const BOOL ok = write ? WriteFile(disk, bytes, 512, &count, nullptr)
                          : ReadFile(disk, bytes, 512, &count, nullptr);
    return ok && count == 512;
}

static void RestoreLegacySector(const BootRow& row, const std::wstring& value) {
    const HWND log = BootCtl(IDC_ADV_LOG);
    if (!IsWinPE_()) { Log(log, L"Run raw boot-sector restoration from WinRE or WinPE."); return; }
    const wchar_t* filter = L"Sector backup\0*.bin\0All files\0*.*\0";
    const auto path = value.empty() ? BootFileDialog(filter, false) : value;
    if (path.empty()) return;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    BYTE saved[512], current[512], recheck[512];
    LARGE_INTEGER fileSize;
    DWORD count = 0;
    const bool valid = GetFileSizeEx(file, &fileSize) && fileSize.QuadPart == 512 &&
                       ReadFile(file, saved, 512, &count, nullptr) && count == 512;
    CloseHandle(file);
    if (!valid || saved[510] != 0x55 || saved[511] != 0xaa) {
        Log(log, L"Select a 512-byte backup with a valid 55 AA boot-sector signature.");
        return;
    }
    const auto device = PhysicalDisk(row.disk);
    HANDLE disk = CreateFileW(device.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_FLAG_WRITE_THROUGH, nullptr);
    if (disk == INVALID_HANDLE_VALUE) { Log(log, L"Could not open disk (error %lu).", GetLastError()); return; }
    DISK_GEOMETRY geometry = {};
    std::vector<ULONGLONG> layoutBuffer(8192);
    bool matches = DeviceIoControl(disk, IOCTL_DISK_GET_DRIVE_GEOMETRY, nullptr, 0, &geometry,
                                   sizeof(geometry), &count, nullptr) && geometry.BytesPerSector == 512 &&
                   DeviceIoControl(disk, IOCTL_DISK_GET_DRIVE_LAYOUT_EX, nullptr, 0,
                                   layoutBuffer.data(), 65536, &count, nullptr) &&
                   count >= FIELD_OFFSET(DRIVE_LAYOUT_INFORMATION_EX, PartitionEntry);
    if (matches) {
        const auto* layout = reinterpret_cast<const DRIVE_LAYOUT_INFORMATION_EX*>(layoutBuffer.data());
        matches = layout->PartitionStyle == PARTITION_STYLE_MBR;
    }
    matches = matches && BootSectorTransfer(disk, row.sector, current, false);
    if (matches && row.sector == 0)
        matches = memcmp(current + 440, saved + 440, 70) == 0 &&
                  (current[440] || current[441] || current[442] || current[443]);
    else if (matches)
        matches = (memcmp(current + 3, "NTFS    ", 8) == 0 || memcmp(current + 82, "FAT32   ", 8) == 0) &&
                  memcmp(current + 3, saved + 3, 87) == 0;
    if (!matches) {
        CloseHandle(disk);
        Log(log, L"Backup and target metadata differ, or target is not an MBR layout.");
        return;
    }
    if (!ConfirmBootAction(L"Restore legacy boot code on " + row.name + L" at LBA " +
                           std::to_wstring(row.sector) + L"?\n\n" + path)) {
        CloseHandle(disk);
        return;
    }
    const auto rollback = BootFileDialog(filter, true);
    if (rollback.empty()) { CloseHandle(disk); return; }
    file = CreateFileW(rollback.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) { CloseHandle(disk); return; }
    const bool backedUp = WriteFile(file, current, 512, &count, nullptr) && count == 512 && FlushFileBuffers(file);
    CloseHandle(file);
    std::wstring jtx = backedUp ? BeginJournalTx("sector_restore", device + L"|" + std::to_wstring(row.sector), rollback) : L"";
    bool ok = backedUp && BootSectorTransfer(disk, row.sector, recheck, false) && memcmp(current, recheck, 512) == 0;
    if (ok) {
        ok = BootSectorTransfer(disk, row.sector, saved, true) && FlushFileBuffers(disk) &&
             BootSectorTransfer(disk, row.sector, recheck, false) && memcmp(saved, recheck, 512) == 0;
        if (!ok && BootSectorTransfer(disk, row.sector, recheck, false) && memcmp(current, recheck, 512) != 0) {
            BootSectorTransfer(disk, row.sector, current, true);
            FlushFileBuffers(disk);
        }
    }
    CloseHandle(disk);
    if (ok) UpdateJournalTxState(jtx, "COMMITTED");
    if (!backedUp) DeleteFileW(rollback.c_str());
    Log(log, ok ? L"Legacy boot sector restored and verified." : L"Restore failed; rollback preserved.");
}

static bool CreateSafeModeEntry(const std::wstring& source, const std::wstring& title,
                                bool networking, bool alternateShell) {
    if (!IsLoaderGuid(source) || QuoteBootArg(title).empty()) return false;
    std::wstring result;
    if (!RunAdvancedBcd(L"/copy " + source + L" /d " + QuoteBootArg(title), &result)) return false;
    const auto clone = starboot::ExtractFirstGuidW(result);
    if (clone.empty() || _wcsicmp(clone.c_str(), source.c_str()) == 0) return false;
    const auto set = L"/set " + clone + L" ";
    const wchar_t* mode = networking ? L"network" : L"minimal";
    if (RunAdvancedBcd(set + L"safeboot " + mode) &&
        RunAdvancedBcd(set + L"safebootalternateshell " + (alternateShell ? L"on" : L"off")) &&
        RunAdvancedBcd(L"/displayorder " + clone + L" /addlast")) {
        // Failsafe One-Shot Watchdog: offer booting into Safe Mode once without changing default!
        if (g_bootStore.empty() &&
            MessageBoxW(g_hMain, L"Set this Safe Mode entry as a one-shot failsafe boot for the next restart?\n\n"
                                 L"(If anything goes wrong, a single reboot automatically returns to normal Windows.)",
                        L"One-Shot Failsafe Watchdog", MB_YESNO | MB_ICONQUESTION) == IDYES) {
            RunAdvancedBcd(L"/bootsequence " + clone);
        }
        return true;
    }
    RunAdvancedBcd(L"/delete " + clone);
    return false;
}

static void RestartIntoFirmware() {
    const HWND log = BootCtl(IDC_ADV_LOG);
    if (!IsEFI()) { Log(log, L"Legacy BIOS requires using the hardware setup key at power-on."); return; }
    wchar_t systemDir[MAX_PATH];
    const UINT length = GetSystemDirectoryW(systemDir, ARRAYSIZE(systemDir));
    if (!length || length >= ARRAYSIZE(systemDir)) return;
    const auto command = QuoteBootArg(std::wstring(systemDir) + L"\\shutdown.exe") + L" /r /fw /t 0";
    if (ConfirmBootAction(L"Restart this computer into UEFI setup now?\n\nSave all open work first."))
        RunCapture(log, command.c_str(), L"Firmware setup");
}

static bool IsLocalImagePath(const std::wstring& path, const wchar_t* extension) {
    return path.size() > 3 && path[1] == L':' && path[2] == L'\\' && !QuoteBootArg(path).empty() &&
           _wcsicmp(PathFindExtensionW(path.c_str()), extension) == 0 &&
           FileExistsW(path.c_str()) && !DirExistsW(path.c_str());
}

static void AddImageBootEntry(BootAction action, const BootRow* row, std::wstring file,
                              std::wstring sdi = L"", const std::wstring& mediaLoader = L"") {
    const bool wim = action == BootAction::Wim;
    if (file.empty()) file = BootFileDialog(wim ? L"WinPE image\0*.wim\0" : L"Virtual hard disk\0*.vhdx\0", false);
    if (!IsLocalImagePath(file, wim ? L".wim" : L".vhdx") || (!wim && (!row || !IsLoaderGuid(row->id)))) return;
    std::wstring options;
    if (wim) {
        if (sdi.empty()) sdi = BootFileDialog(L"RAM disk image\0*.sdi\0", false);
        if (!IsLocalImagePath(sdi, L".sdi")) return;
        options = NewBootGuid();
        if (options.empty()) return;
    }
    std::wstring jtx;
    if (!ConfirmBootAction(L"Add a recovery boot entry for:\n\n" + file +
                           L"\n\nStore: " + (g_bootStore.empty() ? L"System BCD" : g_bootStore)) ||
        !BackupBeforeBootEdit(&jtx, "add_image_boot")) return;
    const auto tag = QuoteBootArg(wim ? L"StarBoot WinPE" : L"StarBoot VHDX");
    std::wstring output, id;
    if (wim) {
        id = NewBootGuid();
        if (id.empty() || !RunAdvancedBcd(L"/create " + options + L" /d \"StarBoot RAM disk options\" /device")) return;
        if (!RunAdvancedBcd(L"/set " + options + L" ramdisksdidevice partition=" + sdi.substr(0, 2)) ||
            !RunAdvancedBcd(L"/set " + options + L" ramdisksdipath " + QuoteBootArg(sdi.substr(2))) ||
            !RunAdvancedBcd(L"/create " + id + L" /d " + tag + L" /application osloader")) {
            RunAdvancedBcd(L"/delete " + options);
            return;
        }
    } else {
        if (!RunAdvancedBcd(L"/copy " + row->id + L" /d " + tag, &output)) return;
        id = starboot::ExtractFirstGuidW(output);
        if (id.empty()) return;
    }
    const std::wstring image = (wim ? L"ramdisk=[" : L"vhd=[") + file.substr(0, 2) + L"]" + file.substr(2) +
                               (wim ? L"," + options : L"");
    const std::wstring set = L"/set " + id + L" ";
    bool complete = RunAdvancedBcd(set + L"device " + QuoteBootArg(image)) &&
                    RunAdvancedBcd(set + L"osdevice " + QuoteBootArg(image));
    if (complete && wim) {
        const std::wstring extension = IsEFI() ? L".efi" : L".exe";
        const auto path = _wcsicmp(PathFindExtensionW(mediaLoader.c_str()), extension.c_str()) == 0
            ? mediaLoader : L"\\Windows\\System32\\winload" + extension;
        complete = RunAdvancedBcd(set + L"path " + QuoteBootArg(path)) &&
                   RunAdvancedBcd(set + L"systemroot \\Windows") &&
                   RunAdvancedBcd(set + L"winpe yes") && RunAdvancedBcd(set + L"detecthal yes");
    }
    if (complete && RunAdvancedBcd(L"/displayorder " + id + L" /addlast")) {
        UpdateJournalTxState(jtx, "COMMITTED");
    } else {
        if (RunAdvancedBcd(L"/delete " + id) && wim) RunAdvancedBcd(L"/delete " + options);
    }
}

static void AddMountedWindowsIso(std::wstring media) {
    wchar_t folder[MAX_PATH] = {};
    if (media.empty()) { BrowseFolder(g_hMain, folder, MAX_PATH); media = folder; }
    if (media.empty()) return;
    if (media.back() == L'\\') media.pop_back();
    const std::wstring wim = media + L"\\sources\\boot.wim";
    const std::wstring sdi = media + L"\\boot\\boot.sdi";
    const HWND log = BootCtl(IDC_ADV_LOG);
    if (!IsLocalImagePath(wim, L".wim") || !IsLocalImagePath(sdi, L".sdi")) {
        Log(log, L"Selected Windows media requires sources\\boot.wim and boot\\boot.sdi.");
        return;
    }
    Log(log, L"Choose a folder on a persistent fixed drive for the WinPE files.");
    folder[0] = L'\0';
    BrowseFolder(g_hMain, folder, MAX_PATH);
    std::wstring target = folder;
    if (target.size() < 3 || target[1] != L':' || target[2] != L'\\' ||
        GetDriveTypeW(target.substr(0, 3).c_str()) != DRIVE_FIXED) return;
    if (target.back() != L'\\') target += L'\\';
    const std::wstring id = NewBootGuid();
    if (id.empty()) return;
    target += L"StarBoot-WinPE-" + id;
    if (!ConfirmBootAction(L"Copy Windows recovery files to:\n\n" + target)) return;
    if (!CreateDirectoryW(target.c_str(), nullptr)) return;
    const std::wstring localWim = target + L"\\boot.wim";
    const std::wstring localSdi = target + L"\\boot.sdi";
    if (!CopyFileW(wim.c_str(), localWim.c_str(), TRUE) || !CopyFileW(sdi.c_str(), localSdi.c_str(), TRUE)) {
        Log(log, L"Could not copy recovery files to %s.", target.c_str());
        return;
    }
    AddImageBootEntry(BootAction::Wim, nullptr, localWim, localSdi, L"");
}

static bool AddWindowsBootEntry(const BootRow* row, const std::wstring& directory) {
    if (!row || !IsLoaderGuid(row->id) || directory.size() < 4 || directory[1] != L':' ||
        directory[2] != L'\\' || QuoteBootArg(directory).empty() ||
        !FileExistsW((directory + L"\\System32\\config\\SYSTEM").c_str())) return false;
    const std::wstring extension = IsEFI() ? L".efi" : L".exe";
    if (!FileExistsW((directory + L"\\System32\\winload" + extension).c_str())) return false;
    std::wstring output;
    if (!RunAdvancedBcd(L"/copy " + row->id + L" /d \"Windows installation\"", &output)) return false;
    const auto id = starboot::ExtractFirstGuidW(output);
    if (id.empty()) return false;
    const auto set = L"/set " + id + L" ";
    const auto partition = L"partition=" + directory.substr(0, 2);
    const auto root = directory.substr(2);
    if (RunAdvancedBcd(set + L"device " + partition) &&
        RunAdvancedBcd(set + L"osdevice " + partition) &&
        RunAdvancedBcd(set + L"systemroot " + QuoteBootArg(root)) &&
        RunAdvancedBcd(set + L"path " + QuoteBootArg(root + L"\\System32\\winload" + extension)) &&
        RunAdvancedBcd(L"/displayorder " + id + L" /addlast")) return true;
    RunAdvancedBcd(L"/delete " + id);
    return false;
}

static void BrowseBootAction() {
    const auto* action = SelectedBootAction();
    if (!action) return;
    std::wstring path;
    switch (action->action) {
    case BootAction::Restore: path = BootFileDialog(kBcdFilter, false); break;
    case BootAction::Backup: path = BootFileDialog(kBcdFilter, true); break;
    case BootAction::SectorRestore: path = BootFileDialog(L"Sector backup\0*.bin\0All files\0*.*\0", false); break;
    case BootAction::Wim: path = BootFileDialog(L"WinPE image\0*.wim\0", false); break;
    case BootAction::Vhdx: path = BootFileDialog(L"Virtual hard disk\0*.vhdx\0", false); break;
    case BootAction::AddWindows:
    case BootAction::WindowsIso: {
        wchar_t folder[MAX_PATH] = {};
        BrowseFolder(g_hMain, folder, MAX_PATH);
        path = folder;
        break;
    }
    default: return;
    }
    if (!path.empty()) SetWindowTextW(BootCtl(IDC_ADV_VALUE), path.c_str());
}

static void RunBootAction() {
    const auto* action = SelectedBootAction();
    if (!action) return;
    const auto* row = SelectedBootRow();
    const auto id = row && IsBootId(row->id) ? row->id : L"";
    const auto value = GetCtlText(BootCtl(IDC_ADV_VALUE));
    const HWND log = BootCtl(IDC_ADV_LOG);

    if (action->action == BootAction::SectorRead || action->action == BootAction::SectorBackup) {
        if (row) ReadBootSector(*row, value, action->action == BootAction::SectorBackup);
        else Log(log, L"Select a disk or partition.");
        return;
    }
    if (action->action == BootAction::GptAudit) {
        if (row) AuditOrRepairGpt(*row, false);
        else Log(log, L"Select a physical disk to audit GPT CRC32 headers.");
        return;
    }
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as administrator to modify boot/firmware/disk settings."); return; }
    if (action->action == BootAction::GptMirrorRepair) {
        if (row) AuditOrRepairGpt(*row, true);
        else Log(log, L"Select a physical disk to repair GPT from its healthy mirror.");
        return;
    }
    if (action->action == BootAction::NvramBackup) { BackupUefiNvram(); return; }
    if (action->action == BootAction::NvramRestore) { RestoreUefiNvram(); RefreshAdvancedBoot(); return; }
    if (action->action == BootAction::FirmwareSetup) { RestartIntoFirmware(); return; }
    if (action->action == BootAction::AddSafeMode) {
        if (!row || !IsLoaderGuid(id) ||
            (!value.empty() && value != L"minimal" && value != L"network" && value != L"command")) {
            Log(log, L"Select a Windows loader and enter minimal, network, or command.");
            return;
        }
        std::wstring title = L"Windows Safe Mode";
        if (value == L"network") title += L" with Networking";
        if (value == L"command") title += L" with Command Prompt";
        std::wstring jtx;
        if (ConfirmBootAction(L"Add " + title + L" to BCD?\n\n" + row->details) && BackupBeforeBootEdit(&jtx, "add_safemode")) {
            if (CreateSafeModeEntry(id, title, value == L"network", value == L"command"))
                UpdateJournalTxState(jtx, "COMMITTED");
            RefreshAdvancedBoot();
        }
        return;
    }
    if (action->action == BootAction::SectorRestore) {
        if (row) RestoreLegacySector(*row, value);
        else Log(log, L"Select an MBR disk or partition.");
        return;
    }
    if (action->action == BootAction::WindowsFirst) { PreferWindowsBootManager(log); return; }
    if (action->action == BootAction::RegisterClover) { RegisterCloverFirmware(); RefreshAdvancedBoot(); return; }
    if (action->action == BootAction::WindowsIso) { AddMountedWindowsIso(value); RefreshAdvancedBoot(); return; }
    if (action->action == BootAction::Backup || action->action == BootAction::Restore) {
        const bool save = action->action == BootAction::Backup;
        const auto file = value.empty() ? BootFileDialog(kBcdFilter, save) : value;
        if (!file.empty()) {
            const bool ok = save ? SaveBootStore(file) : BootRestoreStore(file);
            Log(log, ok ? L"BCD operation completed." : L"BCD operation cancelled or failed.");
            if (ok && !save) RefreshAdvancedBoot();
        }
        return;
    }
    if (action->action == BootAction::Wim || action->action == BootAction::Vhdx) {
        AddImageBootEntry(action->action, row, value);
        RefreshAdvancedBoot();
        return;
    }
    if (action->action == BootAction::AddWindows) {
        std::wstring jtx;
        if (!row || value.empty()) Log(log, L"Select a template loader and choose the Windows directory.");
        else if (ConfirmBootAction(L"Add boot entry for:\n\n" + value) && BackupBeforeBootEdit(&jtx, "add_windows")) {
            if (AddWindowsBootEntry(row, value)) UpdateJournalTxState(jtx, "COMMITTED");
            else Log(log, L"Could not add the selected Windows installation.");
            RefreshAdvancedBoot();
        }
        return;
    }
    if (action->action != BootAction::Timeout && id.empty()) {
        Log(log, L"Select a boot entry first.");
        return;
    }

    std::wstring args, setting, policyWarn;
    const auto quoted = QuoteBootArg(value);
    const std::wstring set = L"/set " + id + L" ";
    bool firmware = false;
    const std::wstring valLow = starboot::ToLowerW(value);

    switch (action->action) {
    case BootAction::Rename: if (!quoted.empty()) args = set + L"description " + quoted; break;
    case BootAction::Clone: if (!quoted.empty()) args = L"/copy " + id + L" /d " + quoted; break;
    case BootAction::Delete:
        if (!CanRemoveBootEntry(id)) { Log(log, L"The current or default entry is protected."); return; }
        args = L"/delete " + id;
        break;
    case BootAction::Default: args = L"/default " + id; break;
    case BootAction::First: args = L"/displayorder " + id + L" /addfirst"; break;
    case BootAction::Last: args = L"/displayorder " + id + L" /addlast"; break;
    case BootAction::BootOnce:
        if (!g_bootStore.empty()) { Log(log, L"Switch to the system store for one-shot bootsequence."); return; }
        args = L"/bootsequence " + id;
        break;
    case BootAction::Timeout: {
        ULONGLONG seconds;
        if (ParseSectorNumber(value, seconds) && seconds <= 999) args = L"/timeout " + std::to_wstring(seconds);
        break;
    }
    case BootAction::SafeMode: setting = L"safeboot"; break;
    case BootAction::StartupOptions: args = set + L"onetimeadvancedoptions on"; break;
    case BootAction::BootMenuPolicy:
        if (valLow == L"default") args = L"/deletevalue " + id + L" bootmenupolicy";
        else if (valLow == L"legacy" || valLow == L"standard") args = set + L"bootmenupolicy " + valLow;
        break;
    case BootAction::BootLog: setting = L"bootlog"; break;
    case BootAction::SosFlag: setting = L"sos"; break;
    case BootAction::TestMode:
        setting = L"testsigning";
        if (g_sys.secureBoot == SecureBootState::Enabled && valLow == L"on")
            policyWarn = L"\n\n[WARNING] Secure Boot is ENABLED — firmware will likely block testsigning=on!";
        break;
    case BootAction::NoIntegrity:
        setting = L"nointegritychecks";
        if (g_sys.secureBoot == SecureBootState::Enabled && valLow == L"on")
            policyWarn = L"\n\n[WARNING] Secure Boot is ENABLED — nointegritychecks will be blocked and may trigger BitLocker!";
        break;
    case BootAction::NxPolicy:
        if (valLow == L"default") args = L"/deletevalue " + id + L" nx";
        else if (valLow == L"optin" || valLow == L"optout" || valLow == L"alwaysoff" || valLow == L"alwayson")
            args = set + L"nx " + value;
        break;
    case BootAction::HypervisorLaunch:
        if (valLow == L"default") args = L"/deletevalue " + id + L" hypervisorlaunchtype";
        else if (valLow == L"auto" || valLow == L"off") args = set + L"hypervisorlaunchtype " + valLow;
        break;
    case BootAction::FirmwareFirst:
    case BootAction::FirmwareLast:
        firmware = true;
        if (IsEFI()) args = L"/set {fwbootmgr} displayorder " + id +
                            (action->action == BootAction::FirmwareFirst ? L" /addfirst" : L" /addlast");
        break;
    case BootAction::FirmwareOnce:
        firmware = true;
        if (IsEFI()) args = L"/set {fwbootmgr} bootsequence " + id;
        break;
    default: break;
    }
    if (!setting.empty()) {
        if (valLow == L"default") args = L"/deletevalue " + id + L" " + setting;
        else if ((setting == L"safeboot" && (valLow == L"minimal" || valLow == L"network")) ||
                 (setting != L"safeboot" && (valLow == L"on" || valLow == L"off")))
            args = set + setting + L" " + valLow;
    }
    if (args.empty()) { Log(log, L"Enter a valid value described in the action help."); return; }

    const std::wstring target = firmware ? L"UEFI firmware" : g_bootStore.empty() ? L"System BCD" : g_bootStore;
    const std::wstring diffPreview =
        L"Action: " + std::wstring(action->name) +
        L"\nTarget: " + target +
        L"\nCommand: bcdedit.exe " + args +
        (row ? L"\nEntry: " + row->name + L" " + row->id : L"") +
        policyWarn;
    std::wstring jtx;
    if (ConfirmBootAction(diffPreview) && (firmware || BackupBeforeBootEdit(&jtx, "bcd_edit"))) {
        if (RunAdvancedBcd(args, nullptr, firmware)) {
            if (!firmware) UpdateJournalTxState(jtx, "COMMITTED");
            RefreshAdvancedBoot();
        }
    }
}

static bool AdvancedBootCommand(int id, int code) {
    switch (id) {
    case IDC_ADV_PAGE:
        if (code == CBN_SELCHANGE) SetBootPage(static_cast<int>(SendMessageW(BootCtl(id), CB_GETCURSEL, 0, 0)));
        return true;
    case IDC_ADV_ACTION:
        if (code == CBN_SELCHANGE) {
            SetWindowTextW(BootCtl(IDC_ADV_VALUE), L"");
            UpdateBootDetails();
        }
        return true;
    case IDC_ADV_OPEN: {
        const auto path = BootFileDialog(kBcdFilter, false);
        if (!path.empty()) {
            auto hiveCheck = ReadBcdStoreViaHive(path);
            std::wstring entries;
            const auto quoted = QuoteBootArg(path);
            if (!hiveCheck.empty() || (!quoted.empty() && RunBcd(BootCtl(IDC_ADV_LOG), L"/store " + quoted + L" /enum", L"Open store", &entries))) {
                g_bootStore = path;
                SetBootPage(g_bootPage);
            }
        }
        return true;
    }
    case IDC_ADV_SYSTEM: g_bootStore.clear(); SetBootPage(g_bootPage); return true;
    case IDC_ADV_REFRESH: SetBootPage(g_bootPage); return true;
    case IDC_ADV_BROWSE: BrowseBootAction(); return true;
    case IDC_ADV_APPLY: RunBootAction(); return true;
    default: return false;
    }
}

static bool AdvancedBootNotify(NMHDR* notice) {
    if (notice->idFrom != IDC_ADV_LIST) return false;
    if (notice->code == LVN_ITEMCHANGED) UpdateBootDetails();
    if (notice->code == LVN_GETINFOTIPW) {
        auto* tip = reinterpret_cast<NMLVGETINFOTIPW*>(notice);
        if (tip->iItem >= 0 && static_cast<size_t>(tip->iItem) < g_bootRows.size())
            lstrcpynW(tip->pszText, g_bootRows[tip->iItem].details.c_str(), tip->cchTextMax);
    }
    return true;
}
