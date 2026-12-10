// StarBoot — GUI boot-image toolkit, file manager and boot fixer.
// Pure Win32 (no CRT UI deps), MinGW-w64 build, dark Fluent style like StarChange.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winioctl.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdarg.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <algorithm>
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "advapi32.lib")

#ifndef min
#define min(a,b) (((a)<(b))?(a):(b))
#endif
#ifndef max
#define max(a,b) (((a)>(b))?(a):(b))
#endif

// ---------- palette (light theme) ----------
#define CLR_CANVAS_BG       RGB(244,245,247)   // #F4F5F7
#define CLR_CARD_BG         RGB(255,255,255)   // #FFFFFF
#define CLR_CARD_BORDER     RGB(222,224,228)   // #DEE0E4
#define CLR_ACCENT          RGB(234,88,12)     // #EA580C (deep orange, AA on white)
#define CLR_ACCENT_HOVER    RGB(249,115,22)    // #F97316
#define CLR_ACCENT_PRESSED  RGB(194,65,12)     // #C2410C
#define CLR_TEXT_PRIMARY    RGB(24,24,27)      // #18181B
#define CLR_TEXT_MUTED      RGB(113,113,122)   // #71717A
#define CLR_TEXT_BODY       RGB(63,63,70)      // #3F3F46
#define CLR_BTN_BG          RGB(255,255,255)   // #FFFFFF
#define CLR_BTN_BORDER      RGB(203,205,210)   // #CBCDD2
#define CLR_ROW_ALT         RGB(247,248,250)   // #F7F8FA
#define CLR_INPUT_BG        RGB(255,255,255)   // #FFFFFF
#define CLR_GOOD            RGB(21,128,61)     // #15803D
#define CLR_BAD             RGB(185,28,28)     // #B91C1C
#define CLR_WARN            RGB(180,83,9)      // #B45309

// ---------- control ids ----------
#define IDC_NAV_BASE        2000   // nav buttons
#define IDC_STATUSBAR       2050
// Boot Images tab
#define IDC_IMG_PATH_EDIT   2101
#define IDC_IMG_BROWSE_BTN  2102
#define IDC_IMG_INFO_BTN    2103
#define IDC_IMG_APPLY_EDIT  2104
#define IDC_IMG_APPLY_BROWSE 2105
#define IDC_IMG_APPLY_BTN   2106
#define IDC_IMG_CAP_DIR_EDIT 2107
#define IDC_IMG_CAP_BROWSE  2108
#define IDC_IMG_CAP_NAME_EDIT 2109
#define IDC_IMG_CAP_BTN     2110
#define IDC_IMG_LIST        2111
#define IDC_IMG_REFRESH_BTN 2112
#define IDC_IMG_LOG         2113
// Boot Fixer tab
#define IDC_FIX_SCAN_BTN    2301
#define IDC_FIX_LIST        2302
#define IDC_FIX_ALL_BTN     2303
#define IDC_FIX_LOG         2304
#define IDC_FIX_BKUP_CHK    2305
// bootrec group
#define IDC_BR_FIXMBR_CHK   2306
#define IDC_BR_FIXBOOT_CHK  2307
#define IDC_BR_SCANOS_CHK   2308
#define IDC_BR_REBUILD_CHK  2309
#define IDC_BR_RUN_BTN      2310
#define IDC_BR_ALL_BTN      2311
#define IDC_7B_STORE       2313
#define IDC_7B_GUID        2314
#define IDC_7B_CREATE      2315
#define IDC_7B_UNDO        2316
#define IDC_7B_AUTO        2317
#define IDC_CLOVER_INSTALL 2318
#define IDC_CLOVER_RESTORE 2319
#define IDC_WINDOWS_BOOT_FIRST 2320

// ---------- layout constants ----------
static const int kHeaderH  = 96;
static const int kNavTop   = 50;
static const int kNavH     = 42;
static const int kNavW     = 118;
static const int kNavGap   = 8;
static const int kRowH     = 32;
static const int kBtnH     = 38;

static const wchar_t* kTabNames[] = { L"Boot Images", L"File Manager", L"Boot Fixer", L"Advanced Boot", L"Start Here" };
static const int kNumTabs = sizeof(kTabNames) / sizeof(kTabNames[0]);

static HINSTANCE g_hInst = NULL;
static HWND g_hMain = NULL;
static HWND g_hStatus = NULL;
static HFONT g_fTitle = NULL, g_fUi = NULL, g_fUiBold = NULL, g_fMono = NULL;
static HBRUSH g_brCanvas = NULL, g_brCard = NULL, g_brInput = NULL;
static int g_curTab = 0;
static HWND g_tabCtl[kNumTabs][24];
static int  g_tabCtlCount[kNumTabs] = {0};

// ---------- helpers ----------
static void Log(HWND edit, const wchar_t* fmt, ...) {
    if (!edit) return;
    wchar_t buf[2048];
    va_list args; va_start(args, fmt);
    _vsnwprintf(buf, 2047, fmt, args);
    va_end(args);
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t line[2100];
    _snwprintf(line, 2099, L"[%02d:%02d:%02d] %s\r\n", st.wHour, st.wMinute, st.wSecond, buf);
    int len = GetWindowTextLengthW(edit);
    SendMessageW(edit, EM_SETSEL, len, len);
    SendMessageW(edit, EM_REPLACESEL, FALSE, (LPARAM)line);
}
static std::wstring GetCtlText(HWND h) {
    int n = GetWindowTextLengthW(h);
    std::wstring s(n, L'\0');
    GetWindowTextW(h, n ? &s[0] : NULL, n + 1);
    return s;
}
static void SetStatus(const wchar_t* s) { if (g_hStatus) SendMessageW(g_hStatus, SB_SETTEXTW, 0, (LPARAM)s); }
static bool FileExistsW(const wchar_t* p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }
static bool DirExistsW(const wchar_t* p) {
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
static bool IsAdmin_() {
    BOOL ok = FALSE;
    PSID adm = NULL;
    SID_IDENTIFIER_AUTHORITY nt = SECURITY_NT_AUTHORITY;
    if (AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0,0,0,0,0,0, &adm)) {
        CheckTokenMembership(NULL, adm, &ok);
        FreeSid(adm);
    }
    return !!ok;
}
static std::wstring HumanSize(ULONGLONG bytes) {
    wchar_t b[64];
    if (bytes >= 1024ULL*1024*1024) _snwprintf(b, 64, L"%.2f GB", bytes/1073741824.0);
    else if (bytes >= 1024*1024)    _snwprintf(b, 64, L"%.1f MB", bytes/1048576.0);
    else if (bytes >= 1024)         _snwprintf(b, 64, L"%.1f KB", bytes/1024.0);
    else _snwprintf(b, 64, L"%u B", (unsigned)bytes);
    return b;
}
// Run a command, capture output lines into the log edit.
static bool RunCapture(HWND logEdit, const wchar_t* cmd, const wchar_t* tag,
                       std::wstring* output = nullptr) {
    if (output) output->clear();
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE rd = NULL, wr = NULL;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return false;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si; PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si)); ZeroMemory(&pi, sizeof(pi));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = NULL;
    wchar_t* cmdBuf = _wcsdup(cmd);
    BOOL ok = CreateProcessW(NULL, cmdBuf, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    free(cmdBuf);
    CloseHandle(wr);
    if (!ok) { CloseHandle(rd); Log(logEdit, L"%s: failed to start (err %lu)", tag, GetLastError()); return false; }
    char chunk[4096]; DWORD n = 0;
    std::string acc;
    while (ReadFile(rd, chunk, sizeof(chunk), &n, NULL) && n) acc.append(chunk, n);
    CloseHandle(rd);
    WaitForSingleObject(pi.hProcess, 120000);
    DWORD code = 0; GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    // convert to wide, split lines
    if (!acc.empty()) {
        int wlen = MultiByteToWideChar(CP_OEMCP, 0, acc.c_str(), (int)acc.size(), NULL, 0);
        std::wstring w(wlen, L'\0');
        MultiByteToWideChar(CP_OEMCP, 0, acc.c_str(), (int)acc.size(), &w[0], wlen);
        if (output) *output = w;
        size_t pos = 0;
        while (pos < w.size()) {
            size_t e = w.find_first_of(L"\r\n", pos);
            std::wstring line = w.substr(pos, e == std::wstring::npos ? std::wstring::npos : e - pos);
            if (!line.empty()) Log(logEdit, L"%s| %s", tag, line.c_str());
            if (e == std::wstring::npos) break;
            pos = w.find_first_not_of(L"\r\n", e);
        }
    }
    Log(logEdit, L"%s: exit code %lu", tag, code);
    return code == 0;
}
static void AddCtl(int tab, HWND h) {
    if (h && g_tabCtlCount[tab] < 24) g_tabCtl[tab][g_tabCtlCount[tab]++] = h;
}
static void LayoutGuidedRecovery(int width);
static void SetActiveTab(int t) {
    if (t < 0 || t >= kNumTabs) return;
    InvalidateRect(GetDlgItem(g_hMain, IDC_NAV_BASE + g_curTab), NULL, TRUE);
    g_curTab = t;
    InvalidateRect(GetDlgItem(g_hMain, IDC_NAV_BASE + g_curTab), NULL, TRUE);
    for (int i = 0; i < kNumTabs; i++)
        for (int j = 0; j < g_tabCtlCount[i]; j++)
            ShowWindow(g_tabCtl[i][j], i == t ? SW_SHOW : SW_HIDE);
    SetStatus(kTabNames[t]);
    if (t == 4) {
        RECT client;
        GetClientRect(g_hMain, &client);
        LayoutGuidedRecovery(client.right);
    }
    if (t == 1) PostMessageW(g_hMain, WM_APP + 3, 0, 0); // refresh file manager
}

// ================= BOOT IMAGES =================
struct ImgItem { std::wstring path; ULONGLONG size; };
static std::vector<ImgItem> g_imgs;

static void ImgRefreshList(HWND list, const wchar_t* dir) {
    ListView_DeleteAllItems(list);
    g_imgs.clear();
    wchar_t pattern[1100]; _snwprintf(pattern, 1099, L"%s\\*", dir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    static const wchar_t* kImgExts[] = { L".wim", L".esd", L".iso", L".vhd", L".vhdx" };
    int i = 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        wchar_t ext[16]; _snwprintf(ext, 15, L".%s", PathFindExtensionW(fd.cFileName) + 1);
        CharLowerW(ext);
        bool match = false;
        for (auto e : kImgExts) if (!wcscmp(ext, e)) { match = true; break; }
        if (!match) continue;
        ULONGLONG sz = ((ULONGLONG)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        ImgItem it; it.path = std::wstring(dir) + L"\\" + fd.cFileName; it.size = sz;
        g_imgs.push_back(it);
        wchar_t idx[16]; _snwprintf(idx, 15, L"%d", ++i);
        LVITEMW lvi; ZeroMemory(&lvi, sizeof(lvi));
        lvi.mask = LVIF_TEXT; lvi.iItem = i - 1; lvi.pszText = fd.cFileName;
        ListView_InsertItem(list, &lvi);
        std::wstring szs = HumanSize(sz);
        ListView_SetItemText(list, i - 1, 1, (LPWSTR)szs.c_str());
        ListView_SetItemText(list, i - 1, 2, (LPWSTR)(ext + 1));
        ListView_SetItemText(list, i - 1, 3, (LPWSTR)it.path.c_str());
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    wchar_t n[64]; _snwprintf(n, 63, L"%d image(s)", i);
    SetStatus(n);
}

static void ImgDoInfo(HWND log) {
    std::wstring img = GetCtlText(GetDlgItem(g_hMain, IDC_IMG_PATH_EDIT));
    if (img.empty() || !FileExistsW(img.c_str())) { MessageBoxW(g_hMain, L"Choose an existing image file first.", L"StarBoot", MB_ICONWARNING); return; }
    wchar_t cmd[1300]; _snwprintf(cmd, 1299, L"dism.exe /English /Get-WimInfo /WimFile:\"%s\"", img.c_str());
    Log(log, L"Reading image info: %s", img.c_str());
    RunCapture(log, cmd, L"INFO");
}

static void ImgDoApply(HWND log) {
    std::wstring img = GetCtlText(GetDlgItem(g_hMain, IDC_IMG_PATH_EDIT));
    std::wstring dir = GetCtlText(GetDlgItem(g_hMain, IDC_IMG_APPLY_EDIT));
    if (img.empty() || !FileExistsW(img.c_str())) { MessageBoxW(g_hMain, L"Choose an existing image file first.", L"StarBoot", MB_ICONWARNING); return; }
    if (dir.empty() || !DirExistsW(dir.c_str())) { MessageBoxW(g_hMain, L"Choose an existing folder to apply into.", L"StarBoot", MB_ICONWARNING); return; }
    if (MessageBoxW(g_hMain, L"Apply image index 1 into the selected folder?\nExisting files may be overwritten.", L"StarBoot", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    wchar_t cmd[2400]; _snwprintf(cmd, 2399, L"dism.exe /English /Apply-Image /ImageFile:\"%s\" /Index:1 /ApplyDir:\"%s\\\"", img.c_str(), dir.c_str());
    Log(log, L"Applying %s -> %s", img.c_str(), dir.c_str());
    SetStatus(L"Applying image (this can take a while)...");
    RunCapture(log, cmd, L"APPLY");
    SetStatus(L"Apply finished");
}

static void ImgDoCapture(HWND log) {
    std::wstring dir = GetCtlText(GetDlgItem(g_hMain, IDC_IMG_CAP_DIR_EDIT));
    std::wstring name = GetCtlText(GetDlgItem(g_hMain, IDC_IMG_CAP_NAME_EDIT));
    std::wstring img = GetCtlText(GetDlgItem(g_hMain, IDC_IMG_PATH_EDIT));
    if (dir.empty() || !DirExistsW(dir.c_str())) { MessageBoxW(g_hMain, L"Choose an existing folder to capture.", L"StarBoot", MB_ICONWARNING); return; }
    if (img.empty()) { MessageBoxW(g_hMain, L"Set the target .wim path in the Image box first.", L"StarBoot", MB_ICONWARNING); return; }
    if (name.empty()) name = L"StarBoot capture";
    wchar_t cmd[2400]; _snwprintf(cmd, 2399, L"dism.exe /English /Capture-Image /ImageFile:\"%s\" /CaptureDir:\"%s\" /Name:\"%s\"", img.c_str(), dir.c_str(), name.c_str());
    Log(log, L"Capturing %s -> %s", dir.c_str(), img.c_str());
    SetStatus(L"Capturing image (this can take a while)...");
    RunCapture(log, cmd, L"CAPTURE");
    SetStatus(L"Capture finished");
    ImgRefreshList(GetDlgItem(g_hMain, IDC_IMG_LIST), img.empty() ? L"." : img.substr(0, img.find_last_of(L"\\")).c_str());
}

// ================= BOOT FIXER =================
struct FixItem {
    std::wstring name, detail, cmd;
    bool problem;   // true = needs fixing
    bool fixable;   // has a command
};
static std::vector<FixItem> g_fixes;

static bool IsEFI() {
    typedef BOOL (WINAPI *GetFirmwareTypeFn)(DWORD*);
    static GetFirmwareTypeFn fn = NULL;
    static bool loaded = false, isEfi = false;
    if (!loaded) {
        loaded = true;
        HMODULE k = GetModuleHandleW(L"kernel32.dll");
        if (k) fn = (GetFirmwareTypeFn)GetProcAddress(k, "GetFirmwareType");
        if (fn) { DWORD t = 0; if (fn(&t) && t == 2) isEfi = true; }  // FirmwareTypeUefi = 2
    }
    return isEfi;
}
static bool BcdEnumWorks() {
    STARTUPINFOW si; PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si)); ZeroMemory(&pi, sizeof(pi));
    si.cb = sizeof(si); si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    wchar_t cmd[] = L"bcdedit.exe /enum {bootmgr}";
    BOOL ok = CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    if (!ok) return false;
    WaitForSingleObject(pi.hProcess, 15000);
    DWORD code = 0; GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return code == 0;
}
static void FixScan(HWND list, HWND log) {
    ListView_DeleteAllItems(list);
    g_fixes.clear();
    wchar_t winDir[MAX_PATH], sysDrive[16];
    GetWindowsDirectoryW(winDir, MAX_PATH);
    _snwprintf(sysDrive, 15, L"%c:", winDir[0]);

    // 1. BCD store
    {
        FixItem it; it.name = L"Boot Configuration Data (BCD)";
        bool bcdFile = FileExistsW(L"C:\\Boot\\BCD");
        bool enumOk = BcdEnumWorks();
        if (bcdFile && enumOk) { it.problem = false; it.detail = L"BCD store found and readable"; }
        else { it.problem = true; it.detail = bcdFile ? L"BCD exists but bcdedit cannot read it (corrupt or permissions)"
                                                      : L"BCD store missing or unreadable"; }
        it.cmd = L"bcdboot.exe " + std::wstring(sysDrive) + L"\\Windows";
        it.fixable = true;
        g_fixes.push_back(it);
    }
    // 2. bootmgr / EFI boot file
    {
        FixItem it; it.name = IsEFI() ? L"EFI boot manager (bootmgfw.efi)" : L"Boot manager (bootmgr)";
        if (IsEFI()) {
            bool ok = BcdEnumWorks();
            it.problem = !ok;
            it.detail = ok ? L"UEFI boot path responds" : L"UEFI boot entries not readable — BCD rebuild recommended";
        } else {
            std::wstring bm = std::wstring(sysDrive) + L"\\bootmgr";
            bool ok = FileExistsW(bm.c_str());
            it.problem = !ok;
            it.detail = ok ? L"bootmgr present on system drive" : L"bootmgr missing on system drive";
        }
        it.cmd = L"bcdboot.exe " + std::wstring(sysDrive) + L"\\Windows";
        it.fixable = true;
        g_fixes.push_back(it);
    }
    // 3. Windows installation
    {
        FixItem it; it.name = L"Windows installation";
        std::wstring win = std::wstring(sysDrive) + L"\\Windows";
        it.problem = !DirExistsW(win.c_str());
        it.detail = it.problem ? L"Windows folder not found on the system drive" : L"Windows folder found";
        it.fixable = false;
        g_fixes.push_back(it);
    }
    // 4. Boot folder
    {
        FixItem it; it.name = L"Boot folder (C:\\Boot)";
        std::wstring bf = std::wstring(sysDrive) + L"\\Boot";
        it.problem = !DirExistsW(bf.c_str());
        it.detail = it.problem ? L"Boot folder missing" : L"Boot folder present";
        it.cmd = L"bcdboot.exe " + std::wstring(sysDrive) + L"\\Windows";
        it.fixable = true;
        g_fixes.push_back(it);
    }
    // 5. WinRE
    {
        FixItem it; it.name = L"Windows Recovery Environment (WinRE)";
        // reagentc /info exit code 0 => enabled
        STARTUPINFOW si; PROCESS_INFORMATION pi;
        ZeroMemory(&si, sizeof(si)); ZeroMemory(&pi, sizeof(pi));
        si.cb = sizeof(si); si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
        wchar_t cmd[] = L"reagentc.exe /info";
        BOOL ok = CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
        bool enabled = false;
        if (ok) {
            WaitForSingleObject(pi.hProcess, 15000);
            DWORD code = 0; GetExitCodeProcess(pi.hProcess, &code);
            enabled = (code == 0);
            CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        }
        it.problem = !enabled;
        it.detail = enabled ? L"WinRE is enabled" : L"WinRE disabled or not configured (bootrec tools need WinRE)";
        it.fixable = false;
        g_fixes.push_back(it);
    }
    // 6. Disk free space on system drive
    {
        FixItem it; it.name = L"Free space on system drive";
        ULARGE_INTEGER freeBytes = {0}, total = {0};
        std::wstring root = std::wstring(sysDrive) + L"\\";
        BOOL ok = GetDiskFreeSpaceExW(root.c_str(), &freeBytes, &total, NULL);
        it.problem = ok && freeBytes.QuadPart < 100ULL * 1024 * 1024;
        it.detail = ok ? (L"Free: " + HumanSize(freeBytes.QuadPart)).c_str() : L"Could not query";
        it.fixable = false;
        g_fixes.push_back(it);
    }

    for (int i = 0; i < (int)g_fixes.size(); i++) {
        LVITEMW lvi; ZeroMemory(&lvi, sizeof(lvi));
        lvi.mask = LVIF_TEXT | LVIF_PARAM; lvi.iItem = i; lvi.pszText = (LPWSTR)g_fixes[i].name.c_str(); lvi.lParam = i;
        ListView_InsertItem(list, &lvi);
        ListView_SetItemText(list, i, 1, (LPWSTR)g_fixes[i].detail.c_str());
        ListView_SetItemText(list, i, 2, (LPWSTR)(g_fixes[i].problem ? L"Issue" : L"OK"));
        ListView_SetCheckState(list, i, g_fixes[i].problem && g_fixes[i].fixable);
    }
    int issues = 0;
    for (auto& f : g_fixes) if (f.problem) issues++;
    Log(log, L"Scan complete: %d check(s), %d issue(s). Firmware: %s.",
        (int)g_fixes.size(), issues, IsEFI() ? L"UEFI" : L"BIOS/CSM");
    wchar_t n[96]; _snwprintf(n, 95, L"Scan: %d issue(s) found", issues);
    SetStatus(n);
}
static void FixAll(HWND log) {
    HWND list = GetDlgItem(g_hMain, IDC_FIX_LIST);
    bool any = false;
    for (int i = 0; i < (int)g_fixes.size(); i++) {
        if (!ListView_GetCheckState(list, i) || g_fixes[i].cmd.empty()) continue;
        any = true;
    }
    if (!any) { MessageBoxW(g_hMain, L"Check at least one fixable item in the list first.", L"StarBoot", MB_ICONWARNING); return; }
    if (MessageBoxW(g_hMain,
            L"Run the selected boot repairs?\nThis modifies boot configuration on this system.",
            L"StarBoot", MB_YESNO | MB_ICONWARNING) != IDYES) return;
    if (SendMessageW(GetDlgItem(g_hMain, IDC_FIX_BKUP_CHK), BM_GETCHECK, 0, 0) == BST_CHECKED) {
        wchar_t cmd[600]; _snwprintf(cmd, 599, L"bcdedit.exe /export C:\\Boot\\BCD.StarBoot.bak");
        Log(log, L"Backing up BCD to C:\\Boot\\BCD.StarBoot.bak");
        RunCapture(log, cmd, L"BACKUP");
    }
    for (int i = 0; i < (int)g_fixes.size(); i++) {
        if (!ListView_GetCheckState(list, i) || g_fixes[i].cmd.empty()) continue;
        Log(log, L"Running fix: %s", g_fixes[i].name.c_str());
        RunCapture(log, g_fixes[i].cmd.c_str(), L"FIX");
    }
    Log(log, L"All selected repairs finished. Reboot to test.");
    SetStatus(L"Repairs finished — reboot to test");
}

// ================= UI CREATION & DRAWING =================
static void MakeFonts() {
    g_fTitle  = CreateFontW(34, 0, 0, 0, FW_SEMIBOLD, 0,0,0, DEFAULT_CHARSET, 0,0, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_fUi     = CreateFontW(17, 0, 0, 0, FW_NORMAL, 0,0,0, DEFAULT_CHARSET, 0,0, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_fUiBold = CreateFontW(17, 0, 0, 0, FW_SEMIBOLD, 0,0,0, DEFAULT_CHARSET, 0,0, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_fMono   = CreateFontW(16, 0, 0, 0, FW_NORMAL, 0,0,0, DEFAULT_CHARSET, 0,0, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    g_brCanvas = CreateSolidBrush(CLR_CANVAS_BG);
    g_brCard   = CreateSolidBrush(CLR_CARD_BG);
    g_brInput  = CreateSolidBrush(CLR_INPUT_BG);
}
static HWND MkWnd(int tab, const wchar_t* cls, const wchar_t* text, DWORD style,
                   int x, int y, int w, int hh, HMENU id, DWORD exStyle = 0) {
    HWND h = CreateWindowExW(exStyle, cls, text, style | WS_CHILD | WS_VISIBLE,
                             x, y, w, hh, g_hMain, id, g_hInst, NULL);
    if (h) {
        if (wcscmp(cls, L"BUTTON") == 0 || wcscmp(cls, L"EDIT") == 0 || wcscmp(cls, L"STATIC") == 0)
            SendMessageW(h, WM_SETFONT, (WPARAM)g_fUi, TRUE);
        AddCtl(tab, h);
    }
    return h;
}
static void MkList(int tab, int id, int x, int y, int w, int h, bool checkboxes = false) {
    HWND lv = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT |
                             LVS_SHOWSELALWAYS | (checkboxes ? LVS_EX_CHECKBOXES : 0),
                             x, y, w, h, g_hMain, (HMENU)(INT_PTR)id, g_hInst, NULL);
    ListView_SetExtendedListViewStyle(lv, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | (checkboxes ? LVS_EX_CHECKBOXES : 0));
    AddCtl(tab, lv);
}
static void AddCol(HWND lv, const wchar_t* txt, int w, int i) {
    LVCOLUMNW c; ZeroMemory(&c, sizeof(c));
    c.mask = LVCF_TEXT | LVCF_WIDTH; c.pszText = (LPWSTR)txt; c.cx = w;
    SendMessageW(lv, LVM_INSERTCOLUMNW, i, (LPARAM)&c);
}
static void CreateAdvancedBootControls();
static void CreateFileManagerControls();
static void CreateGuidedRecovery();
static void CreateAllControls() {
    // ---- nav buttons (ownerdraw) ----
    for (int i = 0; i < kNumTabs; i++) {
        HWND b = CreateWindowExW(0, L"BUTTON", kTabNames[i],
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                 24 + ((i + 1) % kNumTabs) * (kNavW + kNavGap), kNavTop, kNavW, kNavH, g_hMain,
                                 (HMENU)(INT_PTR)(IDC_NAV_BASE + i), g_hInst, NULL);
        SendMessageW(b, WM_SETFONT, (WPARAM)g_fUiBold, TRUE);
    }
    // ================= TAB 0: BOOT IMAGES =================
    int t = 0, y = kHeaderH + 12, L = 24, W = 0;
    RECT rc; GetClientRect(g_hMain, &rc); W = rc.right;
    MkWnd(t, L"STATIC", L"1. Choose a boot image (.wim / .esd / .iso / .vhd / .vhdx)", SS_LEFT, L, y, 460, 20, NULL); y += 24;
    MkWnd(t, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, L, y, W - L - 220, kRowH, (HMENU)IDC_IMG_PATH_EDIT, WS_EX_CLIENTEDGE);
    MkWnd(t, L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, W - 208, y - 2, 92, kBtnH, (HMENU)IDC_IMG_BROWSE_BTN);
    MkWnd(t, L"BUTTON", L"Show info", BS_PUSHBUTTON | WS_TABSTOP, W - 108, y - 2, 84, kBtnH, (HMENU)IDC_IMG_INFO_BTN);
    y += 52;
    MkWnd(t, L"STATIC", L"2. Apply the image to a folder (restores image index 1)", SS_LEFT, L, y, 460, 20, NULL); y += 24;
    MkWnd(t, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, L, y, W - L - 220, kRowH, (HMENU)IDC_IMG_APPLY_EDIT, WS_EX_CLIENTEDGE);
    MkWnd(t, L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, W - 208, y - 2, 92, kBtnH, (HMENU)IDC_IMG_APPLY_BROWSE);
    MkWnd(t, L"BUTTON", L"Apply image", BS_PUSHBUTTON | WS_TABSTOP, W - 108, y - 2, 84, kBtnH, (HMENU)IDC_IMG_APPLY_BTN);
    y += 52;
    MkWnd(t, L"STATIC", L"3. Or capture a folder into a new image", SS_LEFT, L, y, 460, 20, NULL); y += 24;
    MkWnd(t, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, L, y, W - L - 220, kRowH, (HMENU)IDC_IMG_CAP_DIR_EDIT, WS_EX_CLIENTEDGE);
    MkWnd(t, L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, W - 208, y - 2, 92, kBtnH, (HMENU)IDC_IMG_CAP_BROWSE);
    y += 44;
    MkWnd(t, L"STATIC", L"Image name:", SS_LEFT, L, y + 6, 90, 20, NULL);
    MkWnd(t, L"EDIT", L"StarBoot capture", WS_TABSTOP | ES_AUTOHSCROLL, L + 96, y, 240, kRowH, (HMENU)IDC_IMG_CAP_NAME_EDIT, WS_EX_CLIENTEDGE);
    MkWnd(t, L"BUTTON", L"Capture image", BS_PUSHBUTTON | WS_TABSTOP, L + 348, y - 4, 110, kBtnH, (HMENU)IDC_IMG_CAP_BTN);
    y += 56;
    MkWnd(t, L"STATIC", L"Images found in the image folder (double-click to use one):", SS_LEFT, L, y, 460, 20, NULL); y += 24;
    MkList(t, IDC_IMG_LIST, L, y, W - 2 * L, 150);
    { HWND lv = GetDlgItem(g_hMain, IDC_IMG_LIST);
      AddCol(lv, L"File", 260, 0); AddCol(lv, L"Size", 90, 1); AddCol(lv, L"Type", 60, 2); AddCol(lv, L"Path", 380, 3); }
    MkWnd(t, L"BUTTON", L"Refresh list", BS_PUSHBUTTON | WS_TABSTOP, L, y + 156, 120, kBtnH, (HMENU)IDC_IMG_REFRESH_BTN);
    y += 200;
    MkWnd(t, L"EDIT", L"", WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, L, y, W - 2 * L, 170, (HMENU)IDC_IMG_LOG, WS_EX_CLIENTEDGE);
    SendMessageW(GetDlgItem(g_hMain, IDC_IMG_LOG), WM_SETFONT, (WPARAM)g_fMono, TRUE);

    // ================= TAB 2: BOOT FIXER =================
    t = 2; y = kHeaderH + 12;
    MkWnd(t, L"BUTTON", L"1. Scan system", BS_PUSHBUTTON | WS_TABSTOP, L, y, 140, kBtnH, (HMENU)IDC_FIX_SCAN_BTN);
    MkWnd(t, L"BUTTON", L"2. Repair selected", BS_PUSHBUTTON | WS_TABSTOP, L + 152, y, 160, kBtnH, (HMENU)IDC_FIX_ALL_BTN);
    MkWnd(t, L"BUTTON", L"Backup BCD before repairing", BS_AUTOCHECKBOX | WS_TABSTOP, L + 330, y + 6, 210, 26, (HMENU)IDC_FIX_BKUP_CHK);
    SendMessageW(GetDlgItem(g_hMain, IDC_FIX_BKUP_CHK), BM_SETCHECK, BST_CHECKED, 0);
    MkWnd(t, L"BUTTON", L"Install Clover EFI", BS_PUSHBUTTON | WS_TABSTOP, L + 552, y, 154, kBtnH, (HMENU)IDC_CLOVER_INSTALL);
    MkWnd(t, L"BUTTON", L"Restore Clover Backup", BS_PUSHBUTTON | WS_TABSTOP, L + 714, y, 172, kBtnH, (HMENU)IDC_CLOVER_RESTORE);
    MkWnd(t, L"BUTTON", L"Use Windows Boot Manager", BS_PUSHBUTTON | WS_TABSTOP, L + 894, y, 204, kBtnH, (HMENU)IDC_WINDOWS_BOOT_FIRST);
    y += 56;
    MkList(t, IDC_FIX_LIST, L, y, W - 2 * L, 160, true);
    { HWND lv = GetDlgItem(g_hMain, IDC_FIX_LIST);
      AddCol(lv, L"Check", 300, 0); AddCol(lv, L"Details", 420, 1); AddCol(lv, L"Status", 90, 2); }
    y += 172;
    // ---- bootrec group ----
    MkWnd(t, L"STATIC", L"Advanced: bootrec.exe repairs (for BIOS/MBR systems; run from WinRE or PE)", SS_LEFT, L, y, 640, 20, NULL); y += 26;
    MkWnd(t, L"BUTTON", L"/fixmbr  (repair MBR)", BS_AUTOCHECKBOX | WS_TABSTOP, L, y, 170, 26, (HMENU)IDC_BR_FIXMBR_CHK);
    MkWnd(t, L"BUTTON", L"/fixboot  (boot sector)", BS_AUTOCHECKBOX | WS_TABSTOP, L + 178, y, 190, 26, (HMENU)IDC_BR_FIXBOOT_CHK);
    MkWnd(t, L"BUTTON", L"/scanos  (find installs)", BS_AUTOCHECKBOX | WS_TABSTOP, L + 376, y, 190, 26, (HMENU)IDC_BR_SCANOS_CHK);
    MkWnd(t, L"BUTTON", L"/rebuildbcd  (rebuild BCD)", BS_AUTOCHECKBOX | WS_TABSTOP, L + 574, y, 200, 26, (HMENU)IDC_BR_REBUILD_CHK);
    y += 34;
    MkWnd(t, L"BUTTON", L"Select all", BS_PUSHBUTTON | WS_TABSTOP, L, y, 100, kBtnH, (HMENU)IDC_BR_ALL_BTN);
    MkWnd(t, L"BUTTON", L"Run bootrec", BS_PUSHBUTTON | WS_TABSTOP, L + 112, y, 130, kBtnH, (HMENU)IDC_BR_RUN_BTN);
    MkWnd(t, L"BUTTON", L"Open BCD Store", BS_PUSHBUTTON | WS_TABSTOP, L + 250, y, 160, kBtnH, (HMENU)IDC_7B_STORE);
    MkWnd(t, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, L + 418, y + 5, 96, 27, (HMENU)IDC_7B_GUID, WS_EX_CLIENTEDGE);
    SendMessageW(GetDlgItem(g_hMain, IDC_7B_GUID), EM_SETCUEBANNER, FALSE, (LPARAM)L"Loader GUID");
    MkWnd(t, L"BUTTON", L"Create Test Entry", BS_PUSHBUTTON | WS_TABSTOP, L + 522, y, 131, kBtnH, (HMENU)IDC_7B_CREATE);
    MkWnd(t, L"BUTTON", L"Remove Test Entry", BS_PUSHBUTTON | WS_TABSTOP, L + 661, y, 133, kBtnH, (HMENU)IDC_7B_UNDO);
    MkWnd(t, L"BUTTON", L"0x7B Auto Test Mode", BS_PUSHBUTTON | WS_TABSTOP, L + 802, y, 166, kBtnH, (HMENU)IDC_7B_AUTO);
    y += 52;
    MkWnd(t, L"EDIT", L"", WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, L, y, W - 2 * L, 148, (HMENU)IDC_FIX_LOG, WS_EX_CLIENTEDGE);
    SendMessageW(GetDlgItem(g_hMain, IDC_FIX_LOG), WM_SETFONT, (WPARAM)g_fMono, TRUE);

    CreateAdvancedBootControls();
    CreateFileManagerControls();
    CreateGuidedRecovery();
    // status bar
    g_hStatus = CreateWindowExW(0, STATUSCLASSNAMEW, L"Ready", WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
                                0, 0, 0, 0, g_hMain, (HMENU)IDC_STATUSBAR, g_hInst, NULL);
    SendMessageW(g_hStatus, WM_SETFONT, (WPARAM)g_fUi, TRUE);

    // defaults
    wchar_t wd[MAX_PATH]; GetCurrentDirectoryW(MAX_PATH, wd);
    SetDlgItemTextW(g_hMain, IDC_IMG_PATH_EDIT, (std::wstring(wd) + L"\\boot.wim").c_str());

    SetActiveTab(4);
}

// ================= MESSAGE HANDLING =================
static void PaintHeader(HWND hWnd, HDC hdc) {
    RECT rc; GetClientRect(hWnd, &rc);
    RECT hdr = {0, 0, rc.right, kHeaderH};
    FillRect(hdc, &hdr, g_brCanvas);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, CLR_TEXT_PRIMARY);
    SelectObject(hdc, g_fTitle);
    TextOutW(hdc, 24, 8, L"StarBoot", 8);
    SelectObject(hdc, g_fUi);
    SetTextColor(hdc, CLR_TEXT_MUTED);
    const wchar_t* subtitle = L"Boot images  ·  Files  ·  Boot repair";
    TextOutW(hdc, 24 + 150, 20, subtitle, lstrlenW(subtitle));
    // admin pill
    bool adm = IsAdmin_();
    RECT pill = {rc.right - 150, 14, rc.right - 24, 42};
    HBRUSH b = CreateSolidBrush(adm ? RGB(220,252,231) : RGB(254,226,226));
    HBRUSH old = (HBRUSH)SelectObject(hdc, b);
    HRGN rgn = CreateRoundRectRgn(pill.left, pill.top, pill.right, pill.bottom, 14, 14);
    FillRgn(hdc, rgn, b);
    SelectObject(hdc, old);
    SetTextColor(hdc, adm ? CLR_GOOD : CLR_BAD);
    const wchar_t* txt = adm ? L"ADMIN" : L"USER";
    TextOutW(hdc, pill.left + 34, pill.top + 6, txt, lstrlenW(txt));
    // separator
    HPEN pen = CreatePen(PS_SOLID, 1, CLR_CARD_BORDER);
    SelectObject(hdc, pen);
    MoveToEx(hdc, 0, kHeaderH - 1, NULL); LineTo(hdc, rc.right, kHeaderH - 1);
    DeleteObject(pen);
}
static void DrawNavBtn(LPDRAWITEMSTRUCT d) {
    int idx = (int)(INT_PTR)d->CtlID - IDC_NAV_BASE;
    bool active = (idx == g_curTab);
    bool hover = (d->itemState & ODS_HOTLIGHT) != 0;
    COLORREF bg = active ? CLR_ACCENT : (hover ? CLR_BTN_BG : CLR_CANVAS_BG);
    HBRUSH b = CreateSolidBrush(bg);
    FillRect(d->hDC, &d->rcItem, b);
    DeleteObject(b);
    if (!active) {
        HPEN pen = CreatePen(PS_SOLID, 1, CLR_BTN_BORDER);
        SelectObject(d->hDC, pen);
        Rectangle(d->hDC, d->rcItem.left, d->rcItem.top, d->rcItem.right, d->rcItem.bottom);
        DeleteObject(pen);
    }
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, active ? RGB(255,255,255) : CLR_TEXT_BODY);
    SelectObject(d->hDC, g_fUiBold);
    RECT rc = d->rcItem;
    DrawTextW(d->hDC, kTabNames[idx], -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (d->itemState & ODS_FOCUS) { RECT f = d->rcItem; InflateRect(&f, -3, -3); DrawFocusRect(d->hDC, &f); }
}
static void DrawActionBtn(LPDRAWITEMSTRUCT d) {
    bool primary = (d->CtlID == IDC_IMG_APPLY_BTN || d->CtlID == IDC_IMG_CAP_BTN ||
                    d->CtlID == IDC_FIX_SCAN_BTN || d->CtlID == IDC_FIX_ALL_BTN);
    bool pressed = (d->itemState & ODS_SELECTED);
    bool hot = (d->itemState & ODS_HOTLIGHT);
    COLORREF bg = primary ? (pressed ? CLR_ACCENT_PRESSED : hot ? CLR_ACCENT_HOVER : CLR_ACCENT)
                           : (pressed ? CLR_CARD_BORDER : hot ? CLR_BTN_BORDER : CLR_BTN_BG);
    HBRUSH b = CreateSolidBrush(bg);
    FillRect(d->hDC, &d->rcItem, b);
    DeleteObject(b);
    if (!primary) {
        HPEN pen = CreatePen(PS_SOLID, 1, CLR_BTN_BORDER);
        SelectObject(d->hDC, pen);
        Rectangle(d->hDC, d->rcItem.left, d->rcItem.top, d->rcItem.right, d->rcItem.bottom);
        DeleteObject(pen);
    }
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, primary ? RGB(255,255,255) : CLR_TEXT_PRIMARY);
    SelectObject(d->hDC, g_fUi);
    wchar_t txt[128]; GetWindowTextW(d->hwndItem, txt, 128);
    RECT rc = d->rcItem;
    DrawTextW(d->hDC, txt, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (d->itemState & ODS_FOCUS) { RECT f = d->rcItem; InflateRect(&f, -3, -3); DrawFocusRect(d->hDC, &f); }
}
static LRESULT HandleListDraw(LPARAM lParam) {
    NMLVCUSTOMDRAW* cd = (NMLVCUSTOMDRAW*)lParam;
    switch (cd->nmcd.dwDrawStage) {
    case CDDS_PREPAINT: return CDRF_NOTIFYITEMDRAW;
    case CDDS_ITEMPREPAINT: {
        int item = (int)cd->nmcd.dwItemSpec;
        cd->clrTextBk = (item % 2) ? CLR_ROW_ALT : CLR_CARD_BG;
        cd->clrText = CLR_TEXT_BODY;
        // Boot Fixer status colour
        if (cd->nmcd.hdr.idFrom == IDC_FIX_LIST && item < (int)g_fixes.size() && g_fixes[item].problem)
            cd->clrText = CLR_WARN;
        return CDRF_NEWFONT;
    }
    }
    return CDRF_DODEFAULT;
}
static void BrowseFile(HWND owner, const wchar_t* filter, wchar_t* buf, int len) {
    OPENFILENAMEW ofn; ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn); ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter; ofn.lpstrFile = buf; ofn.nMaxFile = len;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) { /* buf filled */ }
}
static void BrowseFolder(HWND owner, wchar_t* buf, int len) {
    // minimal SHBrowseForFolder
    BROWSEINFOW bi; ZeroMemory(&bi, sizeof(bi));
    bi.hwndOwner = owner; bi.lpszTitle = L"Choose a folder";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (pidl) {
        SHGetPathFromIDListW(pidl, buf);
        CoTaskMemFree(pidl);
    }
}
static std::wstring g_testBcdStore;
static const wchar_t kTestEntryName[] = L"StarBoot 0x7B Test Mode";

static bool IsLoaderGuid(const std::wstring& value) {
    if (value.size() != 38 || value.front() != L'{' || value.back() != L'}') return false;
    for (size_t i = 1; i < 37; ++i) {
        if (i == 9 || i == 14 || i == 19 || i == 24) {
            if (value[i] != L'-') return false;
        } else if (!wcschr(L"0123456789abcdefABCDEF", value[i])) {
            return false;
        }
    }
    return true;
}

static bool RunBcd(HWND log, const std::wstring& args, const wchar_t* tag,
                   std::wstring* output = nullptr) {
    wchar_t systemDir[MAX_PATH];
    UINT length = GetSystemDirectoryW(systemDir, MAX_PATH);
    if (!length || length >= MAX_PATH) return false;
    const std::wstring cmd = std::wstring(L"\"") + systemDir + L"\\bcdedit.exe\" " + args;
    return RunCapture(log, cmd.c_str(), tag, output);
}

static bool RunTestBcd(HWND log, const std::wstring& args, std::wstring* output = nullptr) {
    return RunBcd(log, L"/store \"" + g_testBcdStore + L"\" " + args, L"0x7B BCD", output);
}

struct BcdLoader {
    std::wstring guid, description, device, osDevice, systemRoot;
};

static std::vector<BcdLoader> ParseBcdLoaders(const std::wstring& output) {
    std::vector<BcdLoader> loaders;
    size_t start = 0;
    while (start < output.size()) {
        const size_t end = output.find_first_of(L"\r\n", start);
        const std::wstring line = output.substr(start, end == std::wstring::npos ? end : end - start);
        const size_t separator = line.find_first_of(L" \t");
        const size_t valueStart = line.find_first_not_of(L" \t", separator);
        if (valueStart != std::wstring::npos) {
            const std::wstring key = line.substr(0, separator);
            const std::wstring value = line.substr(valueStart);
            if (key == L"identifier" && IsLoaderGuid(value)) loaders.push_back({value});
            else if (!loaders.empty()) {
                BcdLoader& loader = loaders.back();
                if (key == L"description") loader.description = value;
                if (key == L"device") loader.device = value;
                if (key == L"osdevice") loader.osDevice = value;
                if (key == L"systemroot") loader.systemRoot = value;
            }
        }
        if (end == std::wstring::npos) break;
        start = output.find_first_not_of(L"\r\n", end);
    }
    return loaders;
}

static bool IsAccessibleWindowsLoader(const BcdLoader& loader) {
    if (_wcsicmp(loader.device.c_str(), loader.osDevice.c_str()) != 0 ||
        loader.osDevice.size() != 12 || loader.osDevice.compare(0, 10, L"partition=") != 0 ||
        loader.osDevice.back() != L':' || _wcsicmp(loader.systemRoot.c_str(), L"\\Windows") != 0)
        return false;
    wchar_t hostWindows[MAX_PATH] = {};
    HKEY miniNt;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\MiniNT",
                      0, KEY_QUERY_VALUE, &miniNt) == ERROR_SUCCESS) {
        RegCloseKey(miniNt);
        GetWindowsDirectoryW(hostWindows, MAX_PATH);
    }
    const std::wstring windows = loader.osDevice.substr(10) + loader.systemRoot;
    if (_wcsicmp(windows.c_str(), hostWindows) == 0) return false;
    const std::wstring hive = windows + L"\\System32\\config\\SYSTEM";
    const DWORD attributes = GetFileAttributesW(hive.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

static std::vector<std::wstring> FindBcdStores() {
    std::vector<std::wstring> stores;
    wchar_t volume[MAX_PATH];
    HANDLE search = FindFirstVolumeW(volume, MAX_PATH);
    if (search == INVALID_HANDLE_VALUE) return stores;
    do {
        for (const wchar_t* relative : {L"EFI\\Microsoft\\Boot\\BCD", L"Boot\\BCD"}) {
            const std::wstring path = std::wstring(volume) + relative;
            const DWORD attributes = GetFileAttributesW(path.c_str());
            if (attributes != INVALID_FILE_ATTRIBUTES &&
                !(attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
                stores.push_back(path);
        }
    } while (FindNextVolumeW(search, volume, MAX_PATH));
    FindVolumeClose(search);
    return stores;
}

static void OpenTestBcd(HWND log) {
    wchar_t path[1024] = {};
    BrowseFile(g_hMain, L"BCD store (BCD)\0BCD\0All files (*.*)\0*.*\0", path, 1024);
    if (!path[0]) return;
    g_testBcdStore.clear();
    SetDlgItemTextW(g_hMain, IDC_7B_GUID, L"");
    if (PathIsRelativeW(path) || PathIsUNCW(path)) {
        Log(log, L"Select a local BCD store on a mounted system partition.");
        return;
    }
    g_testBcdStore = path;
    Log(log, L"Selected BCD store: %s", path);
    if (!RunTestBcd(log, L"/enum OSLOADER /v")) {
        g_testBcdStore.clear();
        return;
    }
    Log(log, L"Paste the loader GUID from the log. Check its device and osdevice first.");
    Log(log, L"Use Test Mode for a test-signed storage driver. Use a compatible signed replacement for an unsigned driver.");
}

static bool BackupTestBcd(HWND log) {
    GUID id;
    wchar_t suffix[40];
    if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, suffix, 40)) return false;
    const std::wstring backup = g_testBcdStore + L".starboot-" + suffix + L".bak";
    if (!CopyFileW(g_testBcdStore.c_str(), backup.c_str(), TRUE)) {
        Log(log, L"BCD backup failed (error %lu). Changes cancelled.", GetLastError());
        return false;
    }
    Log(log, L"BCD backup: %s", backup.c_str());
    return true;
}

static void ChangeTestEntry(HWND log, bool remove) {
    const std::wstring guid = GetCtlText(GetDlgItem(g_hMain, IDC_7B_GUID));
    if (!IsAdmin_() || g_testBcdStore.empty() || !IsLoaderGuid(guid)) {
        Log(log, L"Run elevated, open a BCD store and paste a full loader GUID from the log.");
        return;
    }
    std::wstring entries;
    if (!RunTestBcd(log, L"/enum OSLOADER /v", &entries)) return;
    if (std::search(entries.begin(), entries.end(), guid.begin(), guid.end(),
                    [](wchar_t a, wchar_t b) { return towlower(a) == towlower(b); }) == entries.end()) {
        Log(log, L"The GUID was not found among the selected store's Windows loaders.");
        return;
    }
    std::wstring entry;
    if (!RunTestBcd(log, L"/enum " + guid + L" /v", &entry)) return;
    const bool isTestEntry = entry.find(std::wstring(kTestEntryName) + L"\r") != std::wstring::npos ||
                             entry.find(std::wstring(kTestEntryName) + L"\n") != std::wstring::npos;
    if (remove != isTestEntry) {
        Log(log, remove ? L"Select a StarBoot 0x7B Test Mode entry to remove."
                        : L"Select the original Windows entry to create a test copy.");
        return;
    }
    const std::wstring prompt = (remove ? L"Remove the selected StarBoot test entry?\n\n"
                                        : L"Create a separate Test Mode entry for a test-signed driver?\n"
                                          L"Secure Boot may block the setting. Have your BitLocker recovery key available.\n\n")
                                + g_testBcdStore + L"\n" + guid;
    if (MessageBoxW(g_hMain, prompt.c_str(), L"0x7B Test Mode",
                    MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES || !BackupTestBcd(log)) return;
    if (remove) {
        if (RunTestBcd(log, L"/delete " + guid)) SetDlgItemTextW(g_hMain, IDC_7B_GUID, L"");
        return;
    }
    std::wstring result;
    if (!RunTestBcd(log, L"/copy " + guid + L" /d \"" + kTestEntryName + L"\"", &result)) return;
    const size_t start = result.find(L'{');
    const std::wstring clone = start == std::wstring::npos ? L"" : result.substr(start, 38);
    if (!IsLoaderGuid(clone) || _wcsicmp(clone.c_str(), guid.c_str()) == 0) {
        Log(log, L"Could not identify the new entry. Reopen the store and inspect the loader list.");
        return;
    }
    SetDlgItemTextW(g_hMain, IDC_7B_GUID, clone.c_str());
    if (!RunTestBcd(log, L"/set " + clone + L" testsigning on") ||
        !RunTestBcd(log, L"/displayorder " + clone + L" /addlast")) {
        if (RunTestBcd(log, L"/delete " + clone)) SetDlgItemTextW(g_hMain, IDC_7B_GUID, guid.c_str());
        else Log(log, L"Cleanup failed. Retry Remove Test Entry with the displayed GUID.");
        return;
    }
    if (RunTestBcd(log, L"/enum " + clone + L" /v")) {
        Log(log, L"Select '%s' in the boot menu. Remove it here after testing.", kTestEntryName);
    }
}

static void AutoCreateTestEntry(HWND log) {
    if (!IsAdmin_()) {
        Log(log, L"Run StarBoot as administrator to prepare a Test Mode entry.");
        return;
    }
    const auto stores = FindBcdStores();
    if (stores.size() != 1) {
        Log(log, L"Found %zu BCD stores. Use Open BCD Store to select the intended store manually.", stores.size());
        for (const auto& store : stores) Log(log, L"Found BCD store: %s", store.c_str());
        return;
    }
    const std::wstring previousStore = g_testBcdStore;
    g_testBcdStore = stores.front();
    std::wstring entries;
    std::vector<BcdLoader> candidates;
    std::vector<BcdLoader> testEntries;
    if (RunTestBcd(log, L"/enum OSLOADER /v", &entries)) {
        for (const auto& loader : ParseBcdLoaders(entries)) {
            if (!IsAccessibleWindowsLoader(loader)) continue;
            if (loader.description == kTestEntryName) testEntries.push_back(loader);
            else candidates.push_back(loader);
        }
    }
    if (candidates.size() != 1) {
        g_testBcdStore = previousStore;
        Log(log, L"Could not identify one Windows loader. Use Open BCD Store and select its GUID manually.");
        return;
    }
    const auto& loader = candidates.front();
    Log(log, L"Automatic selection: %s on %s", loader.description.c_str(), loader.osDevice.c_str());
    for (const auto& testEntry : testEntries) {
        if (_wcsicmp(testEntry.osDevice.c_str(), loader.osDevice.c_str()) != 0) continue;
        SetDlgItemTextW(g_hMain, IDC_7B_GUID, testEntry.guid.c_str());
        Log(log, L"A Test Mode entry already exists for this volume. Its GUID is selected for removal.");
        return;
    }
    SetDlgItemTextW(g_hMain, IDC_7B_GUID, loader.guid.c_str());
    ChangeTestEntry(log, false);
}

static bool IsMountedEsp(const std::wstring& root) {
    const bool driveLetter = root.size() == 3 && root[1] == L':' && root[2] == L'\\';
    const bool volumeGuid = root.compare(0, 10, L"\\\\?\\Volume") == 0 &&
                            root.back() == L'\\' && IsLoaderGuid(root.substr(10, root.size() - 11));
    if (!driveLetter && !volumeGuid) return false;
    wchar_t filesystem[32];
    if (!GetVolumeInformationW(root.c_str(), nullptr, 0, nullptr, nullptr, nullptr, filesystem, 32) ||
        _wcsicmp(filesystem, L"FAT32") != 0) return false;

    const std::wstring volume = driveLetter ? L"\\\\.\\" + root.substr(0, 2)
                                            : root.substr(0, root.size() - 1);
    HANDLE handle = CreateFileW(volume.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;
    PARTITION_INFORMATION_EX partition = {};
    DWORD returned = 0;
    BOOL ok = DeviceIoControl(handle, IOCTL_DISK_GET_PARTITION_INFO_EX, nullptr, 0,
                              &partition, sizeof(partition), &returned, nullptr);
    CloseHandle(handle);
    if (!ok || returned < sizeof(partition)) return false;
    const GUID esp = {0xc12a7328, 0xf81f, 0x11d2, {0xba, 0x4b, 0x00, 0xa0, 0xc9, 0x3e, 0xc9, 0x3b}};
    return (partition.PartitionStyle == PARTITION_STYLE_GPT && IsEqualGUID(partition.Gpt.PartitionType, esp)) ||
           (partition.PartitionStyle == PARTITION_STYLE_MBR && partition.Mbr.PartitionType == 0xef);
}

static std::wstring SelectCloverEsp(HWND log, bool restore) {
    std::vector<std::wstring> matches;
    wchar_t volume[MAX_PATH];
    HANDLE search = FindFirstVolumeW(volume, MAX_PATH);
    if (search != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring root = volume;
            if (IsMountedEsp(root) &&
                (!restore || DirExistsW((root + L"EFI\\StarBoot-Clover-Backup").c_str())))
                matches.push_back(root);
        } while (FindNextVolumeW(search, volume, MAX_PATH));
        const DWORD result = GetLastError();
        FindVolumeClose(search);
        if (result == ERROR_NO_MORE_FILES && matches.size() == 1) return matches.front();
    }
    Log(log, L"Could not select a unique EFI partition automatically. Choose a mounted EFI drive root.");
    wchar_t folder[MAX_PATH] = {};
    BrowseFolder(g_hMain, folder, MAX_PATH);
    if (!folder[0]) return L"";
    wchar_t canonical[MAX_PATH];
    if (IsMountedEsp(folder) && GetVolumeNameForVolumeMountPointW(folder, canonical, MAX_PATH))
        return canonical;
    Log(log, L"Select the drive root of a mounted FAT32 EFI System Partition, such as S:\\.");
    return L"";
}

static bool CopyCloverTree(const std::wstring& source, const std::wstring& destination) {
    const DWORD attributes = GetFileAttributesW(source.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
        return false;
    if (!(attributes & FILE_ATTRIBUTE_DIRECTORY))
        return CopyFileW(source.c_str(), destination.c_str(), TRUE) != FALSE;
    if (!CreateDirectoryW(destination.c_str(), nullptr)) return false;

    WIN32_FIND_DATAW data;
    HANDLE search = FindFirstFileW((source + L"\\*").c_str(), &data);
    if (search == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
    bool copied = true;
    do {
        const std::wstring name = data.cFileName;
        if (name == L"." || name == L"..") continue;
        copied = CopyCloverTree(source + L"\\" + name, destination + L"\\" + name);
    } while (copied && FindNextFileW(search, &data));
    const bool finished = copied && GetLastError() == ERROR_NO_MORE_FILES;
    FindClose(search);
    return finished;
}

static bool IsPlainDirectory(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) &&
           !(attributes & FILE_ATTRIBUTE_REPARSE_POINT);
}

static bool MoveCloverDirectory(const std::wstring& from, const std::wstring& to) {
    for (int attempt = 0; attempt < 8; ++attempt) {
        if (MoveFileW(from.c_str(), to.c_str())) return true;
        const DWORD error = GetLastError();
        if ((error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED) ||
            FileExistsW(to.c_str()) || attempt == 7) {
            SetLastError(error);
            return false;
        }
        Sleep(250);
    }
    return false;
}

static void UpdateCloverFiles(HWND log, const std::wstring& efi, const std::wstring& source,
                              bool restore) {
    const std::wstring destination = efi + L"\\CLOVER";
    const std::wstring backup = efi + L"\\StarBoot-Clover-Backup";
    const bool hasClover = FileExistsW(destination.c_str());
    if (hasClover && !IsPlainDirectory(destination)) {
        Log(log, L"Clover path is not a regular directory: %s", destination.c_str());
        return;
    }
    if (restore && !IsPlainDirectory(backup)) {
        Log(log, L"No Clover backup found at %s.", backup.c_str());
        return;
    }
    if (!restore && FileExistsW(backup.c_str())) {
        Log(log, L"A previous Clover backup is still at %s. Restore it or archive it before installing again.", backup.c_str());
        return;
    }

    GUID transaction;
    wchar_t suffix[40];
    if (FAILED(CoCreateGuid(&transaction)) || !StringFromGUID2(transaction, suffix, 40)) return;
    const std::wstring staging = efi + L"\\StarBoot-Clover-Staging-" + suffix;
    const std::wstring saved = restore ? efi + L"\\StarBoot-Clover-Replaced-" + suffix : backup;
    if (!restore && (!CopyCloverTree(source, staging) ||
                    !FileExistsW((staging + L"\\CLOVERX64.efi").c_str()))) {
        Log(log, L"Clover copy failed. Check for partial files at %s.", staging.c_str());
        return;
    }
    if (hasClover && !MoveCloverDirectory(destination, saved)) {
        Log(log, L"Could not preserve the current Clover directory (error %lu).", GetLastError());
        return;
    }
    const std::wstring& incoming = restore ? backup : staging;
    if (!MoveCloverDirectory(incoming, destination)) {
        const DWORD error = GetLastError();
        if (hasClover && !MoveCloverDirectory(saved, destination))
            Log(log, L"Could not roll back the directory move. The previous files are at %s.", saved.c_str());
        Log(log, L"Could not activate Clover from %s (error %lu).", incoming.c_str(), error);
        return;
    }
    if (hasClover) Log(log, L"Previous Clover files preserved at %s.", saved.c_str());
    Log(log, restore ? L"Clover backup restored to %s." : L"Installed Clover r5176 at %s\\CLOVERX64.efi.", destination.c_str());
    SetStatus(restore ? L"Clover backup restored" : L"Clover EFI installed");
}

static void InstallOrRestoreClover(HWND log, bool restore) {
    if (!IsAdmin_()) {
        Log(log, L"Run StarBoot as administrator to install Clover.");
        return;
    }
    wchar_t executable[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
    if (!length || length >= MAX_PATH || !PathRemoveFileSpecW(executable)) return;
    const std::wstring source = std::wstring(executable) + L"\\clover\\CloverV2\\EFI\\CLOVER";
    if (!restore && !FileExistsW((source + L"\\CLOVERX64.efi").c_str())) {
        Log(log, L"Clover r5176 payload missing. Keep the clover folder beside StarBoot.");
        return;
    }

    const std::wstring root = SelectCloverEsp(log, restore);
    if (root.empty()) return;
    const std::wstring efi = root + L"EFI";
    const std::wstring destination = efi + L"\\CLOVER";
    const std::wstring prompt = (restore ? L"Restore the previous Clover files to:\n\n"
                                         : L"Install Clover r5176 for x64 UEFI to:\n\n") + destination +
        (restore ? L"\n\nAny current Clover files will be preserved beside the restored installation."
                 : L"\n\nAny existing Clover installation will be backed up first. Launch Clover via your firmware's Boot from EFI File option.");
    if (MessageBoxW(g_hMain, prompt.c_str(), restore ? L"Restore Clover Backup" : L"Install Clover EFI",
                    MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) return;
    if (!IsMountedEsp(root)) {
        Log(log, L"The selected EFI partition is no longer available.");
        return;
    }
    if (!restore && !CreateDirectoryW(efi.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
        Log(log, L"Could not create %s (error %lu).", efi.c_str(), GetLastError());
        return;
    }
    if (!IsPlainDirectory(efi)) {
        Log(log, L"Could not open the EFI directory at %s.", efi.c_str());
        return;
    }
    const std::wstring lockPath = efi + L"\\StarBoot-Clover.lock";
    HANDLE lock = CreateFileW(lockPath.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, OPEN_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (lock == INVALID_HANDLE_VALUE) {
        Log(log, L"Could not lock the Clover directory for changes (error %lu).", GetLastError());
        return;
    }
    UpdateCloverFiles(log, efi, source, restore);
    CloseHandle(lock);
}

static std::wstring BcdField(const std::wstring& output, const std::wstring& field) {
    size_t start = output.find_first_not_of(L"\r\n");
    while (start != std::wstring::npos) {
        const size_t end = output.find_first_of(L"\r\n", start);
        const std::wstring line = output.substr(start, end == std::wstring::npos ? end : end - start);
        const size_t separator = line.find_first_of(L" \t");
        const size_t value = line.find_first_not_of(L" \t", separator);
        if (value != std::wstring::npos && line.substr(0, separator) == field) return line.substr(value);
        if (end == std::wstring::npos) break;
        start = output.find_first_not_of(L"\r\n", end);
    }
    return L"";
}

static void PreferWindowsBootManager(HWND log) {
    const wchar_t* tag = L"UEFI boot order";
    if (!IsAdmin_() || !IsEFI()) {
        Log(log, L"Run StarBoot as administrator on a UEFI system to change firmware boot order.");
        return;
    }
    std::wstring manager, firmware;
    if (!RunBcd(log, L"/enum {bootmgr}", tag, &manager) ||
        !RunBcd(log, L"/enum {fwbootmgr}", tag, &firmware)) return;
    const std::wstring path = BcdField(manager, L"path");
    const std::wstring device = BcdField(manager, L"device");
    const std::wstring order = BcdField(firmware, L"displayorder");
    if (_wcsicmp(path.c_str(), L"\\EFI\\Microsoft\\Boot\\bootmgfw.efi") != 0 ||
        device.empty() || order.empty()) {
        Log(log, L"Could not verify the standard Windows EFI entry and firmware order.");
        return;
    }
    if (_wcsicmp(order.c_str(), L"{bootmgr}") == 0) {
        Log(log, L"Windows Boot Manager is already first in UEFI boot order.");
        return;
    }
    const std::wstring prompt = L"Move Windows Boot Manager to the top of the UEFI boot order?\n\n" +
        device + L"\n" + path + L"\n\nHave your BitLocker recovery key available if encryption is enabled.";
    if (MessageBoxW(g_hMain, prompt.c_str(), L"Use Windows Boot Manager",
                    MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) return;
    if (!RunBcd(log, L"/set {fwbootmgr} displayorder {bootmgr} /addfirst", tag)) return;
    if (RunBcd(log, L"/enum {fwbootmgr}", tag, &firmware) &&
        _wcsicmp(BcdField(firmware, L"displayorder").c_str(), L"{bootmgr}") == 0)
        SetStatus(L"Windows Boot Manager is first in UEFI boot order");
    else
        Log(log, L"BCDEdit accepted the change. Check the boot order in UEFI settings.");
}

#include "AdvancedBoot.inc"
#include "FileManager.inc"
#include "GuidedRecovery.inc"

static void OnCommand(WPARAM wp, LPARAM lp) {
    int id = LOWORD(wp), code = HIWORD(wp);
    if (AdvancedBootCommand(id, code) || FileManagerCommand(id, code) || GuidedRecoveryCommand(id, code)) return;
    HWND logImg = GetDlgItem(g_hMain, IDC_IMG_LOG);
    HWND logFix = GetDlgItem(g_hMain, IDC_FIX_LOG);
    wchar_t buf[1024];
    switch (id) {
    // nav
    case IDC_NAV_BASE: case IDC_NAV_BASE + 1: case IDC_NAV_BASE + 2: case IDC_NAV_BASE + 3: case IDC_NAV_BASE + 4:
        if (code == BN_CLICKED) {
            SetActiveTab(id - IDC_NAV_BASE);
            if (id == IDC_NAV_BASE + 3 &&
                SendMessageW(BootCtl(IDC_ADV_ACTION), CB_GETCOUNT, 0, 0) == 0) SetBootPage(0);
        }
        break;
    // boot images
    case IDC_IMG_BROWSE_BTN:
        GetDlgItemTextW(g_hMain, IDC_IMG_PATH_EDIT, buf, 1024);
        BrowseFile(g_hMain, L"Boot images (*.wim;*.esd;*.iso;*.vhd;*.vhdx)\0*.wim;*.esd;*.iso;*.vhd;*.vhdx\0All files (*.*)\0*.*\0", buf, 1024);
        SetDlgItemTextW(g_hMain, IDC_IMG_PATH_EDIT, buf);
        break;
    case IDC_IMG_INFO_BTN: ImgDoInfo(logImg); break;
    case IDC_IMG_APPLY_BROWSE:
        BrowseFolder(g_hMain, buf, 1024);
        SetDlgItemTextW(g_hMain, IDC_IMG_APPLY_EDIT, buf);
        break;
    case IDC_IMG_APPLY_BTN: ImgDoApply(logImg); break;
    case IDC_IMG_CAP_BROWSE:
        BrowseFolder(g_hMain, buf, 1024);
        SetDlgItemTextW(g_hMain, IDC_IMG_CAP_DIR_EDIT, buf);
        break;
    case IDC_IMG_CAP_BTN: ImgDoCapture(logImg); break;
    case IDC_IMG_REFRESH_BTN: {
        std::wstring img = GetCtlText(GetDlgItem(g_hMain, IDC_IMG_PATH_EDIT));
        wchar_t dir[MAX_PATH]; wcscpy(dir, L".");
        if (!img.empty()) {
            size_t p = img.find_last_of(L"\\/");
            if (p != std::wstring::npos) { img.copy(dir, p, 0); dir[min(p, MAX_PATH - 1)] = 0; }
        }
        ImgRefreshList(GetDlgItem(g_hMain, IDC_IMG_LIST), dir);
        break; }
    // file manager
    // boot fixer
    case IDC_FIX_SCAN_BTN: FixScan(GetDlgItem(g_hMain, IDC_FIX_LIST), logFix); break;
    case IDC_FIX_ALL_BTN: FixAll(logFix); break;
    case IDC_7B_STORE: OpenTestBcd(logFix); break;
    case IDC_7B_CREATE: ChangeTestEntry(logFix, false); break;
    case IDC_7B_UNDO: ChangeTestEntry(logFix, true); break;
    case IDC_7B_AUTO: AutoCreateTestEntry(logFix); break;
    case IDC_CLOVER_INSTALL: InstallOrRestoreClover(logFix, false); break;
    case IDC_CLOVER_RESTORE: InstallOrRestoreClover(logFix, true); break;
    case IDC_WINDOWS_BOOT_FIRST: PreferWindowsBootManager(logFix); break;
    case IDC_BR_ALL_BTN: {
        // toggle: if any unchecked -> check all, else uncheck all
        int ids[] = { IDC_BR_FIXMBR_CHK, IDC_BR_FIXBOOT_CHK, IDC_BR_SCANOS_CHK, IDC_BR_REBUILD_CHK };
        bool anyOff = false;
        for (int i = 0; i < 4; i++)
            if (SendMessageW(GetDlgItem(g_hMain, ids[i]), BM_GETCHECK, 0, 0) != BST_CHECKED) anyOff = true;
        for (int i = 0; i < 4; i++)
            SendMessageW(GetDlgItem(g_hMain, ids[i]), BM_SETCHECK, anyOff ? BST_CHECKED : BST_UNCHECKED, 0);
        break; }
    case IDC_BR_RUN_BTN: {
        struct { int id; const wchar_t* arg; const wchar_t* label; } ops[] = {
            { IDC_BR_FIXMBR_CHK,  L"/fixmbr",     L"fixmbr (repair MBR — writes a new MBR compatible with Windows)" },
            { IDC_BR_FIXBOOT_CHK, L"/fixboot",    L"fixboot (new boot sector on the system partition)" },
            { IDC_BR_SCANOS_CHK,  L"/scanos",     L"scanos (scan all disks for Windows installations)" },
            { IDC_BR_REBUILD_CHK, L"/rebuildbcd", L"rebuildbcd (rebuild the BCD store — may prompt to add installs)" },
        };
        int sel = 0;
        for (int i = 0; i < 4; i++)
            if (SendMessageW(GetDlgItem(g_hMain, ops[i].id), BM_GETCHECK, 0, 0) == BST_CHECKED) sel++;
        if (!sel) { MessageBoxW(g_hMain, L"Check at least one bootrec option first.", L"StarBoot", MB_ICONWARNING); break; }
        if (!IsAdmin_()) {
            MessageBoxW(g_hMain,
                L"bootrec needs an elevated (Administrator) environment.\n\n"
                L"Restart StarBoot from an elevated command prompt, or run it inside WinRE/PE.",
                L"StarBoot", MB_ICONWARNING);
            break;
        }
        if (MessageBoxW(g_hMain,
                L"Run the selected bootrec repairs?\n\n"
                L"These write to the MBR / boot sector / BCD on this system. "
                L"bootrec is designed for BIOS+MBR systems; on UEFI use the BCD repairs above instead.",
                L"StarBoot", MB_YESNO | MB_ICONWARNING) != IDYES) break;
        if (SendMessageW(GetDlgItem(g_hMain, IDC_FIX_BKUP_CHK), BM_GETCHECK, 0, 0) == BST_CHECKED) {
            wchar_t cmd[600]; _snwprintf(cmd, 599, L"bcdedit.exe /export C:\\Boot\\BCD.StarBoot.bak");
            Log(logFix, L"Backing up BCD to C:\\Boot\\BCD.StarBoot.bak");
            RunCapture(logFix, cmd, L"BACKUP");
        }
        for (int i = 0; i < 4; i++) {
            if (SendMessageW(GetDlgItem(g_hMain, ops[i].id), BM_GETCHECK, 0, 0) != BST_CHECKED) continue;
            wchar_t cmd[256]; _snwprintf(cmd, 255, L"bootrec.exe %s", ops[i].arg);
            Log(logFix, L"Running bootrec %s", ops[i].label);
            RunCapture(logFix, cmd, L"BOOTREC");
        }
        Log(logFix, L"bootrec repairs finished. Reboot to test.");
        SetStatus(L"bootrec finished — reboot to test");
        break; }
    }
}
static void OnNotify(WPARAM wp, LPARAM lp) {
    NMHDR* nm = (NMHDR*)lp;
    if (AdvancedBootNotify(nm)) return;
    if (nm->code == NM_CUSTOMDRAW && (nm->idFrom == IDC_IMG_LIST || nm->idFrom == IDC_FIX_LIST)) {
        SetWindowLongPtrW(g_hMain, DWLP_MSGRESULT, HandleListDraw(lp));
        return;
    }
    if (nm->idFrom == IDC_IMG_LIST && nm->code == NM_DBLCLK) {
        // load selected image path into the edit
        int i = ListView_GetNextItem(GetDlgItem(g_hMain, IDC_IMG_LIST), -1, LVNI_SELECTED);
        if (i >= 0 && i < (int)g_imgs.size())
            SetDlgItemTextW(g_hMain, IDC_IMG_PATH_EDIT, g_imgs[i].path.c_str());
        return;
    }
}
static void OnSize(int w, int h) {
    if (g_hStatus) SendMessageW(g_hStatus, WM_SIZE, 0, 0);
    LayoutFileManager(w, h);
    LayoutGuidedRecovery(w);
    // stretch the lists and logs with the window
    struct { int id; int topOff; } stretch[] = {
        { IDC_IMG_LIST, 0 }, { IDC_IMG_LOG, 0 }, { IDC_FIX_LIST, 0 }, { IDC_FIX_LOG, 0 },
        { IDC_ADV_LIST, 0 }, { IDC_ADV_DETAILS, 0 }, { IDC_ADV_LOG, 0 },
    };
    for (auto& s : stretch) {
        HWND c = GetDlgItem(g_hMain, s.id);
        if (!c) continue;
        RECT rc; GetWindowRect(c, &rc);
        MapWindowPoints(HWND_DESKTOP, g_hMain, (LPPOINT)&rc, 2);
        int newW = w - rc.left - 24;
        if (newW < 200) newW = 200;
        SetWindowPos(c, NULL, 0, 0, newW, rc.bottom - rc.top, SWP_NOMOVE | SWP_NOZORDER);
    }
}
static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        g_hMain = hWnd;
        CreateAllControls();
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc; GetClientRect(hWnd, &rc);
        FillRect(hdc, &rc, g_brCanvas);
        PaintHeader(hWnd, hdc);
        EndPaint(hWnd, &ps);
        return 0; }
    case WM_DRAWITEM:
        if (wp >= IDC_NAV_BASE && wp < IDC_NAV_BASE + kNumTabs) { DrawNavBtn((LPDRAWITEMSTRUCT)lp); return TRUE; }
        DrawActionBtn((LPDRAWITEMSTRUCT)lp);
        return TRUE;
    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wp;
        SetBkColor(hdc, CLR_CANVAS_BG);
        SetTextColor(hdc, CLR_TEXT_MUTED);
        return (LRESULT)g_brCanvas; }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: {
        HDC hdc = (HDC)wp;
        SetBkColor(hdc, CLR_INPUT_BG);
        SetTextColor(hdc, CLR_TEXT_PRIMARY);
        return (LRESULT)g_brInput; }
    case WM_COMMAND: OnCommand(wp, lp); return 0;
    case WM_NOTIFY: { LRESULT result = 0; if (FileManagerNotify((NMHDR*)lp, result)) return result; OnNotify(wp, lp); return 0; }
    case WM_SIZE: OnSize(LOWORD(lp), HIWORD(lp)); return 0;
    case WM_APP + 3: if (g_curTab == 1) ShowFileManager(); return 0;
    case WM_APP + 4: RefreshFilePane((int)wp); return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wp, lp);
}
static void EnableDarkTitle(HWND hWnd) {
    // light theme: explicitly ask DWM for the light (non-immersive-dark) title bar
    typedef HRESULT (WINAPI *DwmSetAttrFn)(HWND, DWORD, LPCVOID, DWORD);
    HMODULE dw = LoadLibraryW(L"dwmapi.dll");
    if (!dw) return;
    DwmSetAttrFn fn = (DwmSetAttrFn)GetProcAddress(dw, "DwmSetWindowAttribute");
    if (fn) {
        BOOL dark = FALSE;
        fn(hWnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof(dark));
    }
    FreeLibrary(dw);
}
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int nShow) {
    InitCommonControls();
    g_hInst = hInst;
    MakeFonts();
    WNDCLASSEXW wc; ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.hbrBackground = g_brCanvas;
    wc.lpszClassName = L"StarBootWnd";
    RegisterClassExW(&wc);
    HWND hWnd = CreateWindowExW(0, L"StarBootWnd", L"StarBoot — Boot Toolkit",
                                WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1180, 800,
                                NULL, NULL, hInst, NULL);
    EnableDarkTitle(hWnd);
    ShowWindow(hWnd, nShow);
    UpdateWindow(hWnd);
    // initial data
    ImgRefreshList(GetDlgItem(hWnd, IDC_IMG_LIST), L".");
    Log(GetDlgItem(hWnd, IDC_IMG_LOG), L"StarBoot ready. DISM is used for image info/apply/capture.");
    Log(GetDlgItem(hWnd, IDC_FIX_LOG), L"StarBoot Boot Fixer ready. Run a scan to check boot health.");
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0)) {
        if (FileManagerKey(m)) continue;
        if (IsDialogMessageW(hWnd, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return (int)m.wParam;
}
