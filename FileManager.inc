// FileManager.inc — Upgraded Tab 1 ("File Manager"):
//   - Async long-path (\\?\) recursive file/folder rescue worker (replaces synchronous SHFileOperationW)
//   - Reparse-point / junction safety (never loops on Documents and Settings / Application Data)
//   - Bad-Sector Rescue mode (chunk retry + skip-and-log for failing HDDs/SSDs)
//   - Optional SHA-256 post-copy verification
//   - Drive, unlettered ESP, and Volume Shadow Copy (VSS) quick-picker dropdown
#pragma once

enum {
    FM_LEFT = 2200, FM_RIGHT = 2210,
    FM_CAPTION = 0, FM_PATH, FM_GO, FM_UP, FM_LIST,
    FM_DUAL = 2220, FM_COPY_OTHER, FM_COPY, FM_PASTE, FM_RENAME, FM_DELETE,
    FM_NEW, FM_REFRESH, FM_BROWSE,
    FM_VOL_PICKER, FM_VERIFY_SHA, FM_RESCUE_MODE
};

struct FilePaneItem {
    std::wstring name;
    WIN32_FIND_DATAW data;
};

struct FilePane {
    std::wstring directory;
    std::vector<FilePaneItem> items;
    bool available = false;
};

static FilePane g_filePanes[2];
static bool g_dualPane = false;
static int g_activePane = 0;
static std::wstring g_fileClipboard;
static std::vector<std::wstring> g_fmVolumeRoots;

static HWND FileControl(int id) { return GetDlgItem(g_hMain, id); }
static int PaneId(int pane, int field) { return (pane == 0 ? FM_LEFT : FM_RIGHT) + field; }
static HWND PaneControl(int pane, int field) { return FileControl(PaneId(pane, field)); }

static std::wstring JoinFilePath(const std::wstring& parent, const std::wstring& name) {
    if (name.empty()) return parent;
    return parent + (!parent.empty() && parent.back() == L'\\' ? L"" : L"\\") + name;
}

static int PaneSelection(int pane) {
    return ListView_GetNextItem(PaneControl(pane, FM_LIST), -1, LVNI_SELECTED);
}

static void PopulateFileManagerVolumes() {
    HWND cb = FileControl(FM_VOL_PICKER);
    if (!cb) return;
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    g_fmVolumeRoots.clear();

    for (const auto& v : g_sys.volumes) {
        std::wstring root = v.mountPoint.empty() ? v.volumeGuid : v.mountPoint;
        std::wstring label = v.mountPoint.empty() ? L"[Unmounted] " : v.mountPoint + L" ";
        if (!v.label.empty()) label += v.label + L" ";
        if (!v.fs.empty()) label += L"(" + v.fs + L") ";
        if (v.isEsp) label += L"[ESP] ";
        if (v.isWindows) label += L"[Windows] ";
        if (v.isBitLockerLocked) label += L"[BitLocker LOCKED] ";
        else if (v.isBitLocker) label += L"[BitLocker] ";
        if (v.totalBytes > 0) label += HumanSize(v.freeBytes) + L" free";
        SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        g_fmVolumeRoots.push_back(root);
    }
    for (size_t i = 0; i < g_sys.vssCopies.size(); ++i) {
        std::wstring label = L"[Shadow Copy #" + std::to_wstring(i + 1) + L"] " + g_sys.vssCopies[i];
        SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        g_fmVolumeRoots.push_back(g_sys.vssCopies[i]);
    }
    if (!g_fmVolumeRoots.empty()) SendMessageW(cb, CB_SETCURSEL, 0, 0);
}

static void UpdateFileActions() {
    const int index = PaneSelection(g_activePane);
    const auto& pane = g_filePanes[g_activePane];
    const bool selected = pane.available && index >= 0 && static_cast<size_t>(index) < pane.items.size();
    for (int id : {FM_COPY, FM_RENAME, FM_DELETE}) EnableWindow(FileControl(id), selected);
    const auto& other = g_filePanes[1 - g_activePane];
    EnableWindow(FileControl(FM_COPY_OTHER), g_dualPane && selected && other.available &&
                 _wcsicmp(pane.directory.c_str(), other.directory.c_str()) != 0);
    SetWindowTextW(FileControl(FM_COPY_OTHER), g_activePane == 0 ? L"Copy to right \x2192" : L"\x2190 Copy to left");
    EnableWindow(FileControl(FM_PASTE), pane.available && !g_fileClipboard.empty());
    EnableWindow(FileControl(FM_NEW), pane.available);
    for (int side = 0; side < 2; ++side) {
        const auto& view = g_filePanes[side];
        const std::wstring name = g_dualPane ? (side == 0 ? L"Left folder" : L"Right folder") : L"Current folder";
        const auto count = view.available ? std::to_wstring(view.items.size()) + L" items" : L"Folder unavailable";
        const std::wstring caption = name + (g_dualPane && side == g_activePane ? L" (active)" : L"") + L"   \x00B7   " + count;
        SetWindowTextW(PaneControl(side, FM_CAPTION), caption.c_str());
    }
}

static void ActivateFilePane(int pane) {
    g_activePane = pane;
    UpdateFileActions();
}

static void RefreshFilePane(int pane) {
    auto& state = g_filePanes[pane];
    HWND list = PaneControl(pane, FM_LIST);
    const int selected = PaneSelection(pane);
    const auto saved = selected >= 0 && static_cast<size_t>(selected) < state.items.size()
        ? state.items[selected].name : std::wstring();
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(list);
    state.items.clear();
    SetWindowTextW(PaneControl(pane, FM_PATH), state.directory.c_str());

    const std::wstring searchPath = starboot::ToExtendedPathW(JoinFilePath(state.directory, L"*"));
    WIN32_FIND_DATAW file = {};
    HANDLE iterator = FindFirstFileW(searchPath.c_str(), &file);
    state.available = (iterator != INVALID_HANDLE_VALUE);
    if (!state.available) {
        const DWORD error = GetLastError();
        state.available = (error == ERROR_FILE_NOT_FOUND) && DirExistsW(starboot::ToExtendedPathW(state.directory).c_str());
    } else {
        do {
            if (wcscmp(file.cFileName, L".") && wcscmp(file.cFileName, L".."))
                state.items.push_back({file.cFileName, file});
        } while (FindNextFileW(iterator, &file));
        state.available = (GetLastError() == ERROR_NO_MORE_FILES);
        FindClose(iterator);
    }
    std::sort(state.items.begin(), state.items.end(), [](const FilePaneItem& left, const FilePaneItem& right) {
        const bool directory = (left.data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (directory != ((right.data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)) return directory;
        return StrCmpLogicalW(left.name.c_str(), right.name.c_str()) < 0;
    });
    for (size_t index = 0; index < state.items.size(); ++index) {
        auto& item = state.items[index];
        LVITEMW row = {};
        row.mask = LVIF_TEXT;
        row.iItem = static_cast<int>(index);
        row.pszText = const_cast<wchar_t*>(item.name.c_str());
        ListView_InsertItem(list, &row);
        std::wstring size = (item.data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ? L"<Link>" :
            (item.data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? L"Folder" :
            HumanSize((static_cast<ULONGLONG>(item.data.nFileSizeHigh) << 32) | item.data.nFileSizeLow);
        ListView_SetItemText(list, row.iItem, 1, &size[0]);
        FILETIME local;
        SYSTEMTIME time;
        if (FileTimeToLocalFileTime(&item.data.ftLastWriteTime, &local) && FileTimeToSystemTime(&local, &time)) {
            wchar_t stamp[40];
            swprintf(stamp, ARRAYSIZE(stamp), L"%04u-%02u-%02u %02u:%02u", time.wYear, time.wMonth,
                     time.wDay, time.wHour, time.wMinute);
            ListView_SetItemText(list, row.iItem, 2, stamp);
        }
        if (item.name == saved) ListView_SetItemState(list, row.iItem, LVIS_SELECTED, LVIS_SELECTED);
    }
    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, nullptr, TRUE);
    UpdateFileActions();
}

static void NavigateFilePane(int pane, const std::wstring& path) {
    if (path.empty()) return;
    std::wstring target = path;
    // Allow \\?\GLOBALROOT\... (VSS) and \\?\Volume{...}\ directly without GetFullPathName mangling!
    if (target.compare(0, 4, L"\\\\?\\") != 0) {
        DWORD length = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
        if (!length) return;
        std::wstring full(length, L'\0');
        const DWORD written = GetFullPathNameW(path.c_str(), length, &full[0], nullptr);
        if (!written || written >= length) return;
        full.resize(written);
        if (!PathIsRootW(full.c_str()) && full.back() == L'\\') full.pop_back();
        target = full;
    }
    if (!DirExistsW(starboot::ToExtendedPathW(target).c_str())) {
        SetStatus(L"Folder not found or inaccessible");
        return;
    }
    g_filePanes[pane].directory = target;
    ActivateFilePane(pane);
    RefreshFilePane(pane);
}

static void LayoutFileManager(int width, int height) {
    if (!FileControl(FM_DUAL)) return;
    const int margin = 24;
    const bool wide = width >= 700;
    const int total = max(300, width - 2 * margin);
    int buttonX = margin;
    int buttonY = kHeaderH + 46;
    for (const int id : {FM_VOL_PICKER, FM_DUAL, FM_BROWSE, FM_REFRESH, FM_NEW, FM_COPY, FM_PASTE,
                         FM_RENAME, FM_DELETE, FM_COPY_OTHER, FM_VERIFY_SHA, FM_RESCUE_MODE}) {
        if (id == FM_COPY_OTHER && !g_dualPane) continue;
        HWND button = FileControl(id);
        if (!button) continue;
        RECT bounds;
        GetWindowRect(button, &bounds);
        const int buttonWidth = bounds.right - bounds.left;
        if (buttonX != margin && buttonX + buttonWidth > margin + total) {
            buttonX = margin;
            buttonY += 38;
        }
        SetWindowPos(button, nullptr, buttonX, buttonY, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        buttonX += buttonWidth + 6;
    }
    const int top = buttonY + 42;
    const int paneWidth = g_dualPane && wide ? (total - 12) / 2 : total;
    const int area = max(240, height - top - 56);
    const int paneHeight = g_dualPane && !wide ? (area - 12) / 2 : area;
    for (int side = 0; side < 2; ++side) {
        const int x = margin + (wide && side ? paneWidth + 12 : 0);
        const int y = top + (!wide && side ? paneHeight + 12 : 0);
        MoveWindow(PaneControl(side, FM_CAPTION), x, y, paneWidth, 22, TRUE);
        MoveWindow(PaneControl(side, FM_PATH), x, y + 25, paneWidth - 95, 29, TRUE);
        MoveWindow(PaneControl(side, FM_GO), x + paneWidth - 90, y + 24, 42, 30, TRUE);
        MoveWindow(PaneControl(side, FM_UP), x + paneWidth - 43, y + 24, 43, 30, TRUE);
        HWND list = PaneControl(side, FM_LIST);
        MoveWindow(list, x, y + 60, paneWidth, paneHeight - 60, TRUE);
        ListView_SetColumnWidth(list, 0, max(100, paneWidth - 224));
        ListView_SetColumnWidth(list, 1, 78);
        ListView_SetColumnWidth(list, 2, 124);
    }
}

static void ShowFileManager() {
    PopulateFileManagerVolumes();
    for (int field = FM_CAPTION; field <= FM_LIST; ++field)
        ShowWindow(PaneControl(1, field), g_dualPane ? SW_SHOW : SW_HIDE);
    ShowWindow(FileControl(FM_COPY_OTHER), g_dualPane ? SW_SHOW : SW_HIDE);
    RECT client;
    GetClientRect(g_hMain, &client);
    LayoutFileManager(client.right, client.bottom);
    RefreshFilePane(0);
    if (g_dualPane) RefreshFilePane(1);
}

static void CreateFileManagerControls() {
    auto control = [](const wchar_t* type, const wchar_t* label, DWORD style, int x, int width,
                      int id, const wchar_t* tip = nullptr, int h = 32) {
        HWND window = MkWnd(1, type, label, style, x, kHeaderH + 46, width, h, (HMENU)(INT_PTR)id);
        if (tip) BootTip(window, tip);
        return window;
    };
    control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 24, 240, FM_VOL_PICKER,
            L"Jump to any mounted drive, unmounted ESP, or Volume Shadow Copy snapshot.", 240);
    control(L"BUTTON", L"Dual pane", BS_AUTOCHECKBOX | WS_TABSTOP, 270, 88, FM_DUAL,
            L"Show two independent folders side by side.");
    control(L"BUTTON", L"Browse\x2026", WS_TABSTOP, 364, 72, FM_BROWSE, L"Choose a folder for the active pane.");
    control(L"BUTTON", L"Refresh", WS_TABSTOP, 442, 68, FM_REFRESH, L"Reload the active folder.");
    control(L"BUTTON", L"New folder", WS_TABSTOP, 516, 86, FM_NEW, L"Create a folder here.");
    control(L"BUTTON", L"Copy", WS_TABSTOP, 608, 54, FM_COPY, L"Mark selected item for copy.");
    control(L"BUTTON", L"Paste", WS_TABSTOP, 668, 54, FM_PASTE, L"Resilient async copy into active folder.");
    control(L"BUTTON", L"Rename", WS_TABSTOP, 728, 68, FM_RENAME, L"Rename selected item (F2).");
    control(L"BUTTON", L"Delete", WS_TABSTOP, 802, 60, FM_DELETE, L"Review and delete selected item.");
    control(L"BUTTON", L"Copy to right \x2192", WS_TABSTOP, 868, 128, FM_COPY_OTHER,
            L"Async long-path copy into the opposite pane without overwriting existing files.");
    control(L"BUTTON", L"Verify SHA-256", BS_AUTOCHECKBOX | WS_TABSTOP, 24, 122, FM_VERIFY_SHA,
            L"Compute and verify SHA-256 checksums for every copied file.");
    control(L"BUTTON", L"Bad-Sector Rescue", BS_AUTOCHECKBOX | WS_TABSTOP, 152, 144, FM_RESCUE_MODE,
            L"Retry unreadable disk sectors and skip/zero bad blocks instead of aborting rescue.");
    for (int side = 0; side < 2; ++side) {
        control(L"STATIC", L"", SS_LEFT, 24, 200, PaneId(side, FM_CAPTION));
        HWND path = control(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL | WS_BORDER, 24, 200,
                            PaneId(side, FM_PATH), L"Type a folder path (including \\\\?\\ or Shadow Copy paths) and press Enter.");
        SendMessageW(path, EM_LIMITTEXT, 32766, 0);
        control(L"BUTTON", L"Go", WS_TABSTOP, 24, 42, PaneId(side, FM_GO), L"Open the path in this pane.");
        control(L"BUTTON", L"Up", WS_TABSTOP, 24, 43, PaneId(side, FM_UP), L"Open the parent folder.");
        MkList(1, PaneId(side, FM_LIST), 24, 220, 300, 300);
        HWND list = PaneControl(side, FM_LIST);
        SetWindowLongPtrW(list, GWL_STYLE, GetWindowLongPtrW(list, GWL_STYLE) | WS_TABSTOP | LVS_EDITLABELS | LVS_SINGLESEL);
        ListView_SetExtendedListViewStyleEx(list, LVS_EX_INFOTIP, LVS_EX_INFOTIP);
        AddCol(list, L"Name", 120, 0);
        AddCol(list, L"Size", 78, 1);
        AddCol(list, L"Modified", 124, 2);
        wchar_t start[MAX_PATH] = {};
        const DWORD length = GetCurrentDirectoryW(ARRAYSIZE(start), start);
        if (length && length < ARRAYSIZE(start)) g_filePanes[side].directory = start;
    }
}

static std::wstring SelectedFilePath(int pane) {
    const int index = PaneSelection(pane);
    const auto& state = g_filePanes[pane];
    return state.available && index >= 0 && static_cast<size_t>(index) < state.items.size()
        ? JoinFilePath(state.directory, state.items[index].name) : L"";
}

static void OpenPaneItem(int pane) {
    const auto path = SelectedFilePath(pane);
    if (path.empty()) return;
    if (DirExistsW(starboot::ToExtendedPathW(path).c_str())) NavigateFilePane(pane, path);
    else if ((INT_PTR)ShellExecuteW(g_hMain, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32)
        SetStatus(L"Windows could not open this file");
}

// ============================================================================
// Resilient Async Long-Path File Rescue Worker (SHA-256 + Bad-Sector Rescue)
// ============================================================================
struct FileRescueJob {
    std::wstring source;
    std::wstring destDir;
    int destPane = 0;
    bool verifySha = false;
    bool badSectorRescue = false;
};

struct FileRescueSummary {
    int destPane = 0;
    uint64_t filesCopied = 0;
    uint64_t filesFailed = 0;
    uint64_t linksSkipped = 0;
    uint64_t shaFailures = 0;
    uint64_t badBlocksRecovered = 0;
    bool cancelled = false;
};

static std::wstring MakeUniqueDestPath(const std::wstring& destDir, const std::wstring& baseName) {
    std::wstring cand = JoinFilePath(destDir, baseName);
    if (!FileExistsW(starboot::ToExtendedPathW(cand).c_str())) return cand;
    size_t dot = baseName.find_last_of(L'.');
    std::wstring stem = (dot == std::wstring::npos) ? baseName : baseName.substr(0, dot);
    std::wstring ext  = (dot == std::wstring::npos) ? L"" : baseName.substr(dot);
    for (int n = 2; n < 10000; ++n) {
        cand = JoinFilePath(destDir, stem + L" (" + std::to_wstring(n) + L")" + ext);
        if (!FileExistsW(starboot::ToExtendedPathW(cand).c_str())) return cand;
    }
    return cand;
}

static bool CopySingleFileResilient(const std::wstring& srcPath, const std::wstring& dstPath,
                                    bool verifySha, bool badSectorRescue, FileRescueSummary& sum) {
    const std::wstring xSrc = starboot::ToExtendedPathW(srcPath);
    const std::wstring xDst = starboot::ToExtendedPathW(dstPath);

    HANDLE hIn = CreateFileW(xSrc.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (hIn == INVALID_HANDLE_VALUE) { ++sum.filesFailed; return false; }

    LARGE_INTEGER fsize = {};
    GetFileSizeEx(hIn, &fsize);

    HANDLE hOut = CreateFileW(xDst.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hOut == INVALID_HANDLE_VALUE) {
        CloseHandle(hIn);
        ++sum.filesFailed;
        return false;
    }

    const size_t kChunk = 256 * 1024;
    std::vector<uint8_t> buf(kChunk);
    starboot::Sha256 srcSha;
    LONGLONG offset = 0;
    bool ok = true;

    while (offset < fsize.QuadPart) {
        if (InterlockedCompareExchange(&g_asyncCancel, 0, 0) != 0) {
            sum.cancelled = true;
            ok = false;
            break;
        }
        const DWORD want = static_cast<DWORD>(min<LONGLONG>(static_cast<LONGLONG>(kChunk), fsize.QuadPart - offset));
        DWORD got = 0;
        BOOL rdOk = ReadFile(hIn, buf.data(), want, &got, nullptr);
        if (!rdOk || got == 0) {
            if (!badSectorRescue) { ok = false; break; }
            // Bad-Sector Rescue: step through in 4KB sectors, retrying each 3x, zero-filling unreadable blocks
            DWORD rescued = 0;
            while (rescued < want) {
                DWORD blk = min<DWORD>(4096, want - rescued);
                LARGE_INTEGER pos; pos.QuadPart = offset + rescued;
                bool blkOk = false;
                for (int retry = 0; retry < 3 && !blkOk; ++retry) {
                    SetFilePointerEx(hIn, pos, nullptr, FILE_BEGIN);
                    DWORD r2 = 0;
                    if (ReadFile(hIn, buf.data() + rescued, blk, &r2, nullptr) && r2 > 0) {
                        blkOk = true;
                        blk = r2;
                    } else Sleep(15);
                }
                if (!blkOk) {
                    std::memset(buf.data() + rescued, 0, blk);
                    ++sum.badBlocksRecovered;
                }
                rescued += blk;
            }
            got = rescued;
            LARGE_INTEGER nextPos; nextPos.QuadPart = offset + got;
            SetFilePointerEx(hIn, nextPos, nullptr, FILE_BEGIN);
        }
        if (verifySha) srcSha.Update(buf.data(), got);
        DWORD written = 0;
        if (!WriteFile(hOut, buf.data(), got, &written, nullptr) || written != got) {
            ok = false;
            break;
        }
        offset += got;
        if (fsize.QuadPart > 1024 * 1024) {
            int pct = static_cast<int>((offset * 100) / fsize.QuadPart);
            PostProgressUpdate(pct, L"Copying (" + std::to_wstring(pct) + L"%)...");
        }
    }

    FILETIME ct = {}, at = {}, wt = {};
    if (ok && GetFileTime(hIn, &ct, &at, &wt)) SetFileTime(hOut, &ct, &at, &wt);
    FlushFileBuffers(hOut);
    CloseHandle(hOut);
    CloseHandle(hIn);

    if (!ok) {
        DeleteFileW(xDst.c_str());
        if (!sum.cancelled) ++sum.filesFailed;
        return false;
    }

    if (verifySha) {
        const std::string expected = starboot::Sha256::ToHex(srcSha.Final());
        const std::string actual = HashFileSha256(dstPath);
        if (actual != expected) {
            ++sum.shaFailures;
            return false;
        }
    }
    ++sum.filesCopied;
    return true;
}

static void CopyTreeResilient(const std::wstring& srcPath, const std::wstring& dstPath,
                              bool verifySha, bool badSectorRescue, FileRescueSummary& sum) {
    if (InterlockedCompareExchange(&g_asyncCancel, 0, 0) != 0) { sum.cancelled = true; return; }
    const std::wstring xSrc = starboot::ToExtendedPathW(srcPath);
    const DWORD attr = GetFileAttributesW(xSrc.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) { ++sum.filesFailed; return; }
    // Explicit reparse-point safety: NEVER traverse junctions/symlinks!
    if (attr & FILE_ATTRIBUTE_REPARSE_POINT) { ++sum.linksSkipped; return; }
    if (!(attr & FILE_ATTRIBUTE_DIRECTORY)) {
        CopySingleFileResilient(srcPath, dstPath, verifySha, badSectorRescue, sum);
        return;
    }

    const std::wstring xDst = starboot::ToExtendedPathW(dstPath);
    CreateDirectoryW(xDst.c_str(), nullptr);
    WIN32_FIND_DATAW fd = {};
    HANDLE h = FindFirstFileW((xSrc + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if (InterlockedCompareExchange(&g_asyncCancel, 0, 0) != 0) { sum.cancelled = true; break; }
        CopyTreeResilient(JoinFilePath(srcPath, fd.cFileName),
                          JoinFilePath(dstPath, fd.cFileName),
                          verifySha, badSectorRescue, sum);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static DWORD WINAPI FileRescueThread(LPVOID param) {
    std::unique_ptr<FileRescueJob> job(static_cast<FileRescueJob*>(param));
    auto* sum = new FileRescueSummary();
    sum->destPane = job->destPane;

    PostProgressUpdate(-1, L"Starting resilient file rescue...");
    size_t slash = job->source.find_last_of(L"\\/");
    std::wstring base = (slash == std::wstring::npos) ? job->source : job->source.substr(slash + 1);
    std::wstring dstRoot = MakeUniqueDestPath(job->destDir, base);
    CopyTreeResilient(job->source, dstRoot, job->verifySha, job->badSectorRescue, *sum);

    PostProgressUpdate(sum->cancelled ? 0 : 100, L"");
    PostMessageW(g_hMain, WM_SB_FILE_DONE, 0, reinterpret_cast<LPARAM>(sum));
    return 0;
}

static void CopyIntoPane(const std::wstring& source, int destination) {
    const auto& target = g_filePanes[destination].directory;
    if (source.empty() || !FileExistsW(starboot::ToExtendedPathW(source).c_str()) ||
        !DirExistsW(starboot::ToExtendedPathW(target).c_str())) {
        SetStatus(L"Source or destination is unavailable");
        return;
    }
    const auto prefix = JoinFilePath(source, L"");
    if (DirExistsW(starboot::ToExtendedPathW(source).c_str()) &&
        (_wcsicmp(source.c_str(), target.c_str()) == 0 ||
         _wcsnicmp(target.c_str(), prefix.c_str(), prefix.size()) == 0)) {
        SetStatus(L"Choose a destination outside the source folder");
        return;
    }
    if (InterlockedCompareExchange(&g_asyncBusy, 1, 0) != 0) {
        MessageBoxW(g_hMain, L"Wait for the active operation to complete or click Cancel.", L"StarBoot", MB_ICONINFORMATION);
        return;
    }
    InterlockedExchange(&g_asyncCancel, 0);
    if (g_hCancelBtn) EnableWindow(g_hCancelBtn, TRUE);

    auto* job = new FileRescueJob();
    job->source = source;
    job->destDir = target;
    job->destPane = destination;
    job->verifySha = SendMessageW(FileControl(FM_VERIFY_SHA), BM_GETCHECK, 0, 0) == BST_CHECKED;
    job->badSectorRescue = SendMessageW(FileControl(FM_RESCUE_MODE), BM_GETCHECK, 0, 0) == BST_CHECKED;

    HANDLE th = CreateThread(nullptr, 0, FileRescueThread, job, 0, nullptr);
    if (!th) {
        delete job;
        InterlockedExchange(&g_asyncBusy, 0);
        if (g_hCancelBtn) EnableWindow(g_hCancelBtn, FALSE);
        SetStatus(L"Failed to start copy worker");
        return;
    }
    CloseHandle(th);
}

static void DeletePaneItem(const std::wstring& path) {
    if (path.empty()) return;
    const auto prompt = L"Delete this item? Windows may delete it permanently if the Recycle Bin is unavailable.\n\n" + path;
    if (MessageBoxW(g_hMain, prompt.c_str(), L"Delete item", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
    const std::wstring from = path + L'\0';
    SHFILEOPSTRUCTW operation = {};
    operation.hwnd = g_hMain;
    operation.wFunc = FO_DELETE;
    operation.pFrom = from.c_str();
    operation.fFlags = FOF_ALLOWUNDO;
    const int result = SHFileOperationW(&operation);
    RefreshFilePane(g_activePane);
    SetStatus(operation.fAnyOperationsAborted ? L"Delete cancelled" : result ? L"Delete failed" : L"Item deleted");
}

static bool FileManagerCommand(int id, int notification) {
    if (id == FM_VOL_PICKER && notification == CBN_SELCHANGE) {
        LRESULT idx = SendMessageW(FileControl(FM_VOL_PICKER), CB_GETCURSEL, 0, 0);
        if (idx >= 0 && static_cast<size_t>(idx) < g_fmVolumeRoots.size()) {
            std::wstring root = g_fmVolumeRoots[idx];
            // If it's an unmounted ESP volume GUID, offer to navigate via auto-mount or GUID path
            if (root.compare(0, 10, L"\\\\?\\Volume") == 0 && IsMountedEsp(root)) {
                std::wstring letter = EnsureEspMountedLetter(root);
                if (!letter.empty()) root = letter;
            }
            NavigateFilePane(g_activePane, root);
        }
        return true;
    }
    for (int pane = 0; pane < 2; ++pane) {
        if (id == PaneId(pane, FM_PATH) && notification == EN_SETFOCUS) { ActivateFilePane(pane); return true; }
        if (id == PaneId(pane, FM_GO)) {
            NavigateFilePane(pane, GetCtlText(PaneControl(pane, FM_PATH)));
            return true;
        }
        if (id == PaneId(pane, FM_UP)) {
            auto path = g_filePanes[pane].directory;
            if (!path.empty() && !PathIsRootW(path.c_str()) && PathRemoveFileSpecW(&path[0])) {
                path.resize(wcslen(path.c_str()));
                NavigateFilePane(pane, path);
            }
            return true;
        }
    }
    const int pane = g_activePane;
    switch (id) {
    case FM_DUAL:
        g_dualPane = SendMessageW(FileControl(id), BM_GETCHECK, 0, 0) == BST_CHECKED;
        if (!g_dualPane) g_activePane = 0;
        ShowFileManager();
        return true;
    case FM_COPY_OTHER: if (g_dualPane) CopyIntoPane(SelectedFilePath(pane), 1 - pane); return true;
    case FM_COPY:
        g_fileClipboard = SelectedFilePath(pane);
        if (!g_fileClipboard.empty()) SetStatus(L"Copied to StarBoot clipboard");
        UpdateFileActions();
        return true;
    case FM_PASTE: CopyIntoPane(g_fileClipboard, pane); return true;
    case FM_RENAME: {
        const int index = PaneSelection(pane);
        if (index >= 0) { SetFocus(PaneControl(pane, FM_LIST)); ListView_EditLabel(PaneControl(pane, FM_LIST), index); }
        return true;
    }
    case FM_DELETE: DeletePaneItem(SelectedFilePath(pane)); return true;
    case FM_NEW: {
        for (int number = 1; number < 10000; ++number) {
            const auto name = number == 1 ? L"New folder" : L"New folder (" + std::to_wstring(number) + L")";
            if (!CreateDirectoryW(starboot::ToExtendedPathW(JoinFilePath(g_filePanes[pane].directory, name)).c_str(), nullptr)) {
                if (GetLastError() == ERROR_ALREADY_EXISTS) continue;
                SetStatus(L"Could not create the folder");
                break;
            }
            RefreshFilePane(pane);
            const auto& items = g_filePanes[pane].items;
            for (size_t i = 0; i < items.size(); ++i) if (items[i].name == name) {
                HWND list = PaneControl(pane, FM_LIST);
                SetFocus(list);
                ListView_SetItemState(list, static_cast<int>(i), LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                ListView_EnsureVisible(list, static_cast<int>(i), FALSE);
                ListView_EditLabel(list, static_cast<int>(i));
                break;
            }
            break;
        }
        return true;
    }
    case FM_REFRESH: RefreshFilePane(pane); return true;
    case FM_BROWSE: {
        wchar_t path[MAX_PATH] = {};
        BrowseFolder(g_hMain, path, ARRAYSIZE(path));
        if (path[0]) NavigateFilePane(pane, path);
        return true;
    }
    default: return false;
    }
}

static bool FileManagerNotify(NMHDR* notice, LRESULT& result) {
    int pane;
    if (notice->idFrom == static_cast<UINT_PTR>(PaneId(0, FM_LIST))) pane = 0;
    else if (notice->idFrom == static_cast<UINT_PTR>(PaneId(1, FM_LIST))) pane = 1;
    else return false;
    switch (notice->code) {
    case NM_SETFOCUS:
    case NM_CLICK: ActivateFilePane(pane); break;
    case LVN_ITEMCHANGED: UpdateFileActions(); break;
    case NM_DBLCLK: ActivateFilePane(pane); OpenPaneItem(pane); break;
    case LVN_KEYDOWN: {
        const auto key = reinterpret_cast<NMLVKEYDOWN*>(notice)->wVKey;
        if (key == VK_RETURN) OpenPaneItem(pane);
        if (key == VK_F2) FileManagerCommand(FM_RENAME, 0);
        break;
    }
    case LVN_GETINFOTIPW: {
        auto* tip = reinterpret_cast<NMLVGETINFOTIPW*>(notice);
        const auto& state = g_filePanes[pane];
        if (tip->iItem >= 0 && static_cast<size_t>(tip->iItem) < state.items.size())
            lstrcpynW(tip->pszText, JoinFilePath(state.directory, state.items[tip->iItem].name).c_str(), tip->cchTextMax);
        break;
    }
    case LVN_ENDLABELEDITW: {
        const auto& edit = reinterpret_cast<NMLVDISPINFOW*>(notice)->item;
        const auto& state = g_filePanes[pane];
        if (!edit.pszText || edit.iItem < 0 || static_cast<size_t>(edit.iItem) >= state.items.size()) break;
        const std::wstring name = edit.pszText;
        if (name.empty() || name == L"." || name == L".." || name.back() == L'.' || name.back() == L' ' ||
            name.find_first_of(L"\\/:*?\"<>|") != std::wstring::npos) { SetStatus(L"Enter a valid file name"); break; }
        const auto from = starboot::ToExtendedPathW(JoinFilePath(state.directory, state.items[edit.iItem].name));
        const auto to   = starboot::ToExtendedPathW(JoinFilePath(state.directory, name));
        if (MoveFileW(from.c_str(), to.c_str())) {
            result = TRUE;
            PostMessageW(g_hMain, WM_APP + 4, pane, 0);
            SetStatus(L"Item renamed");
        } else SetStatus(L"Rename failed");
        break;
    }
    }
    return true;
}

static bool FileManagerKey(const MSG& message) {
    if (g_curTab != 1 || message.message != WM_KEYDOWN) return false;
    for (int pane = 0; pane < 2; ++pane) {
        if (message.hwnd == PaneControl(pane, FM_PATH) && message.wParam == VK_RETURN) {
            FileManagerCommand(PaneId(pane, FM_GO), 0);
            return true;
        }
        if (message.hwnd == PaneControl(pane, FM_LIST) && message.wParam == VK_RETURN) {
            OpenPaneItem(pane);
            return true;
        }
        if (message.hwnd == PaneControl(pane, FM_LIST) && (GetKeyState(VK_CONTROL) & 0x8000) &&
            (message.wParam == 'C' || message.wParam == 'V')) {
            const int action = message.wParam == 'C' ? FM_COPY : FM_PASTE;
            if (IsWindowEnabled(FileControl(action))) FileManagerCommand(action, 0);
            return true;
        }
    }
    return false;
}
