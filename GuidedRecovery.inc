// GuidedRecovery.inc — Upgraded Tab 4 ("Start Here"):
//   - Proactive system health & interrupted-journal detection summary on launch
//   - Locale-independent BCD check & guided repair with SHA-256 journaling
//   - Offline BSOD binary dump parser integration (MDMP & PAGEDU64)
//   - Direct shortcut to 0x7B & Driver Quarantine Diagnostics
#pragma once

enum {
    GR_TITLE = 2600, GR_CHECK, GR_CRASH, GR_COPY, GR_UNDO, GR_TARGET,
    GR_SUMMARY, GR_REPAIR, GR_DETAILS, GR_LOG, GR_CODE,
    GR_PASSWORD, GR_ACCOUNT, GR_OPEN_ACCOUNT, GR_OPEN_DIAG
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

static std::wstring BuildStartupHealthSummary() {
    std::wstring s = L"Choose the problem you\x2019re seeing. StarBoot inspects read-only first and writes a SHA-256 rollback journal before changing anything.\r\n\r\n";
    s += L"System Probe: ";
    s += g_sys.isWinPE ? L"WinRE / WinPE | " : L"Live Windows | ";
    s += g_sys.isUefi ? L"UEFI | " : L"Legacy BIOS | ";
    s += (g_sys.secureBoot == SecureBootState::Enabled) ? L"Secure Boot ON" :
         (g_sys.secureBoot == SecureBootState::Disabled) ? L"Secure Boot OFF" : L"Secure Boot Unknown";
    s += L" | " + std::to_wstring(g_sys.disks.size()) + L" disk(s), " + std::to_wstring(g_sys.volumes.size()) + L" volume(s)";
    if (!g_sys.vssCopies.empty())
        s += L", " + std::to_wstring(g_sys.vssCopies.size()) + L" Shadow Cop(y/ies)";
    if (g_sys.anySmartWarning)
        s += L"\r\n[CRITICAL] A disk reported SMART failure prediction! Save your files BEFORE running repairs.";
    if (g_sys.anyEspLowSpace)
        s += L"\r\n[WARNING] EFI System Partition has <15 MB free (bcdboot / Windows Update risk).";
    if (!g_sys.missingStorageControllers.empty())
        s += L"\r\n[WARNING] " + std::to_wstring(g_sys.missingStorageControllers.size()) +
             L" PCI storage/VMD controller(s) missing drivers — open Diagnostics & BSOD to inject INF.";

    int pendingCount = 0;
    for (const auto& j : LoadAllJournals()) {
        if (j.rec.state == "PENDING") ++pendingCount;
    }
    if (pendingCount > 0) {
        s += L"\r\n[RECOVERY] Detected " + std::to_wstring(pendingCount) +
             L" interrupted transaction(s) in rollback journal! Click \x201CUndo a boot menu repair\x201D to roll back safely.";
    }
    return s;
}

static void CreateGuidedRecovery() {
    auto add = [](const wchar_t* type, const wchar_t* label, DWORD flags, int x, int y,
                  int width, int height, int id) {
        return MkWnd(4, type, label, flags, x, y, width, height, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)));
    };
    const int baseY = kHeaderH + 46;
    HWND title = add(L"STATIC", L"My PC won\x2019t start \x2014 Guided Recovery", SS_LEFT, 24, baseY, 660, 42, GR_TITLE);
    SendMessageW(title, WM_SETFONT, reinterpret_cast<WPARAM>(g_fTitle), TRUE);
    add(L"BUTTON", L"Windows is missing from the boot menu", WS_TABSTOP, 24, baseY + 52, 300, 44, GR_CHECK);
    add(L"BUTTON", L"I see a blue screen (BSOD)", WS_TABSTOP, 336, baseY + 52, 220, 44, GR_CRASH);
    add(L"BUTTON", L"Reset my password or PIN", WS_TABSTOP, 568, baseY + 52, 230, 44, GR_PASSWORD);
    add(L"BUTTON", L"I need to save my files", WS_TABSTOP, 24, baseY + 106, 300, 44, GR_COPY);
    add(L"BUTTON", L"Undo a boot menu repair", WS_TABSTOP, 336, baseY + 106, 220, 44, GR_UNDO);
    add(L"BUTTON", L"0x7B && Driver Diagnostics \x2192", WS_TABSTOP, 568, baseY + 106, 230, 44, GR_OPEN_DIAG);

    HWND target = add(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL,
                      24, baseY + 168, 532, 240, GR_TARGET);
    SendMessageW(target, WM_SETFONT, reinterpret_cast<WPARAM>(g_fUi), TRUE);
    add(L"EDIT", L"", ES_MULTILINE | ES_READONLY | WS_VSCROLL | WS_BORDER | WS_TABSTOP,
        24, baseY + 208, 900, 150, GR_SUMMARY);
    add(L"BUTTON", L"Review repair\x2026", WS_TABSTOP, 24, baseY + 370, 155, 36, GR_REPAIR);
    add(L"BUTTON", L"Show technical details", BS_AUTOCHECKBOX | WS_TABSTOP, 192, baseY + 370, 225, 36, GR_DETAILS);
    HWND logEd = add(L"EDIT", L"", ES_MULTILINE | ES_READONLY | WS_VSCROLL | WS_BORDER | WS_TABSTOP,
                     24, baseY + 416, 900, 150, GR_LOG);
    SendMessageW(logEd, WM_SETFONT, reinterpret_cast<WPARAM>(g_fMono), TRUE);
    EnableWindow(target, FALSE);
    HWND code = add(L"EDIT", L"", WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 24, baseY + 168, 532, 30, GR_CODE);
    SendMessageW(code, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Type stop code (e.g. 0x7B, 0xEF, CRITICAL_PROCESS_DIED)"));
    HWND account = add(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL,
                       24, baseY + 168, 532, 240, GR_ACCOUNT);
    SendMessageW(account, WM_SETFONT, reinterpret_cast<WPARAM>(g_fUi), TRUE);
    for (const wchar_t* label : {L"Microsoft account", L"Local Windows account",
                                L"Local account from another administrator account", L"Windows Hello PIN",
                                L"Work or school account"}) {
        SendMessageW(account, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
    }
    SendMessageW(account, CB_SETCURSEL, 0, 0);
    add(L"BUTTON", L"Open recovery", WS_TABSTOP, 24, baseY + 370, 155, 36, GR_OPEN_ACCOUNT);
    EnableWindow(RecoveryControl(GR_REPAIR), FALSE);
    ShowWindow(RecoveryControl(GR_LOG), SW_HIDE);
}

static void LayoutGuidedRecovery(int width) {
    if (!RecoveryControl(GR_SUMMARY)) return;
    const int baseY = kHeaderH + 46;
    MoveWindow(RecoveryControl(GR_SUMMARY), 24, baseY + 208, max(360, width - 48), 150, TRUE);
    MoveWindow(RecoveryControl(GR_LOG), 24, baseY + 416, max(360, width - 48), 150, TRUE);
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
        RecoverySummary(L"If you use a personal Microsoft account, select \x201CI forgot my password\x201D at Windows sign-in "
                        L"or reset it online from another device.");
        action = L"https://account.live.com/password/reset";
        button = L"Open Microsoft reset";
        break;
    case 1:
        RecoverySummary(L"At Windows sign-in, choose Password -> Reset password and answer your security questions, "
                        L"or insert a previously created password reset USB.");
        action = L"https://support.microsoft.com/en-us/windows/security/change-or-reset-your-local-account-password-in-windows";
        button = L"Open Windows help";
        break;
    case 2:
        RecoverySummary(L"While signed in to another administrator account, open Computer Management -> "
                        L"Local Users and Groups -> Users -> Set Password.");
        action = L"compmgmt.msc";
        button = L"Open account tools";
        break;
    case 3:
        RecoverySummary(L"Select \x201CI forgot my PIN\x201D at Windows sign-in, or sign in with your password "
                        L"and reset PIN under Settings -> Accounts -> Sign-in options.");
        action = L"https://support.microsoft.com/en-us/windows/security/change-or-reset-your-pin-in-windows";
        button = L"Open PIN help";
        break;
    default:
        RecoverySummary(L"Use your organization\x2019s password recovery portal or contact IT support.");
        break;
    }
    SetWindowTextW(RecoveryControl(GR_OPEN_ACCOUNT), button);
    EnableWindow(RecoveryControl(GR_OPEN_ACCOUNT), action != nullptr);
    if (open && action && reinterpret_cast<INT_PTR>(ShellExecuteW(g_hMain, L"open", action, nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
        SetStatus(L"Could not open recovery link from this environment");
}

static std::vector<std::wstring> DetectRecoveryWindows() {
    std::vector<std::wstring> installations;
    for (const auto& v : g_sys.volumes) {
        if (v.isWindows && !v.windowsDir.empty()) installations.push_back(v.windowsDir);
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
    if (selected < 0 || static_cast<size_t>(selected) >= g_recoveryWindows.size()) {
        RecoverySummary(L"Select the Windows installation you want to check.");
        return;
    }
    const auto& windows = g_recoveryWindows[selected];
    g_selectedWindowsDir = windows;
    const auto stores = FindBcdStores();
    if (stores.size() != 1) {
        RecoverySummary(L"Found Windows at " + windows +
            L". StarBoot found " + std::to_wstring(stores.size()) +
            L" BCD store(s). Use Advanced Boot or Boot Fixer to select the intended store.");
        return;
    }
    std::wstring output;
    std::vector<starboot::BcdEntryInfo> entries = ReadBcdStoreViaHive(stores.front());
    if (entries.empty()) {
        if (!RunBcd(RecoveryControl(GR_LOG), L"/store " + QuoteBootArg(stores.front()) + L" /enum OSLOADER /v",
                    L"Read-only boot check", &output)) {
            RecoverySummary(L"Found Windows at " + windows +
                L", but the boot menu could not be read. Run StarBoot as Administrator.");
            return;
        }
        entries = starboot::ParseBcdTextResilient(output);
    }

    const std::wstring expected = L"partition=" + windows.substr(0, 2);
    wchar_t device[MAX_PATH] = {};
    QueryDosDeviceW(windows.substr(0, 2).c_str(), device, ARRAYSIZE(device));
    const std::wstring native = std::wstring(L"partition=") + device;

    for (const auto& row : entries) {
        if ((_wcsicmp(row.osDevice.c_str(), expected.c_str()) == 0 ||
             (device[0] && _wcsicmp(row.osDevice.c_str(), native.c_str()) == 0)) &&
             _wcsicmp(row.systemRoot.c_str(), windows.substr(2).c_str()) == 0) {
            RecoverySummary(L"The boot menu already has a Windows entry for " + windows +
                L".\r\nIf Windows still fails to start, click \u201CI see a blue screen\u201D or \u201C0x7B & Driver Diagnostics\u201D.");
            return;
        }
    }
    for (const auto& row : entries) {
        if (IsLoaderGuid(row.guid)) { g_recoveryLoader = row.guid; break; }
    }
    if (g_recoveryLoader.empty()) {
        RecoverySummary(L"Windows was found at " + windows +
            L", but the BCD store has no template loader entry. Open Boot Fixer to rebuild boot files via bcdboot.");
        return;
    }
    g_recoveryStore = stores.front();
    g_recoveryTarget = windows;
    RecoverySummary(L"Windows was found at " + windows +
        L", with no matching entry in the boot menu.\r\nStarBoot can back up the BCD (SHA-256 journaled) and add an entry.");
    EnableWindow(RecoveryControl(GR_REPAIR), TRUE);
}

static void CheckRecoveryWindows() {
    ScanSystemSnapshot();
    g_recoveryPasswordView = false;
    g_recoveryCrashView = false;
    g_recoveryChecked = true;
    LayoutRecoveryView();
    ShowWindow(RecoveryControl(GR_CODE), SW_HIDE);
    ShowWindow(RecoveryControl(GR_TARGET), SW_SHOW);
    g_recoveryWindows = DetectRecoveryWindows();
    HWND target = RecoveryControl(GR_TARGET);
    SendMessageW(target, CB_RESETCONTENT, 0, 0);
    for (const auto& windows : g_recoveryWindows) SendMessageW(target, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(windows.c_str()));
    EnableWindow(target, !g_recoveryWindows.empty());
    ClearRecoveryReview();
    if (g_recoveryWindows.empty()) {
        std::wstring msg = L"No accessible Windows installation was found.";
        if (!g_sys.missingStorageControllers.empty())
            msg += L"\r\nDetected missing PCI storage/VMD controller driver! Click \u201C0x7B & Driver Diagnostics\u201D -> Inject Storage INF.";
        else
            msg += L"\r\nCheck drive connections, BIOS AHCI/VMD mode, or unlock BitLocker if encrypted.";
        RecoverySummary(msg);
    } else if (g_recoveryWindows.size() == 1) {
        SendMessageW(target, CB_SETCURSEL, 0, 0);
        ReviewRecoveryTarget();
    } else {
        RecoverySummary(L"Multiple Windows installations found. Choose the one you want to check.");
        SetFocus(target);
    }
}

static void RepairRecoveryMenu() {
    if (!IsAdmin_()) { RecoverySummary(L"Restart StarBoot as Administrator to apply this repair."); return; }
    const auto target = g_recoveryTarget;
    const auto store = g_recoveryStore;
    ReviewRecoveryTarget();
    if (target.empty() || target != g_recoveryTarget || store != g_recoveryStore || g_recoveryLoader.empty()) return;
    if (!ConfirmBootAction(L"Add a Windows boot menu entry for " + target +
                           L"?\n\nStarBoot will first save a SHA-256 verified rollback backup.")) return;
    const auto previous = g_bootStore;
    g_bootStore = store;
    std::wstring jtx;
    const bool backedUp = BackupBeforeBootEdit(&jtx, "guided_bcd_repair");
    BootRow templateRow;
    templateRow.id = g_recoveryLoader;
    const bool repaired = backedUp && AddWindowsBootEntry(&templateRow, target);
    g_bootStore = previous;
    if (repaired) {
        UpdateJournalTxState(jtx, "COMMITTED");
        g_lastRecoveryStore = store;
        ClearRecoveryReview();
        RecoverySummary(L"Windows was added to the boot menu and committed to the rollback journal.\r\n"
                        L"Restart to test, or click \x201CUndo a boot menu repair\x201D to restore.");
    } else {
        RecoverySummary(backedUp ? L"The repair could not be completed. The rollback backup is safely stored in the journal."
                                 : L"StarBoot could not save a rollback backup, so no changes were made.");
    }
}

static void UpdateRecoveryCrashSummary() {
    auto codeTxt = GetCtlText(RecoveryControl(GR_CODE));
    const uint32_t code = starboot::ParseStopCodeText(codeTxt);
    std::wstring explanation;
    if (code != 0) {
        if (const auto* adv = starboot::LookupBugCheck(code)) {
            wchar_t hdr[128];
            swprintf(hdr, ARRAYSIZE(hdr), L"0x%08X (%s)\r\n", code, adv->symbol);
            explanation = std::wstring(hdr) + L"Cause: " + adv->cause + L"\r\nNext Action: " + adv->action;
        } else {
            explanation = L"Stop code recognized. Open Diagnostics & BSOD or export crash dumps via File Manager.";
        }
    } else {
        explanation = L"Type the stop code from your blue screen (e.g. 0x7B, 0xEF, 0xD1) or review parsed crash dumps below.";
    }
    if (g_recoveryHasDumps)
        explanation += L"\r\n\r\nCrash dump(s) parsed! Check \x201CShow technical details\x201D for full offline analysis.";
    RecoverySummary(explanation);
}

static void ShowRecoveryCrash() {
    ClearRecoveryReview();
    g_recoveryPasswordView = false;
    g_recoveryCrashView = true;
    LayoutRecoveryView();
    ShowWindow(RecoveryControl(GR_TARGET), SW_HIDE);
    ShowWindow(RecoveryControl(GR_CODE), SW_SHOW);
    SetWindowTextW(RecoveryControl(GR_LOG), L"");
    g_recoveryHasDumps = false;

    for (const auto& folder : DetectRecoveryWindows()) {
        const std::wstring mem = folder + L"\\MEMORY.DMP";
        if (FileExistsW(mem.c_str())) {
            AnalyzeDumpFile(mem, RecoveryControl(GR_LOG));
            g_recoveryHasDumps = true;
        }
        WIN32_FIND_DATAW entry = {};
        HANDLE search = FindFirstFileW((folder + L"\\Minidump\\*.dmp").c_str(), &entry);
        if (search != INVALID_HANDLE_VALUE) {
            int n = 0;
            do {
                if (!(entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && n < 3) {
                    AnalyzeDumpFile(folder + L"\\Minidump\\" + entry.cFileName, RecoveryControl(GR_LOG));
                    g_recoveryHasDumps = true;
                    ++n;
                }
            } while (FindNextFileW(search, &entry));
            FindClose(search);
        }
    }
    if (g_recoveryHasDumps) {
        g_recoveryDetails = true;
        SendMessageW(RecoveryControl(GR_DETAILS), BM_SETCHECK, BST_CHECKED, 0);
        ShowWindow(RecoveryControl(GR_LOG), SW_SHOW);
    }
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
    if (windows.size() == 1 || (index >= 0 && static_cast<size_t>(index) < windows.size())) {
        const auto& source = windows[windows.size() == 1 ? 0 : static_cast<size_t>(index)];
        NavigateFilePane(0, source.substr(0, 3));
    }
    MessageBoxW(g_hMain, L"Choose your USB drive or backup folder for the right pane.\n"
                L"Tip: Enable 'Verify SHA-256' or 'Bad-Sector Rescue' on failing drives.",
                L"Save my files", MB_OK | MB_ICONINFORMATION);
    wchar_t folder[MAX_PATH] = {};
    BrowseFolder(g_hMain, folder, ARRAYSIZE(folder));
    if (folder[0]) NavigateFilePane(1, folder);
    SetFocus(PaneControl(0, FM_LIST));
}

static void UndoRecoveryMenu() {
    if (!IsAdmin_()) { RecoverySummary(L"Restart StarBoot as Administrator to restore a rollback backup."); return; }
    // Look up most recent BCD backup in persistent SHA-256 journal!
    auto journals = LoadAllJournals();
    for (const auto& j : journals) {
        if (!j.rec.backupPath.empty() &&
            (j.rec.operation == "guided_bcd_repair" || j.rec.operation == "bcd_edit" || j.rec.operation == "bootfixer_bcd") &&
            j.rec.state != "ROLLED_BACK") {
            const std::wstring bakPath = Utf8ToWide(j.rec.backupPath);
            if (!FileExistsW(bakPath.c_str())) continue;
            // Verify backup SHA-256 before restoring!
            const std::string actualSha = HashFileSha256(bakPath);
            if (!j.rec.backupSha256.empty() && actualSha != j.rec.backupSha256) {
                RecoverySummary(L"Journal backup SHA-256 mismatch for " + bakPath + L" — refusing corrupted restore!");
                return;
            }
            const std::wstring targetStore = (j.rec.target == "SYSTEM_BCD") ? L"" : Utf8ToWide(j.rec.target);
            const auto prev = g_bootStore;
            g_bootStore = targetStore;
            bool ok = BootRestoreStore(bakPath);
            g_bootStore = prev;
            if (ok) UpdateJournalTxState(j.filePath, "ROLLED_BACK");
            RecoverySummary(ok ? L"Verified SHA-256 rollback backup restored successfully. Restart when ready."
                               : L"Restore was cancelled or could not be completed.");
            return;
        }
    }
    RecoverySummary(L"No journaled BCD backup was found. Use Advanced Boot -> Restore BCD to browse manually.");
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
    case GR_OPEN_DIAG: SetActiveTab(5); RunDeep0x7BDiagnostics(); return true;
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
