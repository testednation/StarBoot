enum {
    GR_TITLE = 2600, GR_CHECK, GR_CRASH, GR_COPY, GR_UNDO, GR_TARGET,
    GR_SUMMARY, GR_REPAIR, GR_DETAILS, GR_LOG, GR_CODE,
    GR_PASSWORD, GR_ACCOUNT, GR_OPEN_ACCOUNT
};

static std::vector<std::wstring> g_recoveryWindows;
static std::wstring g_recoveryStore, g_recoveryLoader, g_recoveryTarget;
static std::wstring g_lastRecoveryStore, g_lastRecoveryBackup;
static bool g_recoveryDetails = false;
static bool g_recoveryCrashView = false;
static bool g_recoveryHasDumps = false;
static bool g_recoveryChecked = false;
static bool g_recoveryPasswordView = false;

static HWND RecoveryControl(int id) { return GetDlgItem(g_hMain, id); }

static void CreateGuidedRecovery() {
    auto add = [](const wchar_t* type, const wchar_t* label, DWORD flags, int x, int y,
                  int width, int height, int id) {
        return MkWnd(4, type, label, flags, x, y, width, height, (HMENU)(INT_PTR)id);
    };
    HWND title = add(L"STATIC", L"My PC won’t start", SS_LEFT, 24, 108, 620, 48, GR_TITLE);
    SendMessageW(title, WM_SETFONT, (WPARAM)g_fTitle, TRUE);
    add(L"BUTTON", L"Windows is missing from the boot menu", WS_TABSTOP, 24, 170, 300, 48, GR_CHECK);
    add(L"BUTTON", L"I see a blue screen", WS_TABSTOP, 336, 170, 205, 48, GR_CRASH);
    add(L"BUTTON", L"I need to save my files", WS_TABSTOP, 24, 229, 300, 48, GR_COPY);
    add(L"BUTTON", L"Undo a boot menu repair", WS_TABSTOP, 336, 229, 205, 48, GR_UNDO);
    add(L"BUTTON", L"Reset my password or PIN", WS_TABSTOP, 553, 170, 230, 48, GR_PASSWORD);
    HWND target = add(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL,
                      24, 301, 517, 240, GR_TARGET);
    SendMessageW(target, WM_SETFONT, (WPARAM)g_fUi, TRUE);
    add(L"EDIT", L"Choose the problem you’re seeing. StarBoot will show what it found before it changes anything.",
        ES_MULTILINE | ES_READONLY | WS_VSCROLL | WS_BORDER | WS_TABSTOP, 24, 343, 900, 140, GR_SUMMARY);
    add(L"BUTTON", L"Review repair…", WS_TABSTOP, 24, 496, 155, 36, GR_REPAIR);
    add(L"BUTTON", L"Show technical details", BS_AUTOCHECKBOX | WS_TABSTOP, 192, 496, 225, 36, GR_DETAILS);
    add(L"EDIT", L"", ES_MULTILINE | ES_READONLY | WS_VSCROLL | WS_BORDER | WS_TABSTOP,
        24, 544, 900, 180, GR_LOG);
    EnableWindow(target, FALSE);
    HWND code = add(L"EDIT", L"", WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 24, 300, 517, 30, GR_CODE);
    SendMessageW(code, EM_SETCUEBANNER, TRUE, (LPARAM)L"Type the stop code shown on your blue screen");
    HWND account = add(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL,
                       24, 301, 517, 240, GR_ACCOUNT);
    SendMessageW(account, WM_SETFONT, (WPARAM)g_fUi, TRUE);
    for (const wchar_t* label : {L"Microsoft account", L"Local Windows account",
                                L"Local account from another administrator account", L"Windows Hello PIN",
                                L"Work or school account"}) {
        SendMessageW(account, CB_ADDSTRING, 0, (LPARAM)label);
    }
    SendMessageW(account, CB_SETCURSEL, 0, 0);
    add(L"BUTTON", L"Open recovery", WS_TABSTOP, 24, 496, 155, 36, GR_OPEN_ACCOUNT);
    EnableWindow(RecoveryControl(GR_REPAIR), FALSE);
    ShowWindow(RecoveryControl(GR_LOG), SW_HIDE);
}

static void LayoutGuidedRecovery(int width) {
    if (!RecoveryControl(GR_SUMMARY)) return;
    MoveWindow(RecoveryControl(GR_SUMMARY), 24, 343, max(360, width - 48), 140, TRUE);
    MoveWindow(RecoveryControl(GR_LOG), 24, 544, max(360, width - 48), 180, TRUE);
    ShowWindow(RecoveryControl(GR_LOG), g_curTab == 4 && g_recoveryDetails && !g_recoveryPasswordView ? SW_SHOW : SW_HIDE);
    ShowWindow(RecoveryControl(GR_CODE), g_curTab == 4 && g_recoveryCrashView ? SW_SHOW : SW_HIDE);
    ShowWindow(RecoveryControl(GR_TARGET), g_curTab == 4 && g_recoveryChecked && !g_recoveryCrashView &&
               !g_recoveryPasswordView ? SW_SHOW : SW_HIDE);
    for (const int id : {GR_ACCOUNT, GR_OPEN_ACCOUNT})
        ShowWindow(RecoveryControl(id), g_curTab == 4 && g_recoveryPasswordView ? SW_SHOW : SW_HIDE);
    for (const int id : {GR_REPAIR, GR_DETAILS})
        ShowWindow(RecoveryControl(id), g_curTab == 4 && !g_recoveryPasswordView ? SW_SHOW : SW_HIDE);
}

static void RecoverySummary(const std::wstring& text) {
    SetWindowTextW(RecoveryControl(GR_SUMMARY), text.c_str());
}

static void LayoutRecoveryView() {
    RECT bounds = {};
    GetClientRect(g_hMain, &bounds);
    LayoutGuidedRecovery(bounds.right);
}

static void UpdatePasswordRecovery(bool open) {
    const LRESULT choice = SendMessageW(RecoveryControl(GR_ACCOUNT), CB_GETCURSEL, 0, 0);
    const wchar_t* action = nullptr;
    const wchar_t* button = L"Open recovery";
    switch (choice) {
    case 0:
        RecoverySummary(L"If you use a personal Microsoft account, select “I forgot my password” at Windows sign-in. "
                        L"You can also reset it online from another device. Microsoft will ask you to verify your identity.");
        action = L"https://account.live.com/password/reset";
        button = L"Open Microsoft reset";
        break;
    case 1:
        RecoverySummary(L"At Windows sign-in, choose Password, then select Reset password and answer your security questions. "
                        L"If you already created a password reset USB, choose Use a password reset disk.");
        action = L"https://support.microsoft.com/en-us/windows/security/change-or-reset-your-local-account-password-in-windows";
        button = L"Open Windows help";
        break;
    case 2:
        RecoverySummary(L"While signed in to another administrator account on this PC, open Computer Management. "
                        L"Under Local Users and Groups > Users, right-click the local account and choose Set Password. "
                        L"Windows will show any effects on encrypted files and saved credentials before proceeding.");
        action = L"compmgmt.msc";
        button = L"Open account tools";
        break;
    case 3:
        RecoverySummary(L"Select “I forgot my PIN” at Windows sign-in if it appears. Otherwise, sign in with your "
                        L"password and open Settings > Accounts > Sign-in options > PIN (Windows Hello).");
        action = L"https://support.microsoft.com/en-us/windows/security/change-or-reset-your-pin-in-windows";
        button = L"Open PIN help";
        break;
    default:
        RecoverySummary(L"Use your organization’s password recovery page or contact your IT help desk. "
                        L"Your organization manages this account.");
        break;
    }
    SetWindowTextW(RecoveryControl(GR_OPEN_ACCOUNT), button);
    EnableWindow(RecoveryControl(GR_OPEN_ACCOUNT), action != nullptr);
    if (open && action && (INT_PTR)ShellExecuteW(g_hMain, L"open", action, nullptr, nullptr, SW_SHOWNORMAL) <= 32)
        SetStatus(L"Could not open recovery tools from this Windows session");
}

static std::vector<std::wstring> DetectRecoveryWindows() {
    std::vector<std::wstring> installations;
    const DWORD drives = GetLogicalDrives();
    wchar_t running[MAX_PATH] = {};
    HKEY pe;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\MiniNT",
                      0, KEY_QUERY_VALUE, &pe) == ERROR_SUCCESS) {
        RegCloseKey(pe);
        GetWindowsDirectoryW(running, ARRAYSIZE(running));
    }
    for (int index = 0; index < 26; ++index) {
        if (!(drives & (1UL << index))) continue;
        const std::wstring root = std::wstring(1, L'A' + index) + L":\\";
        const UINT type = GetDriveTypeW(root.c_str());
        if (type != DRIVE_FIXED && type != DRIVE_REMOVABLE) continue;
        const auto windows = root + L"Windows";
        if (_wcsicmp(windows.c_str(), running) == 0) continue;
        if (FileExistsW((windows + L"\\System32\\config\\SYSTEM").c_str()) &&
            (FileExistsW((windows + L"\\System32\\winload.efi").c_str()) ||
             FileExistsW((windows + L"\\System32\\winload.exe").c_str())))
            installations.push_back(windows);
    }
    return installations;
}

static void ClearRecoveryReview() {
    g_recoveryStore.clear();
    g_recoveryLoader.clear();
    g_recoveryTarget.clear();
    EnableWindow(RecoveryControl(GR_REPAIR), FALSE);
}

static void ReviewRecoveryTarget() {
    ClearRecoveryReview();
    const LRESULT selected = SendMessageW(RecoveryControl(GR_TARGET), CB_GETCURSEL, 0, 0);
    if (selected < 0 || (size_t)selected >= g_recoveryWindows.size()) {
        RecoverySummary(L"Select the Windows installation you want to check.");
        return;
    }
    const auto& windows = g_recoveryWindows[selected];
    const auto stores = FindBcdStores();
    if (stores.size() != 1) {
        RecoverySummary(L"Found Windows at " + windows +
            L". StarBoot couldn’t identify one boot menu to repair. Use Advanced Boot to choose the correct store.");
        return;
    }
    std::wstring output;
    if (!RunBcd(RecoveryControl(GR_LOG), L"/store " + QuoteBootArg(stores.front()) + L" /enum OSLOADER /v",
                L"Read-only boot check", &output)) {
        RecoverySummary(L"Found Windows at " + windows +
            L", but the boot menu could not be read. Open StarBoot as administrator and check again.");
        return;
    }
    const std::wstring expected = L"partition=" + windows.substr(0, 2);
    wchar_t device[MAX_PATH] = {};
    QueryDosDeviceW(windows.substr(0, 2).c_str(), device, ARRAYSIZE(device));
    const std::wstring native = std::wstring(L"partition=") + device;
    const auto rows = ParseBcdLoaders(output);
    for (const auto& row : rows) {
        if ((_wcsicmp(row.osDevice.c_str(), expected.c_str()) == 0 ||
             (device[0] && _wcsicmp(row.osDevice.c_str(), native.c_str()) == 0)) &&
             _wcsicmp(row.systemRoot.c_str(), windows.substr(2).c_str()) == 0) {
            RecoverySummary(L"The boot menu already has a Windows entry for " + windows +
                L". If Windows still fails to start, choose “I see a blue screen” or review Boot Fixer.");
            return;
        }
    }
    for (const auto& row : rows) {
        if (IsAccessibleWindowsLoader(row)) {
            if (!g_recoveryLoader.empty()) break;
            g_recoveryLoader = row.guid;
        }
    }
    if (g_recoveryLoader.empty()) {
        RecoverySummary(L"Windows was found at " + windows +
            L". The boot menu has no verified Windows entry to copy. Use Boot Fixer for a manual repair.");
        return;
    }
    g_recoveryStore = stores.front();
    g_recoveryTarget = windows;
    RecoverySummary(L"Windows was found at " + windows +
        L", but no matching entry was found in the boot menu. StarBoot can back up that menu and add an entry.");
    EnableWindow(RecoveryControl(GR_REPAIR), TRUE);
}

static void CheckRecoveryWindows() {
    g_recoveryPasswordView = false;
    g_recoveryCrashView = false;
    g_recoveryChecked = true;
    LayoutRecoveryView();
    ShowWindow(RecoveryControl(GR_CODE), SW_HIDE);
    ShowWindow(RecoveryControl(GR_TARGET), SW_SHOW);
    g_recoveryWindows = DetectRecoveryWindows();
    HWND target = RecoveryControl(GR_TARGET);
    SendMessageW(target, CB_RESETCONTENT, 0, 0);
    for (const auto& windows : g_recoveryWindows) SendMessageW(target, CB_ADDSTRING, 0, (LPARAM)windows.c_str());
    EnableWindow(target, !g_recoveryWindows.empty());
    ClearRecoveryReview();
    if (g_recoveryWindows.empty()) {
        RecoverySummary(L"No accessible Windows installation was found. Check that the startup drive is connected. "
                        L"If BitLocker locked the drive, unlock it with your recovery key and run the check again.");
    } else if (g_recoveryWindows.size() == 1) {
        SendMessageW(target, CB_SETCURSEL, 0, 0);
        ReviewRecoveryTarget();
    } else {
        RecoverySummary(L"More than one Windows installation was found. Choose the one you want to check.");
        SetFocus(target);
    }
}

static void RepairRecoveryMenu() {
    if (!IsAdmin_()) { RecoverySummary(L"Restart StarBoot as administrator to apply this repair."); return; }
    const auto target = g_recoveryTarget;
    const auto store = g_recoveryStore;
    ReviewRecoveryTarget();
    if (target.empty() || target != g_recoveryTarget || store != g_recoveryStore || g_recoveryLoader.empty()) return;
    if (!ConfirmBootAction(L"Add a Windows boot menu entry for " + target +
                           L"?\n\nStarBoot will first save a copy of the current boot menu.")) return;
    const auto previous = g_bootStore;
    g_bootStore = store;
    SYSTEMTIME now = {};
    GetLocalTime(&now);
    wchar_t stamp[32];
    swprintf(stamp, ARRAYSIZE(stamp), L"%04u-%02u-%02u %02u-%02u-%02u", now.wYear, now.wMonth,
             now.wDay, now.wHour, now.wMinute, now.wSecond);
    const auto backup = store + L".Before Windows boot menu repair " + stamp + L".bcd";
    BootRow templateRow;
    templateRow.id = g_recoveryLoader;
    const bool backedUp = SaveBootStore(backup);
    const bool repaired = backedUp && AddWindowsBootEntry(&templateRow, target);
    g_bootStore = previous;
    if (backedUp) {
        g_lastRecoveryStore = store;
        g_lastRecoveryBackup = backup;
        Log(RecoveryControl(GR_LOG), L"Previous boot menu saved to %s.", backup.c_str());
    }
    if (repaired) {
        std::wstring output;
        const bool read = RunBcd(RecoveryControl(GR_LOG), L"/store " + QuoteBootArg(store) +
            L" /enum OSLOADER /v", L"Verify boot menu", &output);
        bool verified = false;
        if (read) for (const auto& loader : ParseBcdLoaders(output)) {
            if (_wcsicmp(loader.osDevice.c_str(), (L"partition=" + target.substr(0, 2)).c_str()) == 0 &&
                _wcsicmp(loader.systemRoot.c_str(), target.substr(2).c_str()) == 0) verified = true;
        }
        ClearRecoveryReview();
        RecoverySummary(verified
            ? L"Windows was added to the boot menu. Restart when ready and choose the new Windows entry. "
              L"You can restore the backup with “Undo a boot menu repair.”"
            : L"The repair command finished, but StarBoot could not verify the new entry. The previous boot menu backup is available.");
    } else RecoverySummary(backedUp ? L"The repair could not be completed. The previous boot menu backup is available."
                                    : L"StarBoot couldn’t save a backup, so it did not start the repair.");
}

static void UpdateRecoveryCrashSummary() {
    auto code = GetCtlText(RecoveryControl(GR_CODE));
    for (auto& character : code) character = towupper(character);
    const bool storage = code == L"0X7B" || code == L"0X0000007B" || code == L"INACCESSIBLE_BOOT_DEVICE";
    const std::wstring explanation = storage
        ? L"Windows lost access to its startup drive. Check that the drive is visible and unlocked, then open Boot Fixer."
        : code.empty() ? L"Type the stop code shown on your blue screen."
                       : L"Keep this stop code with your crash files when asking for help.";
    RecoverySummary(explanation + L"\r\n\r\n" +
                    (g_recoveryHasDumps ? L"Crash files found. Open “Show technical details” for their locations."
                                        : L"No crash dump was found in the standard locations."));
}

static void ShowRecoveryCrash() {
    ClearRecoveryReview();
    g_recoveryPasswordView = false;
    g_recoveryCrashView = true;
    LayoutRecoveryView();
    ShowWindow(RecoveryControl(GR_TARGET), SW_HIDE);
    ShowWindow(RecoveryControl(GR_CODE), SW_SHOW);
    const auto windows = DetectRecoveryWindows();
    std::wstring found;
    for (const auto& folder : windows) {
        if (FileExistsW((folder + L"\\MEMORY.DMP").c_str())) found += folder + L"\\MEMORY.DMP\r\n";
        WIN32_FIND_DATAW entry;
        HANDLE search = FindFirstFileW((folder + L"\\Minidump\\*.dmp").c_str(), &entry);
        if (search != INVALID_HANDLE_VALUE) {
            FindClose(search);
            found += folder + L"\\Minidump\r\n";
        }
    }
    SetWindowTextW(RecoveryControl(GR_LOG), found.empty() ? L"No crash dump found in the standard Windows locations." : found.c_str());
    g_recoveryHasDumps = !found.empty();
    UpdateRecoveryCrashSummary();
    SetFocus(RecoveryControl(GR_CODE));
}

static void StartRecoveryFileCopy() {
    const auto windows = DetectRecoveryWindows();
    const auto index = SendMessageW(RecoveryControl(GR_TARGET), CB_GETCURSEL, 0, 0);
    SetActiveTab(1);
    g_dualPane = true;
    SendMessageW(FileControl(FM_DUAL), BM_SETCHECK, BST_CHECKED, 0);
    ShowFileManager();
    if (windows.size() == 1 || (index >= 0 && (size_t)index < windows.size())) {
        const auto& source = windows[windows.size() == 1 ? 0 : (size_t)index];
        NavigateFilePane(0, source.substr(0, 3));
    } else {
        MessageBoxW(g_hMain, L"First, choose the folder containing the files you want to save.",
                    L"Save my files", MB_OK | MB_ICONINFORMATION);
        wchar_t source[MAX_PATH] = {};
        BrowseFolder(g_hMain, source, ARRAYSIZE(source));
        if (!source[0]) return;
        NavigateFilePane(0, source);
    }
    MessageBoxW(g_hMain, L"Choose your USB drive or backup folder for the right pane. "
                L"Open your files on the left, select one, then choose Copy to right.",
                L"Save my files", MB_OK | MB_ICONINFORMATION);
    wchar_t folder[MAX_PATH] = {};
    BrowseFolder(g_hMain, folder, ARRAYSIZE(folder));
    if (folder[0]) NavigateFilePane(1, folder);
    SetFocus(PaneControl(0, FM_LIST));
}

static void UndoRecoveryMenu() {
    if (!IsAdmin_()) { RecoverySummary(L"Restart StarBoot as administrator to restore a backup."); return; }
    auto store = g_lastRecoveryStore;
    auto backup = g_lastRecoveryBackup;
    if (store.empty()) {
        const auto stores = FindBcdStores();
        if (stores.size() != 1) {
            RecoverySummary(L"Open the correct boot menu in Advanced Boot and choose Restore BCD.");
            return;
        }
        store = stores.front();
        WIN32_FIND_DATAW file = {};
        HANDLE search = FindFirstFileW((store + L".Before Windows boot menu repair *.bcd").c_str(), &file);
        if (search != INVALID_HANDLE_VALUE) {
            FILETIME latest = {};
            do {
                if ((file.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
                    CompareFileTime(&file.ftLastWriteTime, &latest) < 0) continue;
                latest = file.ftLastWriteTime;
                backup = store.substr(0, store.find_last_of(L'\\') + 1) + file.cFileName;
            } while (FindNextFileW(search, &file));
            FindClose(search);
        }
        if (backup.empty()) {
            RecoverySummary(L"No guided repair backup was found. To restore a backup you saved elsewhere, use Advanced Boot.");
            return;
        }
    }
    const auto previous = g_bootStore;
    g_bootStore = store;
    const bool restored = BootRestoreStore(backup);
    g_bootStore = previous;
    RecoverySummary(restored ? L"The previous boot menu was restored. Restart when you’re ready."
                             : L"The restore was cancelled or could not be completed.");
}

static bool GuidedRecoveryCommand(int id, int notification) {
    switch (id) {
    case GR_CHECK: CheckRecoveryWindows(); return true;
    case GR_TARGET: if (notification == CBN_SELCHANGE) ReviewRecoveryTarget(); return true;
    case GR_REPAIR: RepairRecoveryMenu(); return true;
    case GR_CRASH: ShowRecoveryCrash(); return true;
    case GR_CODE: if (notification == EN_CHANGE) UpdateRecoveryCrashSummary(); return true;
    case GR_COPY: StartRecoveryFileCopy(); return true;
    case GR_UNDO: UndoRecoveryMenu(); return true;
    case GR_PASSWORD:
        ClearRecoveryReview();
        g_recoveryCrashView = false;
        g_recoveryPasswordView = true;
        LayoutRecoveryView();
        UpdatePasswordRecovery(false);
        SetFocus(RecoveryControl(GR_ACCOUNT));
        return true;
    case GR_ACCOUNT: if (notification == CBN_SELCHANGE) UpdatePasswordRecovery(false); return true;
    case GR_OPEN_ACCOUNT: UpdatePasswordRecovery(true); return true;
    case GR_DETAILS:
        g_recoveryDetails = SendMessageW(RecoveryControl(GR_DETAILS), BM_GETCHECK, 0, 0) == BST_CHECKED;
        ShowWindow(RecoveryControl(GR_LOG), g_recoveryDetails ? SW_SHOW : SW_HIDE);
        return true;
    default: return false;
    }
}
