// StarBoot v2.0.0 — Resilient Boot-Image Toolkit, WinRE/WinPE Recovery Suite,
// Offline 0x7B & BSOD Analyzer, Safe BCD/UEFI/GPT Editor, and Long-Path File Rescue.
// Pure Win32 C++17 (zero external DLL dependencies, MinGW-w64 x64 & x86).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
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
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <algorithm>

#include "Version.h"
#include "CoreUtils.hpp"

#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "ole32.lib")
#endif

using std::min;
using std::max;

// ---------- palette (crisp light Fluent theme) ----------
#define CLR_CANVAS_BG       RGB(244,245,247)   // #F4F5F7
#define CLR_CARD_BG         RGB(255,255,255)   // #FFFFFF
#define CLR_CARD_BORDER     RGB(222,224,228)   // #DEE0E4
#define CLR_ACCENT          RGB(234,88,12)     // #EA580C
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
#define IDC_NAV_BASE          2000
#define IDC_STATUSBAR         2050
#define IDC_GLOBAL_TARGET_CB  2051
#define IDC_GLOBAL_RESCAN     2052
#define IDC_GLOBAL_BL_GUARD   2053
#define IDC_GLOBAL_BADGE      2054
#define IDC_GLOBAL_PROGRESS   2055
#define IDC_GLOBAL_CANCEL     2056
// Boot Images tab
#define IDC_IMG_PATH_EDIT     2101
#define IDC_IMG_BROWSE_BTN    2102
#define IDC_IMG_INFO_BTN      2103
#define IDC_IMG_APPLY_EDIT    2104
#define IDC_IMG_APPLY_BROWSE  2105
#define IDC_IMG_APPLY_BTN     2106
#define IDC_IMG_CAP_DIR_EDIT  2107
#define IDC_IMG_CAP_BROWSE    2108
#define IDC_IMG_CAP_NAME_EDIT 2109
#define IDC_IMG_CAP_BTN       2110
#define IDC_IMG_LIST          2111
#define IDC_IMG_REFRESH_BTN   2112
#define IDC_IMG_LOG           2113
// Boot Fixer tab
#define IDC_FIX_SCAN_BTN      2301
#define IDC_FIX_LIST          2302
#define IDC_FIX_ALL_BTN       2303
#define IDC_FIX_LOG           2304
#define IDC_FIX_BKUP_CHK      2305
#define IDC_BR_FIXMBR_CHK     2306
#define IDC_BR_FIXBOOT_CHK    2307
#define IDC_BR_SCANOS_CHK     2308
#define IDC_BR_REBUILD_CHK    2309
#define IDC_BR_RUN_BTN        2310
#define IDC_BR_ALL_BTN        2311
#define IDC_7B_STORE          2313
#define IDC_7B_GUID           2314
#define IDC_7B_CREATE         2315
#define IDC_7B_UNDO           2316
#define IDC_7B_AUTO           2317
#define IDC_CLOVER_INSTALL    2318
#define IDC_CLOVER_RESTORE    2319
#define IDC_WINDOWS_BOOT_FIRST 2320

// ---------- layout constants ----------
static const int kHeaderH  = 94;
static const int kNavTop   = 48;
static const int kNavH     = 40;
static const int kNavW     = 148;
static const int kNavGap   = 6;
static const int kRowH     = 30;
static const int kBtnH     = 34;

// 7 tabs: Start Here (4) and Universal Boot (6) lead the nav bar
static const wchar_t* kTabNames[] = {
    L"Boot Images", L"File Manager", L"Boot Fixer", L"Advanced Boot", L"Start Here", L"Diagnostics & BSOD", L"Universal Boot"
};
static const int kNumTabs = sizeof(kTabNames) / sizeof(kTabNames[0]);
static const int kTabVisualOrder[] = { 4, 6, 0, 1, 2, 3, 5 };

static HINSTANCE g_hInst = nullptr;
static HWND g_hMain = nullptr;
static HWND g_hStatus = nullptr;
static HFONT g_fTitle = nullptr, g_fUi = nullptr, g_fUiBold = nullptr, g_fMono = nullptr;
static HBRUSH g_brCanvas = nullptr, g_brCard = nullptr, g_brInput = nullptr;
static int g_curTab = 4;
static std::vector<HWND> g_tabCtl[kNumTabs]; // Dynamic — zero fixed control cap!

// ---------- common helpers ----------
static void Log(HWND edit, const wchar_t* fmt, ...) {
    if (!edit) return;
    wchar_t buf[2048];
    va_list args; va_start(args, fmt);
    _vsnwprintf(buf, 2047, fmt, args);
    buf[2047] = L'\0';
    va_end(args);
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t line[2120];
    _snwprintf(line, 2119, L"[%02d:%02d:%02d] %s\r\n", st.wHour, st.wMinute, st.wSecond, buf);
    line[2119] = L'\0';
    int len = GetWindowTextLengthW(edit);
    SendMessageW(edit, EM_SETSEL, len, len);
    SendMessageW(edit, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(line));
}
static std::wstring GetCtlText(HWND h) {
    if (!h) return L"";
    int n = GetWindowTextLengthW(h);
    std::wstring s(static_cast<size_t>(n), L'\0');
    GetWindowTextW(h, n ? &s[0] : nullptr, n + 1);
    return s;
}
static void SetStatus(const wchar_t* s) { if (g_hStatus) SendMessageW(g_hStatus, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(s)); }
static bool FileExistsW(const wchar_t* p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }
static bool DirExistsW(const wchar_t* p) {
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
static bool IsAdmin_() {
    BOOL ok = FALSE;
    PSID adm = nullptr;
    SID_IDENTIFIER_AUTHORITY nt = SECURITY_NT_AUTHORITY;
    if (AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0,0,0,0,0,0, &adm)) {
        CheckTokenMembership(nullptr, adm, &ok);
        FreeSid(adm);
    }
    return !!ok;
}
static std::wstring HumanSize(ULONGLONG bytes) {
    wchar_t b[64];
    if (bytes >= 1024ULL*1024*1024) _snwprintf(b, 64, L"%.2f GB", bytes/1073741824.0);
    else if (bytes >= 1024*1024)    _snwprintf(b, 64, L"%.1f MB", bytes/1048576.0);
    else if (bytes >= 1024)         _snwprintf(b, 64, L"%.1f KB", bytes/1024.0);
    else _snwprintf(b, 64, L"%u B", static_cast<unsigned>(bytes));
    return b;
}
static bool IsEFI() {
    typedef BOOL (WINAPI *GetFirmwareTypeFn)(DWORD*);
    static GetFirmwareTypeFn fn = nullptr;
    static bool loaded = false, isEfi = false;
    if (!loaded) {
        loaded = true;
        HMODULE k = GetModuleHandleW(L"kernel32.dll");
        if (k) fn = reinterpret_cast<GetFirmwareTypeFn>(GetProcAddress(k, "GetFirmwareType"));
        if (fn) { DWORD t = 0; if (fn(&t) && t == 2) isEfi = true; }
    }
    return isEfi;
}
static bool IsLoaderGuid(const std::wstring& value) { return starboot::IsValidGuidW(value); }

static bool IsMountedEsp(const std::wstring& root) {
    const bool driveLetter = root.size() == 3 && root[1] == L':' && root[2] == L'\\';
    const bool volumeGuid = root.compare(0, 10, L"\\\\?\\Volume") == 0 &&
                            root.back() == L'\\' && IsLoaderGuid(root.substr(10, root.size() - 11));
    if (!driveLetter && !volumeGuid) return false;
    wchar_t filesystem[32] = {};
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

static void BrowseFile(HWND owner, const wchar_t* filter, wchar_t* buf, int len) {
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn); ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter; ofn.lpstrFile = buf; ofn.nMaxFile = len;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    GetOpenFileNameW(&ofn);
}
static void BrowseFolder(HWND owner, wchar_t* buf, int /*len*/) {
    BROWSEINFOW bi = {};
    bi.hwndOwner = owner; bi.lpszTitle = L"Choose a folder";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (pidl) {
        SHGetPathFromIDListW(pidl, buf);
        CoTaskMemFree(pidl);
    }
}

static void AddCtl(int tab, HWND h) {
    if (h && tab >= 0 && tab < kNumTabs) g_tabCtl[tab].push_back(h);
}
static HWND MkWnd(int tab, const wchar_t* cls, const wchar_t* text, DWORD style,
                   int x, int y, int w, int hh, HMENU id, DWORD exStyle = 0) {
    HWND h = CreateWindowExW(exStyle, cls, text, style | WS_CHILD | WS_VISIBLE,
                             x, y, w, hh, g_hMain, id, g_hInst, nullptr);
    if (h) {
        if (wcscmp(cls, L"BUTTON") == 0 || wcscmp(cls, L"EDIT") == 0 ||
            wcscmp(cls, L"STATIC") == 0 || wcscmp(cls, L"COMBOBOX") == 0)
            SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(g_fUi), TRUE);
        if (tab >= 0) AddCtl(tab, h);
    }
    return h;
}
static void MkList(int tab, int id, int x, int y, int w, int h, bool checkboxes = false) {
    HWND lv = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT |
                             LVS_SHOWSELALWAYS,
                             x, y, w, h, g_hMain, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_hInst, nullptr);
    ListView_SetExtendedListViewStyle(lv, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | (checkboxes ? LVS_EX_CHECKBOXES : 0));
    AddCtl(tab, lv);
}
static void AddCol(HWND lv, const wchar_t* txt, int w, int i) {
    LVCOLUMNW c = {};
    c.mask = LVCF_TEXT | LVCF_WIDTH; c.pszText = const_cast<LPWSTR>(txt); c.cx = w;
    SendMessageW(lv, LVM_INSERTCOLUMNW, i, reinterpret_cast<LPARAM>(&c));
}

// Forward declarations for modular tabs
static void LayoutGuidedRecovery(int width);
static void SetActiveTab(int t);
static void PreferWindowsBootManager(HWND log);

#include "AsyncRunner.inc"
#include "SystemProbe.inc"

static bool RunBcd(HWND log, const std::wstring& args, const wchar_t* tag, std::wstring* output = nullptr) {
    wchar_t systemDir[MAX_PATH] = {};
    UINT length = GetSystemDirectoryW(systemDir, MAX_PATH);
    if (!length || length >= MAX_PATH) return false;
    const std::wstring cmd = std::wstring(L"\"") + systemDir + L"\\bcdedit.exe\" " + args;
    return RunCapture(log, cmd.c_str(), tag, output);
}

static std::wstring BcdField(const std::wstring& output, const std::wstring& field) {
    size_t start = output.find_first_not_of(L"\r\n");
    while (start != std::wstring::npos) {
        const size_t end = output.find_first_of(L"\r\n", start);
        const std::wstring line = output.substr(start, end == std::wstring::npos ? end : end - start);
        const size_t separator = line.find_first_of(L" \t");
        const size_t value = line.find_first_not_of(L" \t", separator);
        if (value != std::wstring::npos && _wcsicmp(line.substr(0, separator).c_str(), field.c_str()) == 0)
            return starboot::TrimW(line.substr(value));
        if (end == std::wstring::npos) break;
        start = output.find_first_not_of(L"\r\n", end);
    }
    return L"";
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

static bool IsDisregardIntegrityChecked();
#include "BootImages.inc"
#include "OfflineDiagnostics.inc"
#include "AdvancedBoot.inc"
#include "FileManager.inc"
#include "GuidedRecovery.inc"
#include "UniversalBoot.inc"

// ================= GLOBAL RECOVERY TARGET BAR =================
static void PopulateGlobalTargetBar() {
    HWND cb = GetDlgItem(g_hMain, IDC_GLOBAL_TARGET_CB);
    if (!cb) return;
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    int selIdx = -1;
    int idx = 0;
    for (const auto& v : g_sys.volumes) {
        if (!v.isWindows) continue;
        std::wstring label = v.windowsDir + (v.isBitLocker ? L" [BitLocker]" : L"") +
                             (v.totalBytes ? L" (" + HumanSize(v.freeBytes) + L" free)" : L"");
        SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        if (_wcsicmp(v.windowsDir.c_str(), g_selectedWindowsDir.c_str()) == 0) selIdx = idx;
        ++idx;
    }
    if (idx == 0) {
        SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"(No unlocked Windows target detected)"));
        selIdx = 0;
    } else if (selIdx < 0) selIdx = 0;
    SendMessageW(cb, CB_SETCURSEL, selIdx, 0);

    std::wstring badge = g_sys.isWinPE ? L"WinRE/PE" : L"Live OS";
    badge += g_sys.isUefi ? L" \x00B7 UEFI" : L" \x00B7 BIOS";
    if (g_sys.secureBoot == SecureBootState::Enabled) badge += L" \x00B7 SecureBoot ON";
    else if (g_sys.secureBoot == SecureBootState::Disabled) badge += L" \x00B7 SecureBoot OFF";
    if (g_sys.anySmartWarning) badge += L" \x00B7 SMART WARN!";
    else if (!g_sys.disks.empty()) badge += L" \x00B7 SMART OK";
    if (g_sys.anyEspLowSpace) badge += L" \x00B7 ESP LOW!";
    SetWindowTextW(GetDlgItem(g_hMain, IDC_GLOBAL_BADGE), badge.c_str());
}

// ================= BOOT FIXER (WinRE/Offline-Target Aware!) =================
struct FixItem {
    std::wstring name, detail, cmd;
    bool problem = false;
    bool fixable = false;
};
static std::vector<FixItem> g_fixes;

static bool BcdEnumWorks() {
    std::wstring out;
    return RunBcd(nullptr, L"/enum {bootmgr}", L"BCD", &out);
}

static void FixScan(HWND list, HWND log) {
    ScanSystemSnapshot();
    PopulateGlobalTargetBar();
    ListView_DeleteAllItems(list);
    g_fixes.clear();

    const std::wstring targetWin = g_selectedWindowsDir;
    const bool hasTarget = !targetWin.empty() && DirExistsW(targetWin.c_str());
    const std::wstring sysDrive = hasTarget ? targetWin.substr(0, 2) : L"C:";
    std::wstring espLetter;
    if (g_sys.isUefi && !g_selectedEspRoot.empty()) {
        espLetter = EnsureEspMountedLetter(g_selectedEspRoot, log);
    }

    auto makeBcdbootCmd = [&]() -> std::wstring {
        if (!hasTarget) return L"";
        if (g_sys.isUefi && espLetter.size() >= 2)
            return L"bcdboot.exe " + starboot::QuoteCommandArgW(targetWin) + L" /s " + espLetter.substr(0, 2) + L" /f UEFI";
        return L"bcdboot.exe " + starboot::QuoteCommandArgW(targetWin) + (g_sys.isUefi ? L" /f UEFI" : L" /f BIOS");
    };

    // 1. Target Windows Installation
    {
        FixItem it;
        it.name = L"Selected Windows Target";
        it.problem = !hasTarget;
        it.detail = hasTarget ? (targetWin + (g_sys.isWinPE ? L" (offline target)" : L""))
                              : L"No unlocked Windows installation detected (check BitLocker or VMD driver)";
        it.fixable = false;
        g_fixes.push_back(it);
    }
    // 2. BCD Store readability (locale-independent via hive or bcdedit)
    {
        FixItem it;
        it.name = L"Boot Configuration Data (BCD)";
        auto stores = FindBcdStores();
        bool readable = !stores.empty() && !ReadBcdStoreViaHive(stores.front()).empty();
        if (!readable) readable = BcdEnumWorks();
        it.problem = !readable;
        it.detail = readable ? (L"BCD store readable (" + std::to_wstring(stores.size()) + L" store(s) found)")
                             : L"BCD store missing, corrupt, or unreadable — rebuild via bcdboot recommended";
        it.cmd = makeBcdbootCmd();
        it.fixable = !it.cmd.empty();
        g_fixes.push_back(it);
    }
    // 3. UEFI ESP & bootmgfw.efi / BIOS bootmgr
    {
        FixItem it;
        it.name = g_sys.isUefi ? L"EFI System Partition & bootmgfw.efi" : L"Legacy Boot Manager (bootmgr)";
        if (g_sys.isUefi) {
            bool hasBootMgfw = !espLetter.empty() && FileExistsW((espLetter + L"EFI\\Microsoft\\Boot\\bootmgfw.efi").c_str());
            if (!hasBootMgfw && !g_selectedEspRoot.empty())
                hasBootMgfw = FileExistsW((g_selectedEspRoot + L"EFI\\Microsoft\\Boot\\bootmgfw.efi").c_str());
            it.problem = !hasBootMgfw || g_sys.anyEspLowSpace;
            it.detail = !hasBootMgfw ? L"bootmgfw.efi missing or ESP unaccessible — rebuild via bcdboot /f UEFI"
                      : g_sys.anyEspLowSpace ? L"bootmgfw.efi present, BUT ESP has <15 MB free!"
                      : L"UEFI bootmgfw.efi verified on FAT32 ESP";
        } else {
            bool ok = FileExistsW((sysDrive + L"\\bootmgr").c_str());
            it.problem = !ok;
            it.detail = ok ? L"bootmgr present on system drive" : L"bootmgr missing — rebuild via bcdboot /f BIOS";
        }
        it.cmd = makeBcdbootCmd();
        it.fixable = !it.cmd.empty();
        g_fixes.push_back(it);
    }
    // 4. SMART Disk Health Pre-Check
    {
        FixItem it;
        it.name = L"Physical Disk Health (SMART)";
        it.problem = g_sys.anySmartWarning;
        it.detail = g_sys.anySmartWarning ? L"IMMINENT FAILURE PREDICTED! Rescue files via File Manager first!"
                                          : L"All queried disks report SMART healthy";
        it.fixable = false;
        g_fixes.push_back(it);
    }
    // 5. BitLocker & Secure Boot Guard
    {
        FixItem it;
        it.name = L"BitLocker & Secure Boot Guard";
        bool anyBL = false;
        for (const auto& v : g_sys.volumes) if (v.isBitLocker) anyBL = true;
        it.problem = anyBL;
        it.detail = anyBL ? L"BitLocker detected — use 'BitLocker Guard (1-Boot Suspend)' before BCD/UEFI edits"
                          : (g_sys.secureBoot == SecureBootState::Enabled ? L"No BitLocker detected; Secure Boot ON" : L"No BitLocker detected");
        it.fixable = false;
        g_fixes.push_back(it);
    }
    // 6. WinRE Status
    {
        FixItem it;
        it.name = L"Windows Recovery Environment (WinRE)";
        std::wstring out;
        bool enabled = RunCapture(nullptr, L"reagentc.exe /info", L"REAGENTC", &out, 10000, true);
        it.problem = !enabled;
        it.detail = enabled ? L"WinRE is enabled" : L"WinRE disabled or running inside WinPE";
        it.fixable = false;
        g_fixes.push_back(it);
    }

    for (size_t i = 0; i < g_fixes.size(); ++i) {
        LVITEMW lvi = {};
        lvi.mask = LVIF_TEXT | LVIF_PARAM; lvi.iItem = static_cast<int>(i);
        lvi.pszText = const_cast<LPWSTR>(g_fixes[i].name.c_str()); lvi.lParam = static_cast<LPARAM>(i);
        ListView_InsertItem(list, &lvi);
        ListView_SetItemText(list, static_cast<int>(i), 1, const_cast<LPWSTR>(g_fixes[i].detail.c_str()));
        ListView_SetItemText(list, static_cast<int>(i), 2, const_cast<LPWSTR>(g_fixes[i].problem ? L"Issue" : L"OK"));
        ListView_SetCheckState(list, static_cast<int>(i), g_fixes[i].problem && g_fixes[i].fixable);
    }
    int issues = 0;
    for (const auto& f : g_fixes) if (f.problem) ++issues;
    Log(log, L"Scan complete (%s): %zu check(s), %d issue(s). Target: %s",
        g_sys.isUefi ? L"UEFI" : L"BIOS", g_fixes.size(), issues, hasTarget ? targetWin.c_str() : L"(none)");
    wchar_t n[96]; _snwprintf(n, 95, L"Scan complete: %d issue(s) found", issues);
    SetStatus(n);
}

static void FixAll(HWND log) {
    HWND list = GetDlgItem(g_hMain, IDC_FIX_LIST);
    std::vector<std::wstring> cmds;
    for (size_t i = 0; i < g_fixes.size(); ++i) {
        if (!ListView_GetCheckState(list, static_cast<int>(i)) || g_fixes[i].cmd.empty()) continue;
        if (std::find(cmds.begin(), cmds.end(), g_fixes[i].cmd) == cmds.end())
            cmds.push_back(g_fixes[i].cmd);
    }
    if (cmds.empty()) {
        MessageBoxW(g_hMain, L"Check at least one fixable item in the list first.", L"StarBoot", MB_ICONWARNING);
        return;
    }
    std::wstring preview = L"Dry-Run Preview — Run the following verified boot repair command(s)?\n\n";
    for (const auto& c : cmds) preview += L"  " + c + L"\n";
    preview += L"\nTarget OS: " + g_selectedWindowsDir;
    if (MessageBoxW(g_hMain, preview.c_str(), L"Boot Fixer — Confirm Repair", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
        return;

    std::wstring jtx;
    if (SendMessageW(GetDlgItem(g_hMain, IDC_FIX_BKUP_CHK), BM_GETCHECK, 0, 0) == BST_CHECKED) {
        std::wstring jdir = GetPersistentJournalDir();
        std::wstring bak = jdir + L"\\BCD-BootFixer-" + std::to_wstring(GetTickCount64()) + L".bcd";
        if (RunBcd(log, L"/export " + starboot::QuoteCommandArgW(bak), L"BACKUP")) {
            jtx = BeginJournalTx("bootfixer_bcd", L"SYSTEM_BCD", bak);
            Log(log, L"Journaled BCD backup: %s (SHA-256: %s)", bak.c_str(), Utf8ToWide(HashFileSha256(bak).substr(0, 16)).c_str());
        }
    }
    // Execute combined commands asynchronously so UI stays 100% responsive & cancellable!
    std::wstring chained = L"cmd.exe /C \"";
    for (size_t i = 0; i < cmds.size(); ++i) {
        if (i > 0) chained += L" && ";
        chained += cmds[i];
    }
    chained += L"\"";
    RunCommandAsync(log, chained, L"BOOT-FIX", [jtx, log](DWORD code, bool, const std::wstring&) {
        if (code == 0 && !jtx.empty()) UpdateJournalTxState(jtx, "COMMITTED");
        Log(log, code == 0 ? L"[OK] Boot repairs succeeded! Reboot to test." : L"[WARN] Boot repair returned non-zero exit code.");
    });
}

// ---------- 0x7B Test Mode / Clover / UEFI Boot First ----------
static std::wstring g_testBcdStore;
static const wchar_t kTestEntryName[] = L"StarBoot 0x7B Test Mode";

static bool RunTestBcd(HWND log, const std::wstring& args, std::wstring* output = nullptr) {
    return RunBcd(log, L"/store " + starboot::QuoteCommandArgW(g_testBcdStore) + L" " + args, L"0x7B BCD", output);
}

static void OpenTestBcd(HWND log) {
    wchar_t path[1024] = {};
    BrowseFile(g_hMain, L"BCD store (BCD)\0BCD\0All files (*.*)\0*.*\0", path, 1024);
    if (!path[0]) return;
    g_testBcdStore.clear();
    SetDlgItemTextW(g_hMain, IDC_7B_GUID, L"");
    if (PathIsRelativeW(path) || PathIsUNCW(path)) { Log(log, L"Select a local BCD store."); return; }
    g_testBcdStore = path;
    Log(log, L"Selected BCD store: %s", path);
    auto hiveEntries = ReadBcdStoreViaHive(g_testBcdStore);
    if (!hiveEntries.empty()) {
        for (const auto& e : hiveEntries)
            Log(log, L"  Loader %s | %s | %s", e.guid.c_str(), e.description.c_str(), e.systemRoot.c_str());
    } else if (!RunTestBcd(log, L"/enum OSLOADER /v")) {
        g_testBcdStore.clear();
        return;
    }
}

static void ChangeTestEntry(HWND log, bool remove) {
    const std::wstring guid = GetCtlText(GetDlgItem(g_hMain, IDC_7B_GUID));
    if (!IsAdmin_() || g_testBcdStore.empty() || !IsLoaderGuid(guid)) {
        Log(log, L"Run elevated, open a BCD store, and paste a loader GUID.");
        return;
    }
    if (!remove && g_sys.secureBoot == SecureBootState::Enabled) {
        if (MessageBoxW(g_hMain, L"Secure Boot is ENABLED. UEFI firmware typically blocks Test Mode (testsigning=on) unless Secure Boot is disabled.\n\nContinue anyway?",
                        L"Secure Boot Warning", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) return;
    }
    const std::wstring prompt = (remove ? L"Remove the selected StarBoot test entry?\n\n"
                                        : L"Create a separate Test Mode entry (with optional one-shot bootsequence watchdog)?\n\n")
                                + g_testBcdStore + L"\n" + guid;
    if (MessageBoxW(g_hMain, prompt.c_str(), L"0x7B Test Mode", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) return;

    const std::wstring bak = g_testBcdStore + L".starboot-" + std::to_wstring(GetTickCount64()) + L".bak";
    if (!CopyFileW(g_testBcdStore.c_str(), bak.c_str(), TRUE)) {
        Log(log, L"Backup failed (err %lu). Cancelled.", GetLastError());
        return;
    }
    std::wstring jtx = BeginJournalTx("0x7b_testmode", g_testBcdStore, bak);
    if (remove) {
        if (RunTestBcd(log, L"/delete " + guid)) {
            UpdateJournalTxState(jtx, "COMMITTED");
            SetDlgItemTextW(g_hMain, IDC_7B_GUID, L"");
        }
        return;
    }
    std::wstring result;
    if (!RunTestBcd(log, L"/copy " + guid + L" /d \"" + kTestEntryName + L"\"", &result)) return;
    const std::wstring clone = starboot::ExtractFirstGuidW(result);
    if (!IsLoaderGuid(clone) || _wcsicmp(clone.c_str(), guid.c_str()) == 0) return;
    SetDlgItemTextW(g_hMain, IDC_7B_GUID, clone.c_str());
    if (RunTestBcd(log, L"/set " + clone + L" testsigning on") &&
        RunTestBcd(log, L"/displayorder " + clone + L" /addlast")) {
        RunTestBcd(log, L"/bootsequence " + clone); // Failsafe one-shot boot!
        UpdateJournalTxState(jtx, "COMMITTED");
        Log(log, L"[OK] Created one-shot Test Mode entry %s. Next boot tests it once; subsequent reboots revert automatically.", clone.c_str());
    } else {
        RunTestBcd(log, L"/delete " + clone);
    }
}

static void AutoCreateTestEntry(HWND log) {
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator."); return; }
    const auto stores = FindBcdStores();
    if (stores.size() != 1) { Log(log, L"Found %zu BCD stores. Use Open BCD Store manually.", stores.size()); return; }
    g_testBcdStore = stores.front();
    auto entries = ReadBcdStoreViaHive(g_testBcdStore);
    if (entries.empty()) {
        std::wstring out;
        if (RunTestBcd(log, L"/enum OSLOADER /v", &out)) entries = starboot::ParseBcdTextResilient(out);
    }
    for (const auto& e : entries) {
        if (e.description == kTestEntryName) {
            SetDlgItemTextW(g_hMain, IDC_7B_GUID, e.guid.c_str());
            Log(log, L"Existing Test Mode entry selected (%s).", e.guid.c_str());
            return;
        }
    }
    if (entries.size() == 1) {
        SetDlgItemTextW(g_hMain, IDC_7B_GUID, entries.front().guid.c_str());
        ChangeTestEntry(log, false);
    } else {
        Log(log, L"Found %zu loaders; select the intended GUID manually.", entries.size());
    }
}

static std::wstring SelectCloverEsp(HWND log, bool restore) {
    std::vector<std::wstring> matches;
    wchar_t volume[MAX_PATH];
    HANDLE search = FindFirstVolumeW(volume, MAX_PATH);
    if (search != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring root = volume;
            if (IsMountedEsp(root) && (!restore || DirExistsW((root + L"EFI\\StarBoot-Clover-Backup").c_str())))
                matches.push_back(root);
        } while (FindNextVolumeW(search, volume, MAX_PATH));
        FindVolumeClose(search);
        if (matches.size() == 1) return matches.front();
    }
    Log(log, L"Choose a mounted FAT32 EFI partition root.");
    wchar_t folder[MAX_PATH] = {};
    BrowseFolder(g_hMain, folder, MAX_PATH);
    if (!folder[0]) return L"";
    wchar_t canonical[MAX_PATH];
    if (IsMountedEsp(folder) && GetVolumeNameForVolumeMountPointW(folder, canonical, MAX_PATH)) return canonical;
    return L"";
}

static bool CopyCloverTree(const std::wstring& source, const std::wstring& destination) {
    const DWORD attributes = GetFileAttributesW(source.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) return CopyFileW(source.c_str(), destination.c_str(), TRUE) != FALSE;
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
    FindClose(search);
    return copied;
}

static void InstallOrRestoreClover(HWND log, bool restore) {
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator."); return; }
    wchar_t executable[MAX_PATH];
    if (!GetModuleFileNameW(nullptr, executable, MAX_PATH) || !PathRemoveFileSpecW(executable)) return;
    const std::wstring source = std::wstring(executable) + L"\\clover\\CloverV2\\EFI\\CLOVER";
    if (!restore && !FileExistsW((source + L"\\CLOVERX64.efi").c_str())) {
        Log(log, L"Clover payload missing beside StarBoot.");
        return;
    }
    const std::wstring root = SelectCloverEsp(log, restore);
    if (root.empty()) return;
    const std::wstring efi = root + L"EFI";
    const std::wstring dest = efi + L"\\CLOVER";
    const std::wstring bak = efi + L"\\StarBoot-Clover-Backup";
    if (MessageBoxW(g_hMain, (std::wstring(restore ? L"Restore Clover backup to:\n" : L"Install Clover to:\n") + dest).c_str(),
                    L"Clover EFI", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) return;
    CreateDirectoryW(efi.c_str(), nullptr);
    if (restore) {
        if (!DirExistsW(bak.c_str())) { Log(log, L"No Clover backup found."); return; }
        std::wstring old = efi + L"\\StarBoot-Clover-Replaced-" + std::to_wstring(GetTickCount64());
        if (DirExistsW(dest.c_str())) MoveFileW(dest.c_str(), old.c_str());
        if (MoveFileW(bak.c_str(), dest.c_str())) Log(log, L"Clover backup restored.");
    } else {
        std::wstring stage = efi + L"\\StarBoot-Clover-Stage-" + std::to_wstring(GetTickCount64());
        if (!CopyCloverTree(source, stage)) { Log(log, L"Clover copy failed."); return; }
        if (DirExistsW(dest.c_str()) && !MoveFileW(dest.c_str(), bak.c_str())) { Log(log, L"Could not back up existing Clover."); return; }
        if (MoveFileW(stage.c_str(), dest.c_str())) Log(log, L"Installed Clover EFI cleanly.");
    }
}

static void PreferWindowsBootManager(HWND log) {
    const wchar_t* tag = L"UEFI boot order";
    if (!IsAdmin_() || !IsEFI()) { Log(log, L"Requires Administrator on UEFI."); return; }
    if (MessageBoxW(g_hMain, L"Move Windows Boot Manager ({bootmgr}) to first in UEFI boot order?",
                    L"Use Windows Boot Manager", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) return;
    if (RunBcd(log, L"/set {fwbootmgr} displayorder {bootmgr} /addfirst", tag))
        SetStatus(L"Windows Boot Manager set first in UEFI boot order");
}

// ================= UI CREATION & ZERO-LEAK DRAWING =================
static void MakeFonts() {
    g_fTitle  = CreateFontW(30, 0, 0, 0, FW_SEMIBOLD, 0,0,0, DEFAULT_CHARSET, 0,0, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_fUi     = CreateFontW(16, 0, 0, 0, FW_NORMAL, 0,0,0, DEFAULT_CHARSET, 0,0, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_fUiBold = CreateFontW(16, 0, 0, 0, FW_SEMIBOLD, 0,0,0, DEFAULT_CHARSET, 0,0, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_fMono   = CreateFontW(15, 0, 0, 0, FW_NORMAL, 0,0,0, DEFAULT_CHARSET, 0,0, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    g_brCanvas = CreateSolidBrush(CLR_CANVAS_BG);
    g_brCard   = CreateSolidBrush(CLR_CARD_BG);
    g_brInput  = CreateSolidBrush(CLR_INPUT_BG);
}

static void SetActiveTab(int t) {
    if (t < 0 || t >= kNumTabs) return;
    InvalidateRect(GetDlgItem(g_hMain, IDC_NAV_BASE + g_curTab), nullptr, TRUE);
    g_curTab = t;
    InvalidateRect(GetDlgItem(g_hMain, IDC_NAV_BASE + g_curTab), nullptr, TRUE);
    for (int i = 0; i < kNumTabs; ++i)
        for (HWND h : g_tabCtl[i])
            ShowWindow(h, i == t ? SW_SHOW : SW_HIDE);
    SetStatus(kTabNames[t]);
    if (t == 4) {
        RECT client; GetClientRect(g_hMain, &client);
        LayoutGuidedRecovery(client.right);
    }
    if (t == 1) PostMessageW(g_hMain, WM_APP + 3, 0, 0);
}

static void CreateAllControls() {
    // ---- nav buttons (ownerdraw, visual order puts Start Here first) ----
    for (int pos = 0; pos < kNumTabs; ++pos) {
        int tabIdx = kTabVisualOrder[pos];
        HWND b = CreateWindowExW(0, L"BUTTON", kTabNames[tabIdx],
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                 24 + pos * (kNavW + kNavGap), kNavTop, kNavW, kNavH, g_hMain,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_NAV_BASE + tabIdx)), g_hInst, nullptr);
        SendMessageW(b, WM_SETFONT, reinterpret_cast<WPARAM>(g_fUiBold), TRUE);
    }

    // ---- Global Recovery Target & Pre-Flight Health Bar (visible on ALL tabs!) ----
    const int barY = kHeaderH + 6;
    MkWnd(-1, L"STATIC", L"Target OS:", SS_LEFT, 24, barY + 6, 72, 22, nullptr);
    MkWnd(-1, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 98, barY + 2, 290, 220, (HMENU)IDC_GLOBAL_TARGET_CB);
    MkWnd(-1, L"BUTTON", L"Rescan", BS_PUSHBUTTON | WS_TABSTOP, 394, barY, 72, 30, (HMENU)IDC_GLOBAL_RESCAN);
    MkWnd(-1, L"BUTTON", L"BitLocker 1-Boot Suspend", BS_PUSHBUTTON | WS_TABSTOP, 472, barY, 174, 30, (HMENU)IDC_GLOBAL_BL_GUARD);
    MkWnd(-1, L"STATIC", L"Probing system...", SS_LEFT, 658, barY + 6, 480, 22, (HMENU)IDC_GLOBAL_BADGE);

    RECT rc; GetClientRect(g_hMain, &rc);
    int W = rc.right, L = 24;

    // ================= TAB 0: BOOT IMAGES (Upgraded) =================
    int t = 0, y = kHeaderH + 46;
    MkWnd(t, L"STATIC", L"1. Boot image (.wim / .esd / .swm / .iso / .vhd / .vhdx) & Image Index:", SS_LEFT, L, y, 520, 20, nullptr); y += 22;
    MkWnd(t, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, L, y, W - L - 470, kRowH, (HMENU)IDC_IMG_PATH_EDIT, WS_EX_CLIENTEDGE);
    MkWnd(t, L"BUTTON", L"Browse\x2026", BS_PUSHBUTTON | WS_TABSTOP, W - 462, y - 2, 80, kBtnH, (HMENU)IDC_IMG_BROWSE_BTN);
    MkWnd(t, L"BUTTON", L"Read Info", BS_PUSHBUTTON | WS_TABSTOP, W - 376, y - 2, 82, kBtnH, (HMENU)IDC_IMG_INFO_BTN);
    HWND idxCb = MkWnd(t, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, W - 288, y, 264, 220, (HMENU)IDC_IMG_INDEX_COMBO);
    SendMessageW(idxCb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"1 \x2014 Default Index 1"));
    SendMessageW(idxCb, CB_SETCURSEL, 0, 0);
    y += 42;
    MkWnd(t, L"STATIC", L"2. Apply selected index to folder:", SS_LEFT, L, y, 300, 20, nullptr); y += 22;
    MkWnd(t, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, L, y, W - L - 360, kRowH, (HMENU)IDC_IMG_APPLY_EDIT, WS_EX_CLIENTEDGE);
    MkWnd(t, L"BUTTON", L"Browse\x2026", BS_PUSHBUTTON | WS_TABSTOP, W - 352, y - 2, 80, kBtnH, (HMENU)IDC_IMG_APPLY_BROWSE);
    MkWnd(t, L"BUTTON", L"Apply Image", BS_PUSHBUTTON | WS_TABSTOP, W - 266, y - 2, 100, kBtnH, (HMENU)IDC_IMG_APPLY_BTN);
    HWND vChk = MkWnd(t, L"BUTTON", L"Verify Integrity", BS_AUTOCHECKBOX | WS_TABSTOP, W - 158, y + 2, 134, 24, (HMENU)IDC_IMG_VERIFY_CHK);
    SendMessageW(vChk, BM_SETCHECK, BST_CHECKED, 0);
    y += 42;
    MkWnd(t, L"STATIC", L"3. Capture folder or run image resilience tools:", SS_LEFT, L, y, 420, 20, nullptr); y += 22;
    MkWnd(t, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, L, y, 360, kRowH, (HMENU)IDC_IMG_CAP_DIR_EDIT, WS_EX_CLIENTEDGE);
    MkWnd(t, L"BUTTON", L"Browse\x2026", BS_PUSHBUTTON | WS_TABSTOP, L + 366, y - 2, 78, kBtnH, (HMENU)IDC_IMG_CAP_BROWSE);
    MkWnd(t, L"EDIT", L"StarBoot capture", WS_TABSTOP | ES_AUTOHSCROLL, L + 450, y, 160, kRowH, (HMENU)IDC_IMG_CAP_NAME_EDIT, WS_EX_CLIENTEDGE);
    MkWnd(t, L"BUTTON", L"Capture", BS_PUSHBUTTON | WS_TABSTOP, L + 616, y - 2, 80, kBtnH, (HMENU)IDC_IMG_CAP_BTN);
    MkWnd(t, L"BUTTON", L"Split FAT32", BS_PUSHBUTTON | WS_TABSTOP, L + 702, y - 2, 92, kBtnH, (HMENU)IDC_IMG_SPLIT_BTN);
    MkWnd(t, L"BUTTON", L"ESD\x2194WIM", BS_PUSHBUTTON | WS_TABSTOP, L + 800, y - 2, 92, kBtnH, (HMENU)IDC_IMG_CONVERT_BTN);
    MkWnd(t, L"BUTTON", L"Inject WinRE", BS_PUSHBUTTON | WS_TABSTOP, L + 898, y - 2, 106, kBtnH, (HMENU)IDC_IMG_WINRE_INJECT_BTN);
    y += 44;
    MkList(t, IDC_IMG_LIST, L, y, W - 2 * L, 140);
    { HWND lv = GetDlgItem(g_hMain, IDC_IMG_LIST);
      AddCol(lv, L"File", 260, 0); AddCol(lv, L"Size", 90, 1); AddCol(lv, L"Type", 60, 2); AddCol(lv, L"Path", 460, 3); }
    MkWnd(t, L"BUTTON", L"Refresh List", BS_PUSHBUTTON | WS_TABSTOP, L, y + 146, 110, 32, (HMENU)IDC_IMG_REFRESH_BTN);
    y += 186;
    MkWnd(t, L"EDIT", L"", WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, L, y, W - 2 * L, 178, (HMENU)IDC_IMG_LOG, WS_EX_CLIENTEDGE);
    SendMessageW(GetDlgItem(g_hMain, IDC_IMG_LOG), WM_SETFONT, reinterpret_cast<WPARAM>(g_fMono), TRUE);

    // ================= TAB 2: BOOT FIXER (WinRE/Offline Aware) =================
    t = 2; y = kHeaderH + 46;
    MkWnd(t, L"BUTTON", L"1. Scan Target", BS_PUSHBUTTON | WS_TABSTOP, L, y, 130, kBtnH, (HMENU)IDC_FIX_SCAN_BTN);
    MkWnd(t, L"BUTTON", L"2. Preview & Repair", BS_PUSHBUTTON | WS_TABSTOP, L + 138, y, 152, kBtnH, (HMENU)IDC_FIX_ALL_BTN);
    MkWnd(t, L"BUTTON", L"Journal BCD Backup", BS_AUTOCHECKBOX | WS_TABSTOP, L + 298, y + 5, 162, 24, (HMENU)IDC_FIX_BKUP_CHK);
    SendMessageW(GetDlgItem(g_hMain, IDC_FIX_BKUP_CHK), BM_SETCHECK, BST_CHECKED, 0);
    MkWnd(t, L"BUTTON", L"Install Clover EFI", BS_PUSHBUTTON | WS_TABSTOP, L + 468, y, 140, kBtnH, (HMENU)IDC_CLOVER_INSTALL);
    MkWnd(t, L"BUTTON", L"Restore Clover", BS_PUSHBUTTON | WS_TABSTOP, L + 614, y, 128, kBtnH, (HMENU)IDC_CLOVER_RESTORE);
    MkWnd(t, L"BUTTON", L"Windows Boot First", BS_PUSHBUTTON | WS_TABSTOP, L + 748, y, 154, kBtnH, (HMENU)IDC_WINDOWS_BOOT_FIRST);
    y += 46;
    MkList(t, IDC_FIX_LIST, L, y, W - 2 * L, 164, true);
    { HWND lv = GetDlgItem(g_hMain, IDC_FIX_LIST);
      AddCol(lv, L"Check", 270, 0); AddCol(lv, L"Details", 560, 1); AddCol(lv, L"Status", 90, 2); }
    y += 174;
    MkWnd(t, L"STATIC", L"Legacy BIOS/MBR bootrec.exe (async + non-hanging stdin; run from WinRE/PE):", SS_LEFT, L, y, 640, 20, nullptr); y += 22;
    MkWnd(t, L"BUTTON", L"/fixmbr", BS_AUTOCHECKBOX | WS_TABSTOP, L, y, 90, 24, (HMENU)IDC_BR_FIXMBR_CHK);
    MkWnd(t, L"BUTTON", L"/fixboot", BS_AUTOCHECKBOX | WS_TABSTOP, L + 96, y, 94, 24, (HMENU)IDC_BR_FIXBOOT_CHK);
    MkWnd(t, L"BUTTON", L"/scanos", BS_AUTOCHECKBOX | WS_TABSTOP, L + 196, y, 90, 24, (HMENU)IDC_BR_SCANOS_CHK);
    MkWnd(t, L"BUTTON", L"/rebuildbcd", BS_AUTOCHECKBOX | WS_TABSTOP, L + 292, y, 114, 24, (HMENU)IDC_BR_REBUILD_CHK);
    MkWnd(t, L"BUTTON", L"Toggle All", BS_PUSHBUTTON | WS_TABSTOP, L + 414, y - 4, 88, 30, (HMENU)IDC_BR_ALL_BTN);
    MkWnd(t, L"BUTTON", L"Run bootrec", BS_PUSHBUTTON | WS_TABSTOP, L + 508, y - 4, 108, 30, (HMENU)IDC_BR_RUN_BTN);
    y += 38;
    MkWnd(t, L"BUTTON", L"Open BCD Store", BS_PUSHBUTTON | WS_TABSTOP, L, y, 134, kBtnH, (HMENU)IDC_7B_STORE);
    MkWnd(t, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, L + 140, y + 3, 250, 28, (HMENU)IDC_7B_GUID, WS_EX_CLIENTEDGE);
    SendMessageW(GetDlgItem(g_hMain, IDC_7B_GUID), EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(L"Loader GUID {xxxxxxxx-...}"));
    MkWnd(t, L"BUTTON", L"1-Shot Test Entry", BS_PUSHBUTTON | WS_TABSTOP, L + 396, y, 134, kBtnH, (HMENU)IDC_7B_CREATE);
    MkWnd(t, L"BUTTON", L"Remove Test Entry", BS_PUSHBUTTON | WS_TABSTOP, L + 536, y, 138, kBtnH, (HMENU)IDC_7B_UNDO);
    MkWnd(t, L"BUTTON", L"0x7B Auto Test Mode", BS_PUSHBUTTON | WS_TABSTOP, L + 680, y, 158, kBtnH, (HMENU)IDC_7B_AUTO);
    y += 44;
    MkWnd(t, L"EDIT", L"", WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, L, y, W - 2 * L, 166, (HMENU)IDC_FIX_LOG, WS_EX_CLIENTEDGE);
    SendMessageW(GetDlgItem(g_hMain, IDC_FIX_LOG), WM_SETFONT, reinterpret_cast<WPARAM>(g_fMono), TRUE);

    // Tabs 3, 1, 4, 5, 6
    CreateAdvancedBootControls();
    CreateFileManagerControls();
    CreateGuidedRecovery();
    CreateDiagnosticsControls();
    CreateUniversalBootControls();

    // Global Progress Bar & Cancel Button above Status Bar
    g_hProgress = CreateWindowExW(0, PROGRESS_CLASSW, nullptr, WS_CHILD | WS_VISIBLE | PBS_SMOOTH,
                                  24, rc.bottom - 52, W - 154, 18, g_hMain, (HMENU)IDC_GLOBAL_PROGRESS, g_hInst, nullptr);
    SendMessageW(g_hProgress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
    g_hCancelBtn = MkWnd(-1, L"BUTTON", L"Cancel", BS_PUSHBUTTON | WS_TABSTOP, W - 122, rc.bottom - 56, 98, 26, (HMENU)IDC_GLOBAL_CANCEL);
    EnableWindow(g_hCancelBtn, FALSE);

    g_hStatus = CreateWindowExW(0, STATUSCLASSNAMEW, L"Ready", WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
                                0, 0, 0, 0, g_hMain, (HMENU)IDC_STATUSBAR, g_hInst, nullptr);
    SendMessageW(g_hStatus, WM_SETFONT, reinterpret_cast<WPARAM>(g_fUi), TRUE);

    wchar_t wd[MAX_PATH] = {}; GetCurrentDirectoryW(MAX_PATH, wd);
    SetDlgItemTextW(g_hMain, IDC_IMG_PATH_EDIT, (std::wstring(wd) + L"\\boot.wim").c_str());

    ScanSystemSnapshot();
    PopulateGlobalTargetBar();
    RecoverySummary(BuildStartupHealthSummary());
    SetActiveTab(4);
}

// ================= ZERO-LEAK GDI PAINTING =================
static void PaintHeader(HWND hWnd, HDC hdc) {
    RECT rc; GetClientRect(hWnd, &rc);
    RECT hdr = {0, 0, rc.right, kHeaderH};
    FillRect(hdc, &hdr, g_brCanvas);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, CLR_TEXT_PRIMARY);
    HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, g_fTitle));
    TextOutW(hdc, 24, 6, L"StarBoot", 8);
    SelectObject(hdc, g_fUi);
    SetTextColor(hdc, CLR_TEXT_MUTED);
    const std::wstring sub = L"v" STARBOOT_VERSION_WSTR L" (" STARBOOT_ARCH_WSTR L")  \x00B7  Resilient Boot, Imaging, BSOD & File Rescue";
    TextOutW(hdc, 162, 16, sub.c_str(), static_cast<int>(sub.size()));

    // Admin pill (properly cleans up BOTH HBRUSH and HRGN!)
    const bool adm = IsAdmin_();
    RECT pill = {rc.right - 148, 12, rc.right - 24, 38};
    HBRUSH pillBrush = CreateSolidBrush(adm ? RGB(220,252,231) : RGB(254,226,226));
    HRGN rgn = CreateRoundRectRgn(pill.left, pill.top, pill.right, pill.bottom, 14, 14);
    FillRgn(hdc, rgn, pillBrush);
    DeleteObject(rgn);
    DeleteObject(pillBrush);

    SetTextColor(hdc, adm ? CLR_GOOD : CLR_BAD);
    SelectObject(hdc, g_fUiBold);
    const wchar_t* txt = adm ? L"ADMIN" : L"USER";
    DrawTextW(hdc, txt, -1, &pill, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    HPEN pen = CreatePen(PS_SOLID, 1, CLR_CARD_BORDER);
    HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
    MoveToEx(hdc, 0, kHeaderH - 1, nullptr); LineTo(hdc, rc.right, kHeaderH - 1);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);
    SelectObject(hdc, oldFont);
}

static void DrawNavBtn(LPDRAWITEMSTRUCT d) {
    int idx = static_cast<int>(static_cast<INT_PTR>(d->CtlID)) - IDC_NAV_BASE;
    if (idx < 0 || idx >= kNumTabs) return;
    bool active = (idx == g_curTab);
    bool hover = (d->itemState & ODS_HOTLIGHT) != 0;
    COLORREF bg = active ? CLR_ACCENT : (hover ? CLR_BTN_BG : CLR_CANVAS_BG);
    HBRUSH b = CreateSolidBrush(bg);
    FillRect(d->hDC, &d->rcItem, b);
    DeleteObject(b);
    if (!active) {
        HPEN pen = CreatePen(PS_SOLID, 1, CLR_BTN_BORDER);
        HPEN oldPen = static_cast<HPEN>(SelectObject(d->hDC, pen));
        HBRUSH oldBr = static_cast<HBRUSH>(SelectObject(d->hDC, GetStockObject(NULL_BRUSH)));
        Rectangle(d->hDC, d->rcItem.left, d->rcItem.top, d->rcItem.right, d->rcItem.bottom);
        SelectObject(d->hDC, oldBr);
        SelectObject(d->hDC, oldPen);
        DeleteObject(pen);
    }
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, active ? RGB(255,255,255) : CLR_TEXT_BODY);
    HFONT oldF = static_cast<HFONT>(SelectObject(d->hDC, g_fUiBold));
    RECT rc = d->rcItem;
    DrawTextW(d->hDC, kTabNames[idx], -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(d->hDC, oldF);
    if (d->itemState & ODS_FOCUS) { RECT f = d->rcItem; InflateRect(&f, -3, -3); DrawFocusRect(d->hDC, &f); }
}

static LRESULT HandleListDraw(LPARAM lParam) {
    auto* cd = reinterpret_cast<NMLVCUSTOMDRAW*>(lParam);
    switch (cd->nmcd.dwDrawStage) {
    case CDDS_PREPAINT: return CDRF_NOTIFYITEMDRAW;
    case CDDS_ITEMPREPAINT: {
        int item = static_cast<int>(cd->nmcd.dwItemSpec);
        cd->clrTextBk = (item % 2) ? CLR_ROW_ALT : CLR_CARD_BG;
        cd->clrText = CLR_TEXT_BODY;
        if (cd->nmcd.hdr.idFrom == IDC_FIX_LIST && item < static_cast<int>(g_fixes.size()) && g_fixes[item].problem)
            cd->clrText = CLR_WARN;
        return CDRF_NEWFONT;
    }
    }
    return CDRF_DODEFAULT;
}

static void OnCommand(WPARAM wp, LPARAM /*lp*/) {
    int id = LOWORD(wp), code = HIWORD(wp);
    if (id == IDC_GLOBAL_CANCEL) { CancelActiveAsyncTask(); return; }
    if (id == IDC_GLOBAL_RESCAN) {
        ScanSystemSnapshot();
        PopulateGlobalTargetBar();
        RecoverySummary(BuildStartupHealthSummary());
        SetStatus(L"System disks, volumes, SMART, and BitLocker rescanned");
        return;
    }
    if (id == IDC_GLOBAL_BL_GUARD) {
        BitLockerSuspendOneReboot(GetDlgItem(g_hMain, IDC_FIX_LOG), g_selectedWindowsDir);
        return;
    }
    if (id == IDC_GLOBAL_TARGET_CB && code == CBN_SELCHANGE) {
        LRESULT sel = SendMessageW(GetDlgItem(g_hMain, IDC_GLOBAL_TARGET_CB), CB_GETCURSEL, 0, 0);
        int cur = 0;
        for (const auto& v : g_sys.volumes) {
            if (!v.isWindows) continue;
            if (cur == sel) { g_selectedWindowsDir = v.windowsDir; SetStatus((L"Active target: " + g_selectedWindowsDir).c_str()); break; }
            ++cur;
        }
        return;
    }
    if (AdvancedBootCommand(id, code) || FileManagerCommand(id, code) ||
        GuidedRecoveryCommand(id, code) || DiagnosticsCommand(id, code) ||
        UniversalBootCommand(id, code)) return;

    HWND logImg = GetDlgItem(g_hMain, IDC_IMG_LOG);
    HWND logFix = GetDlgItem(g_hMain, IDC_FIX_LOG);
    wchar_t buf[1024] = {};

    switch (id) {
    case IDC_NAV_BASE: case IDC_NAV_BASE + 1: case IDC_NAV_BASE + 2:
    case IDC_NAV_BASE + 3: case IDC_NAV_BASE + 4: case IDC_NAV_BASE + 5: case IDC_NAV_BASE + 6:
        if (code == BN_CLICKED) {
            SetActiveTab(id - IDC_NAV_BASE);
            if (id == IDC_NAV_BASE + 3 && SendMessageW(BootCtl(IDC_ADV_ACTION), CB_GETCOUNT, 0, 0) == 0)
                SetBootPage(0);
        }
        break;
    // Boot Images
    case IDC_IMG_BROWSE_BTN:
        GetDlgItemTextW(g_hMain, IDC_IMG_PATH_EDIT, buf, 1024);
        BrowseFile(g_hMain, L"Boot images (*.wim;*.esd;*.swm;*.iso;*.vhd;*.vhdx)\0*.wim;*.esd;*.swm;*.iso;*.vhd;*.vhdx\0All files (*.*)\0*.*\0", buf, 1024);
        if (buf[0]) SetDlgItemTextW(g_hMain, IDC_IMG_PATH_EDIT, buf);
        break;
    case IDC_IMG_INFO_BTN: ImgDoInfo(logImg); break;
    case IDC_IMG_APPLY_BROWSE:
        BrowseFolder(g_hMain, buf, 1024);
        if (buf[0]) SetDlgItemTextW(g_hMain, IDC_IMG_APPLY_EDIT, buf);
        break;
    case IDC_IMG_APPLY_BTN: ImgDoApply(logImg); break;
    case IDC_IMG_CAP_BROWSE:
        BrowseFolder(g_hMain, buf, 1024);
        if (buf[0]) SetDlgItemTextW(g_hMain, IDC_IMG_CAP_DIR_EDIT, buf);
        break;
    case IDC_IMG_CAP_BTN: ImgDoCapture(logImg); break;
    case IDC_IMG_SPLIT_BTN: ImgDoSplitFat32(logImg); break;
    case IDC_IMG_CONVERT_BTN: ImgDoExportEsdToWim(logImg); break;
    case IDC_IMG_WINRE_INJECT_BTN: ImgInjectStarBootIntoWinRE(logImg); break;
    case IDC_IMG_REFRESH_BTN: {
        std::wstring img = GetCtlText(GetDlgItem(g_hMain, IDC_IMG_PATH_EDIT));
        size_t p = img.find_last_of(L"\\/");
        std::wstring dir = (p == std::wstring::npos) ? L"." : img.substr(0, p);
        ImgRefreshList(GetDlgItem(g_hMain, IDC_IMG_LIST), dir.c_str());
        break;
    }
    // Boot Fixer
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
        int ids[] = { IDC_BR_FIXMBR_CHK, IDC_BR_FIXBOOT_CHK, IDC_BR_SCANOS_CHK, IDC_BR_REBUILD_CHK };
        bool anyOff = false;
        for (int i = 0; i < 4; ++i)
            if (SendMessageW(GetDlgItem(g_hMain, ids[i]), BM_GETCHECK, 0, 0) != BST_CHECKED) anyOff = true;
        for (int i = 0; i < 4; ++i)
            SendMessageW(GetDlgItem(g_hMain, ids[i]), BM_SETCHECK, anyOff ? BST_CHECKED : BST_UNCHECKED, 0);
        break;
    }
    case IDC_BR_RUN_BTN: {
        struct { int id; const wchar_t* arg; } ops[] = {
            { IDC_BR_FIXMBR_CHK, L"/fixmbr" }, { IDC_BR_FIXBOOT_CHK, L"/fixboot" },
            { IDC_BR_SCANOS_CHK, L"/scanos" }, { IDC_BR_REBUILD_CHK, L"/rebuildbcd" },
        };
        std::wstring chained;
        bool hasRebuild = false;
        for (const auto& op : ops) {
            if (SendMessageW(GetDlgItem(g_hMain, op.id), BM_GETCHECK, 0, 0) != BST_CHECKED) continue;
            if (!chained.empty()) chained += L" & ";
            chained += std::wstring(L"bootrec.exe ") + op.arg;
            if (op.id == IDC_BR_REBUILD_CHK) hasRebuild = true;
        }
        if (chained.empty()) { MessageBoxW(g_hMain, L"Check at least one bootrec option first.", L"StarBoot", MB_ICONWARNING); break; }
        if (!IsAdmin_()) { MessageBoxW(g_hMain, L"bootrec requires Administrator / WinRE.", L"StarBoot", MB_ICONWARNING); break; }
        if (MessageBoxW(g_hMain, (L"Run async bootrec command(s)?\n\n" + chained).c_str(),
                        L"bootrec — Confirm", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) break;
        // Feed "A\r\n" to stdin if /rebuildbcd is checked so it never blocks forever waiting for console input!
        RunCommandAsync(logFix, L"cmd.exe /C \"" + chained + L"\"", L"BOOTREC", nullptr, hasRebuild ? "A\r\n" : "");
        break;
    }
    }
}

static void OnNotify(WPARAM /*wp*/, LPARAM lp) {
    auto* nm = reinterpret_cast<NMHDR*>(lp);
    if (AdvancedBootNotify(nm)) return;
    if (nm->code == NM_CUSTOMDRAW && (nm->idFrom == IDC_IMG_LIST || nm->idFrom == IDC_FIX_LIST ||
                                      nm->idFrom == IDC_DIAG_LIST || nm->idFrom == IDC_UB_LIST)) {
        SetWindowLongPtrW(g_hMain, DWLP_MSGRESULT, HandleListDraw(lp));
        return;
    }
    if (nm->idFrom == IDC_IMG_LIST && nm->code == NM_DBLCLK) {
        int i = ListView_GetNextItem(GetDlgItem(g_hMain, IDC_IMG_LIST), -1, LVNI_SELECTED);
        if (i >= 0 && static_cast<size_t>(i) < g_imgs.size())
            SetDlgItemTextW(g_hMain, IDC_IMG_PATH_EDIT, g_imgs[i].path.c_str());
    }
}

static void OnSize(int w, int h) {
    if (g_hStatus) SendMessageW(g_hStatus, WM_SIZE, 0, 0);
    if (g_hProgress) MoveWindow(g_hProgress, 24, h - 52, max(160, w - 154), 18, TRUE);
    if (g_hCancelBtn) MoveWindow(g_hCancelBtn, max(190, w - 122), h - 56, 98, 26, TRUE);
    LayoutFileManager(w, h);
    LayoutGuidedRecovery(w);
    const int stretchIds[] = {
        IDC_IMG_LIST, IDC_IMG_LOG, IDC_FIX_LIST, IDC_FIX_LOG,
        IDC_ADV_LIST, IDC_ADV_DETAILS, IDC_ADV_LOG,
        IDC_DIAG_LIST, IDC_DIAG_LOG, IDC_UB_LIST, IDC_UB_LOG
    };
    for (int id : stretchIds) {
        HWND c = GetDlgItem(g_hMain, id);
        if (!c) continue;
        RECT rc; GetWindowRect(c, &rc);
        MapWindowPoints(HWND_DESKTOP, g_hMain, reinterpret_cast<LPPOINT>(&rc), 2);
        int newW = max(200, static_cast<int>(w - rc.left - 24));
        SetWindowPos(c, nullptr, 0, 0, newW, rc.bottom - rc.top, SWP_NOMOVE | SWP_NOZORDER);
    }
}

// Self-contained BMP screenshot exporter for --shot <path.bmp> verification!
static bool SaveWindowScreenshotBmp(HWND hWnd, const std::wstring& path) {
    RECT rc = {};
    GetClientRect(hWnd, &rc);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return false;
    POINT origin = {0, 0};
    ClientToScreen(hWnd, &origin);
    RedrawWindow(hWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
    HDC wdc = GetDC(nullptr);
    HDC mdc = CreateCompatibleDC(wdc);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 24;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(mdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HBITMAP old = static_cast<HBITMAP>(SelectObject(mdc, bmp));
    if (!BitBlt(mdc, 0, 0, w, h, wdc, origin.x, origin.y, SRCCOPY)) {
        PrintWindow(hWnd, mdc, 0);
    }

    DWORD stride = ((w * 3 + 3) & ~3);
    DWORD imgBytes = stride * h;
    BITMAPFILEHEADER bfh = {};
    bfh.bfType = 0x4D42;
    bfh.bfOffBits = sizeof(bfh) + sizeof(BITMAPINFOHEADER);
    bfh.bfSize = bfh.bfOffBits + imgBytes;

    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    bool ok = false;
    if (f != INVALID_HANDLE_VALUE) {
        DWORD wr = 0;
        ok = WriteFile(f, &bfh, sizeof(bfh), &wr, nullptr) &&
             WriteFile(f, &bi.bmiHeader, sizeof(bi.bmiHeader), &wr, nullptr) &&
             WriteFile(f, bits, imgBytes, &wr, nullptr);
        CloseHandle(f);
    }
    SelectObject(mdc, old);
    DeleteObject(bmp);
    DeleteDC(mdc);
    ReleaseDC(nullptr, wdc);
    return ok;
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
        return 0;
    }
    case WM_DRAWITEM:
        if (wp >= IDC_NAV_BASE && wp < static_cast<WPARAM>(IDC_NAV_BASE + kNumTabs)) {
            DrawNavBtn(reinterpret_cast<LPDRAWITEMSTRUCT>(lp));
            return TRUE;
        }
        return FALSE;
    case WM_CTLCOLORSTATIC: {
        HDC hdc = reinterpret_cast<HDC>(wp);
        SetBkColor(hdc, CLR_CANVAS_BG);
        SetTextColor(hdc, CLR_TEXT_MUTED);
        return reinterpret_cast<LRESULT>(g_brCanvas);
    }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: {
        HDC hdc = reinterpret_cast<HDC>(wp);
        SetBkColor(hdc, CLR_INPUT_BG);
        SetTextColor(hdc, CLR_TEXT_PRIMARY);
        return reinterpret_cast<LRESULT>(g_brInput);
    }
    case WM_COMMAND: OnCommand(wp, lp); return 0;
    case WM_NOTIFY: {
        LRESULT result = 0;
        if (FileManagerNotify(reinterpret_cast<NMHDR*>(lp), result)) return result;
        OnNotify(wp, lp);
        return 0;
    }
    case WM_SIZE: OnSize(LOWORD(lp), HIWORD(lp)); return 0;
    case WM_APP + 3: if (g_curTab == 1) ShowFileManager(); return 0;
    case WM_APP + 4: RefreshFilePane(static_cast<int>(wp)); return 0;
    case WM_SB_LOG_LINE: {
        auto* txt = reinterpret_cast<wchar_t*>(lp);
        if (txt) {
            Log(reinterpret_cast<HWND>(wp), L"%s", txt);
            delete[] txt;
        }
        return 0;
    }
    case WM_SB_PROGRESS: {
        auto* st = reinterpret_cast<wchar_t*>(lp);
        SetProgressUi(static_cast<int>(wp), st);
        delete[] st;
        return 0;
    }
    case WM_SB_TASK_DONE: {
        auto* res = reinterpret_cast<AsyncTaskResult*>(lp);
        InterlockedExchange(&g_asyncBusy, 0);
        if (g_hCancelBtn) EnableWindow(g_hCancelBtn, FALSE);
        if (res) {
            if (res->onDone) res->onDone(res->exitCode, res->cancelled, res->output);
            delete res;
        }
        return 0;
    }
    case WM_SB_FILE_DONE: {
        auto* sum = reinterpret_cast<FileRescueSummary*>(lp);
        InterlockedExchange(&g_asyncBusy, 0);
        if (g_hCancelBtn) EnableWindow(g_hCancelBtn, FALSE);
        if (sum) {
            RefreshFilePane(sum->destPane);
            if (g_dualPane) RefreshFilePane(1 - sum->destPane);
            wchar_t msgBuf[256];
            swprintf(msgBuf, ARRAYSIZE(msgBuf),
                     L"%s: %llu copied, %llu failed, %llu links skipped, %llu SHA err, %llu bad blocks",
                     sum->cancelled ? L"Rescue cancelled" : L"Rescue complete",
                     static_cast<unsigned long long>(sum->filesCopied),
                     static_cast<unsigned long long>(sum->filesFailed),
                     static_cast<unsigned long long>(sum->linksSkipped),
                     static_cast<unsigned long long>(sum->shaFailures),
                     static_cast<unsigned long long>(sum->badBlocksRecovered));
            SetStatus(msgBuf);
            delete sum;
        }
        return 0;
    }
    case WM_DESTROY:
        CancelActiveAsyncTask();
        UnmountTemporaryEsps();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wp, lp);
}

static void EnableLightTitle(HWND hWnd) {
    typedef HRESULT (WINAPI *DwmSetAttrFn)(HWND, DWORD, LPCVOID, DWORD);
    HMODULE dw = LoadLibraryW(L"dwmapi.dll");
    if (!dw) return;
    auto fn = reinterpret_cast<DwmSetAttrFn>(GetProcAddress(dw, "DwmSetWindowAttribute"));
    if (fn) { BOOL dark = FALSE; fn(hWnd, 20, &dark, sizeof(dark)); }
    FreeLibrary(dw);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR cmdLine, int nShow) {
    InstallCrashHandler();
    InitAsyncSupport();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES | ICC_PROGRESS_CLASS};
    InitCommonControlsEx(&icc);

    std::wstring args = cmdLine ? cmdLine : L"";
    std::wstring shotPath;
    int shotTab = -1;
    bool selfTest = (args.find(L"--self-test") != std::wstring::npos);
    size_t sp = args.find(L"--shot ");
    if (sp != std::wstring::npos) {
        shotPath = starboot::TrimW(args.substr(sp + 7));
        if (!shotPath.empty() && shotPath.front() == L'"' && shotPath.back() == L'"')
            shotPath = shotPath.substr(1, shotPath.size() - 2);
    }
    size_t tp = args.find(L"--tab ");
    if (tp != std::wstring::npos) shotTab = _wtoi(args.substr(tp + 6).c_str());

    g_hInst = hInst;
    MakeFonts();
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wc.hbrBackground = g_brCanvas;
    wc.lpszClassName = L"StarBootWnd";
    RegisterClassExW(&wc);

    int wx = shotPath.empty() ? CW_USEDEFAULT : 20;
    int wy = shotPath.empty() ? CW_USEDEFAULT : 20;
    HWND hWnd = CreateWindowExW(0, L"StarBootWnd", STARBOOT_APP_TITLE,
                                WS_OVERLAPPEDWINDOW, wx, wy, 1200, 820,
                                nullptr, nullptr, hInst, nullptr);
    EnableLightTitle(hWnd);
    ShowWindow(hWnd, nShow);
    UpdateWindow(hWnd);

    ImgRefreshList(GetDlgItem(hWnd, IDC_IMG_LIST), L".");
    SetStatus(L"Ready \u2014 StarBoot v" STARBOOT_VERSION_WSTR L" (" STARBOOT_ARCH_WSTR L")");
    Log(GetDlgItem(hWnd, IDC_IMG_LOG), L"StarBoot v%s (%s) ready. Async DISM imaging with /Verify, Split-WIM & WinRE injection.", STARBOOT_VERSION_WSTR, STARBOOT_ARCH_WSTR);
    Log(GetDlgItem(hWnd, IDC_FIX_LOG), L"StarBoot Boot Fixer ready. Select Target OS above and click Scan Target.");
    Log(GetDlgItem(hWnd, IDC_DIAG_LOG), L"Offline 0x7B, Driver Quarantine & Native BSOD Analyzer ready (zero WinDbg required).");
    Log(GetDlgItem(hWnd, IDC_UB_LOG), L"Universal Boot ready: scan all partitions for Windows, Linux/GRUB/systemd-boot, rEFInd, OpenCore, Clover, Ventoy, EFISTUB kernels, VHDX, WIM & Legacy XP/GRUB4DOS.");

    if (shotTab >= 0 && shotTab < kNumTabs) SetActiveTab(shotTab);
    if (!shotPath.empty() || selfTest) {
        MSG m;
        ULONGLONG until = GetTickCount64() + 500;
        while (GetTickCount64() < until) {
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&m);
                DispatchMessageW(&m);
            }
            Sleep(15);
        }
        if (!shotPath.empty()) SaveWindowScreenshotBmp(hWnd, shotPath);
        DestroyWindow(hWnd);
        CoUninitialize();
        return 0;
    }

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0)) {
        if (FileManagerKey(m)) continue;
        if (IsDialogMessageW(hWnd, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    CoUninitialize();
    return static_cast<int>(m.wParam);
}
