// Advanced Boot is included after the common Win32 and boot helpers.
enum {
    IDC_ADV_PAGE = 2500, IDC_ADV_OPEN, IDC_ADV_SYSTEM, IDC_ADV_REFRESH, IDC_ADV_LIST,
    IDC_ADV_DETAILS, IDC_ADV_ACTION, IDC_ADV_VALUE, IDC_ADV_BROWSE, IDC_ADV_APPLY, IDC_ADV_LOG
};

enum class BootAction {
    Rename, Clone, AddWindows, Delete, Default, First, Last, Timeout, SafeMode,
    BootLog, TestMode, Backup, Restore, BootOnce, AddSafeMode, StartupOptions, BootMenuPolicy,
    FirmwareFirst, FirmwareLast, FirmwareOnce, FirmwareSetup, RegisterClover, WindowsFirst,
    SectorRead, SectorBackup, SectorRestore,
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
    {BootAction::AddWindows, L"Add Windows installation", L"Select a template loader and choose the Windows directory on the installation to add."},
    {BootAction::Delete, L"Remove entry", L"Remove the selected loader. The default and current entries are protected."},
    {BootAction::Default, L"Set as default", L"Use the selected Windows loader when the boot menu times out."},
    {BootAction::First, L"Move to top", L"Place the selected entry first in the Windows boot menu."},
    {BootAction::Last, L"Move to bottom", L"Place the selected entry last in the Windows boot menu."},
    {BootAction::BootOnce, L"Boot once", L"Use the selected Windows loader for the next boot only. Available for the system store."},
    {BootAction::Timeout, L"Set menu timeout", L"Enter the number of seconds to display the Windows boot menu."},
    {BootAction::SafeMode, L"Set Safe Mode", L"Enter minimal, network, or default to clear the override."},
    {BootAction::AddSafeMode, L"Add separate Safe Mode entry", L"Select a Windows loader. Enter minimal, network, or command. Leave blank for minimal."},
    {BootAction::StartupOptions, L"Show F8 options on next boot", L"Enable Windows Advanced Boot Options once for the selected loader."},
    {BootAction::BootMenuPolicy, L"Set Windows boot menu policy", L"Enter legacy for the Windows F8 menu, standard for the modern menu, or default to clear the override."},
    {BootAction::BootLog, L"Set boot logging", L"Enter on, off, or default. Windows writes its boot log to Ntbtlog.txt."},
    {BootAction::TestMode, L"Set Test Mode", L"Enter on, off, or default. Test Mode allows test-signed drivers."},
    {BootAction::Backup, L"Back up BCD", L"Save the selected store to a new file. Open it later to preview its entries."},
    {BootAction::Restore, L"Restore BCD", L"Choose a backup, review its loaders in the log, and confirm restoration."}
};
static const BootActionInfo kFirmwareActions[] = {
    {BootAction::FirmwareFirst, L"Move entry to top", L"Prioritize the selected firmware entry in UEFI boot order."},
    {BootAction::FirmwareLast, L"Move entry to bottom", L"Move the selected firmware entry to the end of UEFI boot order."},
    {BootAction::FirmwareOnce, L"Boot firmware entry once", L"Ask supported UEFI firmware to boot this entry once."},
    {BootAction::RegisterClover, L"Register installed Clover", L"Select the mounted EFI partition with EFI\\CLOVER\\CLOVERX64.efi."},
    {BootAction::WindowsFirst, L"Use Windows Boot Manager", L"Prioritize the verified Windows bootmgfw.efi firmware entry."},
    {BootAction::FirmwareSetup, L"Restart into UEFI setup", L"Immediately restart this computer into firmware setup after confirmation. Save your work first."}
};
static const BootActionInfo kDiskActions[] = {
    {BootAction::SectorRead, L"Inspect sector", L"Enter a logical sector number. Read the selected disk and show the bytes in the log."},
    {BootAction::SectorBackup, L"Back up sector", L"Enter a logical sector number or select a partition to save its first sector."},
    {BootAction::SectorRestore, L"Restore legacy boot sector", L"In WinRE, select an MBR disk or partition and open its matching 512-byte sector backup."}
};
static const BootActionInfo kImageActions[] = {
    {BootAction::Vhdx, L"Add native-boot VHDX", L"Select a Windows loader to use as a template, then browse to a Windows VHDX."},
    {BootAction::Wim, L"Add WinPE WIM", L"Browse to a bootable WIM on a persistent volume. You'll also select boot.sdi."},
    {BootAction::WindowsIso, L"Add from mounted Windows ISO", L"Choose the mounted Windows ISO root. Save its boot.wim and boot.sdi to a persistent local drive."}
};

struct BootRow {
    std::wstring name, target, id, details;
    DWORD disk = 0;
    ULONGLONG sector = 0;
};

static int g_bootPage = 0;
static std::wstring g_bootStore;
static std::vector<BootRow> g_bootRows;
static HWND g_bootTips = nullptr;

static HWND BootCtl(int id) { return GetDlgItem(g_hMain, id); }

static void BootTip(HWND control, const wchar_t* help) {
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
    HWND page = control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 24, 110,
                        215, 200, IDC_ADV_PAGE, L"Choose BCD, firmware, disk, or recovery-image tools.");
    for (const wchar_t* name : {L"Windows boot menu", L"UEFI firmware", L"Disks and partitions", L"Recovery images"})
        SendMessageW(page, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
    SendMessageW(page, CB_SETCURSEL, 0, 0);
    control(L"BUTTON", L"Open BCD Store", WS_TABSTOP, 248, 106, 139, 36, IDC_ADV_OPEN,
            L"Open an offline BCD file or a backup file for inspection.");
    control(L"BUTTON", L"Use System Store", WS_TABSTOP, 394, 106, 145, 36, IDC_ADV_SYSTEM,
            L"Switch to the current environment's system BCD store.");
    control(L"BUTTON", L"Refresh", WS_TABSTOP, 546, 106, 100, 36, IDC_ADV_REFRESH,
            L"Read the list again without changing boot settings.");
    MkList(tab, IDC_ADV_LIST, 24, 153, 1120, 248);
    HWND list = BootCtl(IDC_ADV_LIST);
    SetWindowLongPtrW(list, GWL_STYLE, GetWindowLongPtrW(list, GWL_STYLE) | WS_TABSTOP | LVS_SINGLESEL);
    ListView_SetExtendedListViewStyleEx(list, LVS_EX_INFOTIP, LVS_EX_INFOTIP);
    AddCol(list, L"Name", 330, 0);
    AddCol(list, L"Target", 335, 1);
    AddCol(list, L"Identifier", 325, 2);
    control(L"EDIT", L"", ES_MULTILINE | ES_READONLY | WS_VSCROLL | WS_TABSTOP,
            24, 411, 1120, 98, IDC_ADV_DETAILS, L"Details for the selected entry and guidance for the selected action.");
    control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 24, 524, 260, 300,
            IDC_ADV_ACTION, L"Choose an action for the selected boot entry or disk.");
    control(L"EDIT", L"", ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 294, 524, 418, 29,
            IDC_ADV_VALUE, L"Enter the name, value, path, or sector described in the details pane.");
    control(L"BUTTON", L"Browse", WS_TABSTOP, 722, 520, 88, 37, IDC_ADV_BROWSE,
            L"Choose a file or folder for the selected action.");
    control(L"BUTTON", L"Run Action", WS_TABSTOP, 818, 520, 120, 37, IDC_ADV_APPLY,
            L"Review and run the selected operation.");
    control(L"EDIT", L"", ES_MULTILINE | ES_READONLY | WS_VSCROLL | WS_TABSTOP,
            24, 568, 1120, 149, IDC_ADV_LOG, L"Command output and verification results.");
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
        details = L"Store   " + (g_bootStore.empty() ? std::wstring(L"System BCD") : g_bootStore) + L"\r\n";
    if (action) details += std::wstring(action->help) + L"\r\n";
    if (row) details += row->details;
    SetWindowTextW(BootCtl(IDC_ADV_DETAILS), details.c_str());
}

static std::wstring QuoteBootArg(const std::wstring& value) {
    if (value.empty() || value.find_first_of(L"\"\r\n") != std::wstring::npos) return L"";
    const size_t last = value.find_last_not_of(L'\\');
    const size_t trailing = last == std::wstring::npos ? value.size() : value.size() - last - 1;
    return L"\"" + value + std::wstring(trailing, L'\\') + L"\"";
}

static bool RunAdvancedBcd(const std::wstring& args, std::wstring* output = nullptr,
                           bool firmware = false) {
    const std::wstring prefix = (firmware || g_bootStore.empty()) ? L"" : L"/store " + QuoteBootArg(g_bootStore) + L" ";
    return RunBcd(BootCtl(IDC_ADV_LOG), prefix + args, L"Boot tools", output);
}

static bool IsBootId(const std::wstring& id) {
    return IsLoaderGuid(id) || id == L"{bootmgr}" || id == L"{current}" || id == L"{default}";
}

static std::vector<BootRow> ParseBootRows(const std::wstring& text) {
    std::vector<BootRow> rows;
    size_t start = 0;
    while ((start = text.find(L"identifier", start)) != std::wstring::npos) {
        if (start && text[start - 1] != L'\n' && text[start - 1] != L'\r') { ++start; continue; }
        const size_t next = text.find(L"\nidentifier", start + 10);
        const std::wstring section = text.substr(start, next == std::wstring::npos ? next : next - start);
        BootRow row;
        row.id = BcdField(section, L"identifier");
        row.name = BcdField(section, L"description");
        row.target = BcdField(section, L"osdevice");
        if (row.target.empty()) row.target = BcdField(section, L"device");
        const std::wstring path = BcdField(section, L"path");
        row.details = row.name + L"   " + row.id + L"\r\n" + row.target + L"   " + path;
        for (const wchar_t* flag : {L"safeboot", L"safebootalternateshell", L"bootmenupolicy",
                                   L"onetimeadvancedoptions", L"bootlog", L"testsigning"}) {
            const auto value = BcdField(section, flag);
            if (!value.empty()) row.details += L"\r\n" + std::wstring(flag) + L"   " + value;
        }
        if (IsBootId(row.id)) rows.push_back(row);
        if (next == std::wstring::npos) break;
        start = next + 1;
    }
    return rows;
}

static std::wstring PhysicalDisk(DWORD number) { return L"\\\\.\\PhysicalDrive" + std::to_wstring(number); }

static void ScanBootDisks() {
    for (DWORD disk = 0; disk < 256; ++disk) {
        const auto device = PhysicalDisk(disk);
        HANDLE handle = CreateFileW(device.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                    nullptr, OPEN_EXISTING, 0, nullptr);
        if (handle == INVALID_HANDLE_VALUE) continue;
        DISK_GEOMETRY geometry = {};
        DWORD returned;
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
        std::wstring name = L"Disk " + std::to_wstring(disk);
        g_bootRows.push_back({name, style, device, name + L"   " + style, disk, 0});
        const size_t capacity = (returned - FIELD_OFFSET(DRIVE_LAYOUT_INFORMATION_EX, PartitionEntry)) /
                                sizeof(PARTITION_INFORMATION_EX);
        for (size_t index = 0; index < layout->PartitionCount && index < capacity; ++index) {
            const auto& part = layout->PartitionEntry[index];
            if (!part.PartitionNumber || !geometry.BytesPerSector || part.StartingOffset.QuadPart < 0) continue;
            const ULONGLONG sector = part.StartingOffset.QuadPart / geometry.BytesPerSector;
            const bool efi = part.PartitionStyle == PARTITION_STYLE_GPT &&
                             part.Gpt.PartitionType.Data1 == 0xc12a7328;
            const auto partition = name + L" • Partition " + std::to_wstring(part.PartitionNumber);
            const auto size = HumanSize(part.PartitionLength.QuadPart);
            const auto target = efi ? L"EFI System Partition   " + size : size;
            g_bootRows.push_back({partition, target, L"LBA " + std::to_wstring(sector),
                                  partition + L" starts at sector " + std::to_wstring(sector), disk, sector});
        }
    }
}

static void RefreshAdvancedBoot() {
    HWND list = BootCtl(IDC_ADV_LIST);
    ListView_DeleteAllItems(list);
    g_bootRows.clear();
    std::wstring output;
    if (g_bootPage == 2) ScanBootDisks();
    else if (RunAdvancedBcd(g_bootPage == 1 ? L"/enum firmware" : L"/enum OSLOADER /v",
                            &output, g_bootPage == 1))
        g_bootRows = ParseBootRows(output);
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
    if (g_bootRows.empty()) Log(BootCtl(IDC_ADV_LOG), L"No entries found. Check elevation, the selected store, and command output.");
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
    return MessageBoxW(g_hMain, text.c_str(), L"Advanced Boot", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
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
    return g_bootStore.empty() ? RunAdvancedBcd(L"/export " + quoted)
                               : CopyFileW(g_bootStore.c_str(), path.c_str(), TRUE) != FALSE;
}

static bool BackupBeforeBootEdit() {
    const auto id = NewBootGuid();
    if (id.empty()) return false;
    std::wstring path;
    if (!g_bootStore.empty()) {
        path = g_bootStore + L".starboot-" + id + L".bcd";
    } else {
        HKEY recovery;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\MiniNT",
                          0, KEY_QUERY_VALUE, &recovery) == ERROR_SUCCESS) {
            RegCloseKey(recovery);
            Log(BootCtl(IDC_ADV_LOG), L"Choose a new backup file on a persistent volume before editing the system store.");
            path = BootFileDialog(kBcdFilter, true);
        } else {
            wchar_t local[MAX_PATH];
            if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, local))) {
                const std::wstring folder = std::wstring(local) + L"\\StarBoot";
                if (CreateDirectoryW(folder.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS)
                    path = folder + L"\\BCD-" + id + L".bcd";
            }
        }
    }
    const bool saved = !path.empty() && SaveBootStore(path);
    if (saved) Log(BootCtl(IDC_ADV_LOG), L"Saved rollback BCD to %s.", path.c_str());
    else Log(BootCtl(IDC_ADV_LOG), L"BCD backup failed or was cancelled. The edit was cancelled.");
    return saved;
}

static bool BootRestoreStore(const std::wstring& path) {
    if (QuoteBootArg(path).empty()) return false;
    std::wstring preview;
    const HWND log = BootCtl(IDC_ADV_LOG);
    if (!RunBcd(log, L"/store " + QuoteBootArg(path) + L" /enum OSLOADER /v", L"Backup preview", &preview) ||
        ParseBootRows(preview).empty()) return false;
    if (!ConfirmBootAction(L"Restore the reviewed backup?\n\n" + path + L"\n\nTarget   " +
                           (g_bootStore.empty() ? L"System BCD" : g_bootStore))) return false;
    const std::wstring old = BootFileDialog(kBcdFilter, true);
    if (old.empty() || !SaveBootStore(old)) {
        Log(log, L"Choose a new file for the current store backup before restoring.");
        return false;
    }
    if (g_bootStore.empty()) return RunAdvancedBcd(L"/import " + QuoteBootArg(path));
    const std::wstring id = NewBootGuid();
    if (id.empty()) return false;
    const std::wstring stage = g_bootStore + L"." + id + L".tmp";
    if (!CopyFileW(path.c_str(), stage.c_str(), TRUE)) return false;
    if (MoveFileExW(stage.c_str(), g_bootStore.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    const DWORD error = GetLastError();
    DeleteFileW(stage.c_str());
    Log(log, L"Offline store restore failed (error %lu). The previous store backup is %s.", error, old.c_str());
    return false;
}

static bool CanRemoveBootEntry(const std::wstring& id) {
    std::wstring output;
    if (!RunAdvancedBcd(L"/enum {bootmgr} /v", &output)) return false;
    if (_wcsicmp(BcdField(output, L"default").c_str(), id.c_str()) == 0 ||
        BcdField(output, L"default").empty()) return false;
    if (!g_bootStore.empty()) return true;
    if (!RunAdvancedBcd(L"/enum {current} /v", &output)) return false;
    const auto current = BcdField(output, L"identifier");
    return IsLoaderGuid(current) && _wcsicmp(current.c_str(), id.c_str()) != 0;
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
    const size_t brace = output.find(L'{');
    const auto id = brace == std::wstring::npos ? L"" : output.substr(brace, 38);
    if (!IsLoaderGuid(id)) {
        Log(log, L"Could not identify the copied entry. Review the firmware list.");
        return;
    }
    const std::wstring set = L"/set " + id + L" ";
    if (RunAdvancedBcd(set + L"device partition=" + root.substr(0, 2), nullptr, true) &&
        RunAdvancedBcd(set + L"path " + efiPath, nullptr, true) &&
        RunAdvancedBcd(L"/set {fwbootmgr} displayorder " + id + L" /addlast", nullptr, true) &&
        RunAdvancedBcd(L"/enum firmware", &firmware, true) &&
        firmware.find(id) != std::wstring::npos) {
        Log(log, L"Clover registered. Verify it in the firmware boot menu after restart.");
    } else {
        RunAdvancedBcd(L"/delete " + id, nullptr, true);
        Log(log, L"Firmware registration failed. Check the log for cleanup results.");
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
    DWORD bytes;
    bool ok = DeviceIoControl(handle, IOCTL_DISK_GET_DRIVE_GEOMETRY, nullptr, 0, &geometry, sizeof(geometry), &bytes, nullptr) &&
              DeviceIoControl(handle, IOCTL_DISK_GET_LENGTH_INFO, nullptr, 0, &length, sizeof(length), &bytes, nullptr);
    const DWORD size = geometry.BytesPerSector;
    ok = ok && size >= 512 && size <= 65536 && length.Length.QuadPart > 0 &&
         sector < static_cast<ULONGLONG>(length.Length.QuadPart) / size;
    std::vector<BYTE> data(ok ? size : 0);
    if (ok) {
        LARGE_INTEGER offset;
        offset.QuadPart = sector * size;
        ok = SetFilePointerEx(handle, offset, nullptr, FILE_BEGIN) &&
             ReadFile(handle, data.data(), size, &bytes, nullptr) && bytes == size;
    }
    CloseHandle(handle);
    if (!ok) {
        Log(log, L"Could not read sector %llu on disk %lu.", sector, row.disk);
        return;
    }
    if (save) {
        const auto path = BootFileDialog(L"Sector backup\0*.bin\0All files\0*.*\0", true);
        if (path.empty()) return;
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            Log(log, L"Choose a new writable backup file.");
            return;
        }
        ok = WriteFile(file, data.data(), size, &bytes, nullptr) && bytes == size && FlushFileBuffers(file);
        CloseHandle(file);
        if (ok) Log(log, L"Saved disk %lu, sector %llu to %s.", row.disk, sector, path.c_str());
        else { DeleteFileW(path.c_str()); Log(log, L"Sector backup failed."); }
        return;
    }
    Log(log, L"Disk %lu, sector %llu (%lu bytes)", row.disk, sector, size);
    for (DWORD offset = 0; offset < size; offset += 16) {
        wchar_t line[80];
        int used = swprintf(line, ARRAYSIZE(line), L"%04lX   ", offset);
        for (DWORD i = offset; i < offset + 16 && i < size; ++i)
            used += swprintf(line + used, ARRAYSIZE(line) - used, L"%02X ", static_cast<unsigned>(data[i]));
        Log(log, L"%s", line);
    }
}

static bool BootSectorTransfer(HANDLE disk, ULONGLONG sector, BYTE* bytes, bool write) {
    LARGE_INTEGER offset;
    offset.QuadPart = sector * 512;
    DWORD count = 0;
    if (!SetFilePointerEx(disk, offset, nullptr, FILE_BEGIN)) return false;
    const BOOL ok = write ? WriteFile(disk, bytes, 512, &count, nullptr)
                          : ReadFile(disk, bytes, 512, &count, nullptr);
    return ok && count == 512;
}

static void RestoreLegacySector(const BootRow& row, const std::wstring& value) {
    const HWND log = BootCtl(IDC_ADV_LOG);
    HKEY recovery;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\MiniNT",
                      0, KEY_QUERY_VALUE, &recovery) != ERROR_SUCCESS) {
        Log(log, L"Run this action from WinRE or WinPE.");
        return;
    }
    RegCloseKey(recovery);
    const wchar_t* filter = L"Sector backup\0*.bin\0All files\0*.*\0";
    const auto path = value.empty() ? BootFileDialog(filter, false) : value;
    if (path.empty()) return;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    BYTE saved[512], current[512], recheck[512];
    LARGE_INTEGER fileSize;
    DWORD count;
    const bool valid = GetFileSizeEx(file, &fileSize) && fileSize.QuadPart == 512 &&
                       ReadFile(file, saved, 512, &count, nullptr) && count == 512;
    CloseHandle(file);
    if (!valid || saved[510] != 0x55 || saved[511] != 0xaa) {
        Log(log, L"Select a 512-byte backup with a valid boot-sector signature.");
        return;
    }
    const auto device = PhysicalDisk(row.disk);
    HANDLE disk = CreateFileW(device.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_FLAG_WRITE_THROUGH, nullptr);
    if (disk == INVALID_HANDLE_VALUE) {
        Log(log, L"Could not open the selected disk for restoration (error %lu).", GetLastError());
        return;
    }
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
        if (matches && row.sector != 0) {
            const size_t slots = (count - FIELD_OFFSET(DRIVE_LAYOUT_INFORMATION_EX, PartitionEntry)) /
                                 sizeof(PARTITION_INFORMATION_EX);
            matches = false;
            for (size_t i = 0; i < layout->PartitionCount && i < slots; ++i) {
                const auto& part = layout->PartitionEntry[i];
                if (part.PartitionNumber && part.StartingOffset.QuadPart > 0 &&
                    static_cast<ULONGLONG>(part.StartingOffset.QuadPart) / 512 == row.sector) {
                    matches = true;
                    break;
                }
            }
        }
    }
    matches = matches && BootSectorTransfer(disk, row.sector, current, false);
    if (matches && row.sector == 0)
        matches = memcmp(current + 440, saved + 440, 70) == 0 &&
                  (current[440] || current[441] || current[442] || current[443]);
    else if (matches)
        matches = (memcmp(current + 3, "NTFS    ", 8) == 0 ||
                   memcmp(current + 82, "FAT32   ", 8) == 0) &&
                  memcmp(current + 3, saved + 3, 87) == 0;
    if (!matches) {
        CloseHandle(disk);
        Log(log, L"Backup and target metadata differ, or the target is outside the supported MBR layouts.");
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
    if (file == INVALID_HANDLE_VALUE) {
        CloseHandle(disk);
        Log(log, L"Choose a new file for the current sector before restoring.");
        return;
    }
    const bool backedUp = WriteFile(file, current, 512, &count, nullptr) &&
                          count == 512 && FlushFileBuffers(file);
    CloseHandle(file);
    bool ok = backedUp && BootSectorTransfer(disk, row.sector, recheck, false) &&
              memcmp(current, recheck, 512) == 0;
    if (ok) {
        ok = BootSectorTransfer(disk, row.sector, saved, true) && FlushFileBuffers(disk) &&
             BootSectorTransfer(disk, row.sector, recheck, false) && memcmp(saved, recheck, 512) == 0;
        if (!ok && BootSectorTransfer(disk, row.sector, recheck, false) && memcmp(current, recheck, 512) != 0) {
            if (!BootSectorTransfer(disk, row.sector, current, true) || !FlushFileBuffers(disk))
                Log(log, L"Automatic rollback failed. The previous sector is saved at %s.", rollback.c_str());
        }
    }
    CloseHandle(disk);
    if (!backedUp) DeleteFileW(rollback.c_str());
    Log(log, ok ? L"Legacy boot sector restored and verified."
                : L"Restore failed. Check the current sector and saved backup before retrying.");
}

static std::wstring BootGuidFromOutput(const std::wstring& text) {
    const size_t begin = text.find(L'{');
    if (begin == std::wstring::npos) return L"";
    const auto id = text.substr(begin, 38);
    return IsLoaderGuid(id) ? id : L"";
}

static bool CreateSafeModeEntry(const std::wstring& source, const std::wstring& title,
                                bool networking, bool alternateShell) {
    if (!IsLoaderGuid(source) || QuoteBootArg(title).empty()) return false;
    std::wstring result;
    if (!RunAdvancedBcd(L"/copy " + source + L" /d " + QuoteBootArg(title), &result)) return false;
    const auto clone = BootGuidFromOutput(result);
    if (clone.empty() || _wcsicmp(clone.c_str(), source.c_str()) == 0) return false;
    const auto set = L"/set " + clone + L" ";
    const wchar_t* mode = networking ? L"network" : L"minimal";
    if (RunAdvancedBcd(set + L"safeboot " + mode) &&
        RunAdvancedBcd(set + L"safebootalternateshell " + (alternateShell ? L"on" : L"off")) &&
        RunAdvancedBcd(L"/enum " + clone + L" /v", &result) &&
        _wcsicmp(BcdField(result, L"safeboot").c_str(), mode) == 0 &&
        RunAdvancedBcd(L"/displayorder " + clone + L" /addlast")) return true;
    if (!RunAdvancedBcd(L"/delete " + clone))
        Log(BootCtl(IDC_ADV_LOG), L"Could not remove the incomplete Safe Mode entry %s.", clone.c_str());
    return false;
}

static void RestartIntoFirmware() {
    const HWND log = BootCtl(IDC_ADV_LOG);
    if (!IsEFI()) {
        Log(log, L"Use the manufacturer's setup key during startup on a legacy BIOS system.");
        return;
    }
    wchar_t systemDir[MAX_PATH];
    const UINT length = GetSystemDirectoryW(systemDir, ARRAYSIZE(systemDir));
    if (!length || length >= ARRAYSIZE(systemDir)) return;
    const auto command = QuoteBootArg(std::wstring(systemDir) + L"\\shutdown.exe") + L" /r /fw /t 0";
    if (ConfirmBootAction(L"Restart this computer into UEFI setup now?\n\nSave all open work before continuing."))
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
    if (!ConfirmBootAction(L"Add a recovery boot entry for this image?\n\n" + file +
                           L"\n\nStore   " + (g_bootStore.empty() ? L"System BCD" : g_bootStore)) ||
        !BackupBeforeBootEdit()) return;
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
        id = BootGuidFromOutput(output);
        if (id.empty()) return;
    }
    const std::wstring image = (wim ? L"ramdisk=[" : L"vhd=[") + file.substr(0, 2) + L"]" + file.substr(2) +
                               (wim ? L"," + options : L"");
    const std::wstring set = L"/set " + id + L" ";
    bool complete = RunAdvancedBcd(set + L"device " + QuoteBootArg(image)) &&
                    RunAdvancedBcd(set + L"osdevice " + QuoteBootArg(image));
    if (complete && wim) {
        std::wstring manager;
        complete = RunAdvancedBcd(L"/enum {bootmgr}", &manager);
        const auto managerPath = BcdField(manager, L"path");
        const bool uefi = _wcsicmp(PathFindExtensionW(managerPath.c_str()), L".efi") == 0;
        const std::wstring extension = uefi ? L".efi" : L".exe";
        const auto path = _wcsicmp(PathFindExtensionW(mediaLoader.c_str()), extension.c_str()) == 0
            ? mediaLoader : L"\\Windows\\System32\\winload" + extension;
        complete = complete && RunAdvancedBcd(set + L"path " + QuoteBootArg(path)) &&
                   RunAdvancedBcd(set + L"systemroot \\Windows") &&
                   RunAdvancedBcd(set + L"winpe yes") && RunAdvancedBcd(set + L"detecthal yes");
    }
    if (!complete || !RunAdvancedBcd(L"/displayorder " + id + L" /addlast")) {
        if (RunAdvancedBcd(L"/delete " + id) && wim) RunAdvancedBcd(L"/delete " + options);
    }
}

static void AddMountedWindowsIso(std::wstring media) {
    wchar_t folder[MAX_PATH] = {};
    if (media.empty()) {
        BrowseFolder(g_hMain, folder, MAX_PATH);
        media = folder;
    }
    if (media.empty()) return;
    if (media.back() == L'\\') media.pop_back();
    const std::wstring wim = media + L"\\sources\\boot.wim";
    const std::wstring sdi = media + L"\\boot\\boot.sdi";
    const HWND log = BootCtl(IDC_ADV_LOG);
    if (!IsLocalImagePath(wim, L".wim") || !IsLocalImagePath(sdi, L".sdi")) {
        Log(log, L"The selected Windows media needs sources\\boot.wim and boot\\boot.sdi.");
        return;
    }
    Log(log, L"Choose a folder on a persistent local drive for the WinPE boot files.");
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
    std::wstring manager;
    if (!RunAdvancedBcd(L"/enum {bootmgr}", &manager)) return;
    const auto managerPath = BcdField(manager, L"path");
    const bool uefi = _wcsicmp(PathFindExtensionW(managerPath.c_str()), L".efi") == 0;
    const auto mediaStore = media + (uefi ? L"\\EFI\\Microsoft\\Boot\\BCD" : L"\\Boot\\BCD");
    std::wstring loader;
    if (FileExistsW(mediaStore.c_str()) &&
        RunBcd(log, L"/store " + QuoteBootArg(mediaStore) + L" /enum {default}", L"Windows media", &loader))
        loader = BcdField(loader, L"path");
    else loader.clear();
    AddImageBootEntry(BootAction::Wim, nullptr, localWim, localSdi, loader);
}

static bool AddWindowsBootEntry(const BootRow* row, const std::wstring& directory) {
    if (!row || !IsLoaderGuid(row->id) || directory.size() < 4 || directory[1] != L':' ||
        directory[2] != L'\\' || QuoteBootArg(directory).empty() ||
        !FileExistsW((directory + L"\\System32\\config\\SYSTEM").c_str())) return false;
    std::wstring detail, output;
    if (!RunAdvancedBcd(L"/enum " + row->id + L" /v", &detail)) return false;
    const auto loaderPath = BcdField(detail, L"path");
    const auto extension = std::wstring(PathFindExtensionW(loaderPath.c_str()));
    if (_wcsicmp(extension.c_str(), L".efi") && _wcsicmp(extension.c_str(), L".exe")) return false;
    if (!FileExistsW((directory + L"\\System32\\winload" + extension).c_str())) return false;
    if (!RunAdvancedBcd(L"/copy " + row->id + L" /d \"Windows installation\"", &output)) return false;
    const auto id = BootGuidFromOutput(output);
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
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as administrator to change boot settings."); return; }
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
        const auto target = g_bootStore.empty() ? L"System BCD" : g_bootStore;
        if (ConfirmBootAction(L"Add " + title + L" to the Windows boot menu?\n\n" +
                              target + L"\n" + row->details) && BackupBeforeBootEdit()) {
            if (!CreateSafeModeEntry(id, title, value == L"network", value == L"command"))
                Log(log, L"Could not create the Safe Mode entry. Review the command output.");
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
        if (!row || value.empty()) Log(log, L"Select a template loader and choose the Windows directory to add.");
        else if (ConfirmBootAction(L"Add a boot entry for:\n\n" + value + L"\n\nStore   " +
                                  (g_bootStore.empty() ? L"System BCD" : g_bootStore)) &&
                 BackupBeforeBootEdit()) {
            if (!AddWindowsBootEntry(row, value)) Log(log, L"Could not add the selected Windows installation.");
            RefreshAdvancedBoot();
        }
        return;
    }
    if (action->action != BootAction::Timeout && id.empty()) {
        Log(log, L"Select a boot entry.");
        return;
    }
    std::wstring args, setting;
    const auto quoted = QuoteBootArg(value);
    const std::wstring set = L"/set " + id + L" ";
    bool firmware = false;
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
        if (!g_bootStore.empty()) { Log(log, L"Switch to the system store for a one-time Windows boot."); return; }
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
        if (value == L"default") args = L"/deletevalue " + id + L" bootmenupolicy";
        else if (value == L"legacy" || value == L"standard") args = set + L"bootmenupolicy " + value;
        break;
    case BootAction::BootLog: setting = L"bootlog"; break;
    case BootAction::TestMode: setting = L"testsigning"; break;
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
        if (value == L"default") args = L"/deletevalue " + id + L" " + setting;
        else if ((setting == L"safeboot" && (value == L"minimal" || value == L"network")) ||
                 (setting != L"safeboot" && (value == L"on" || value == L"off")))
            args = set + setting + L" " + value;
    }
    if (args.empty()) { Log(log, L"Enter a value described in the action details."); return; }
    const std::wstring target = firmware ? L"UEFI firmware" : g_bootStore.empty() ? L"System BCD" : g_bootStore;
    if (ConfirmBootAction(std::wstring(action->name) + L"?\n\n" + target + L"\n" +
                          (row ? row->details + L"\n" : L"") + value) &&
        (firmware || BackupBeforeBootEdit()) && RunAdvancedBcd(args, nullptr, firmware))
        RefreshAdvancedBoot();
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
            std::wstring entries;
            const auto quoted = QuoteBootArg(path);
            if (!quoted.empty() && RunBcd(BootCtl(IDC_ADV_LOG), L"/store " + quoted + L" /enum", L"Open store", &entries)) {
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
