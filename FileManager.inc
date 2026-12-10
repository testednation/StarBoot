enum {
    FM_LEFT = 2200, FM_RIGHT = 2210,
    FM_CAPTION = 0, FM_PATH, FM_GO, FM_UP, FM_LIST,
    FM_DUAL = 2220, FM_COPY_OTHER, FM_COPY, FM_PASTE, FM_RENAME, FM_DELETE,
    FM_NEW, FM_REFRESH, FM_BROWSE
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

static HWND FileControl(int id) { return GetDlgItem(g_hMain, id); }
static int PaneId(int pane, int field) { return (pane == 0 ? FM_LEFT : FM_RIGHT) + field; }
static HWND PaneControl(int pane, int field) { return FileControl(PaneId(pane, field)); }

static std::wstring JoinFilePath(const std::wstring& parent, const std::wstring& name) {
    return parent + (!parent.empty() && parent.back() == L'\\' ? L"" : L"\\") + name;
}

static int PaneSelection(int pane) {
    return ListView_GetNextItem(PaneControl(pane, FM_LIST), -1, LVNI_SELECTED);
}

static void UpdateFileActions() {
    const int index = PaneSelection(g_activePane);
    const auto& pane = g_filePanes[g_activePane];
    const bool selected = pane.available && index >= 0 && (size_t)index < pane.items.size();
    for (int id : {FM_COPY, FM_RENAME, FM_DELETE}) EnableWindow(FileControl(id), selected);
    const auto& other = g_filePanes[1 - g_activePane];
    EnableWindow(FileControl(FM_COPY_OTHER), g_dualPane && selected && other.available &&
                 _wcsicmp(pane.directory.c_str(), other.directory.c_str()) != 0);
    SetWindowTextW(FileControl(FM_COPY_OTHER), g_activePane == 0 ? L"Copy to right →" : L"← Copy to left");
    EnableWindow(FileControl(FM_PASTE), pane.available && !g_fileClipboard.empty());
    EnableWindow(FileControl(FM_NEW), pane.available);
    for (int side = 0; side < 2; ++side) {
        const auto& view = g_filePanes[side];
        const std::wstring name = g_dualPane ? (side == 0 ? L"Left folder" : L"Right folder") : L"Current folder";
        const auto count = view.available ? std::to_wstring(view.items.size()) + L" items" : L"Folder unavailable";
        const std::wstring caption = name + (g_dualPane && side == g_activePane ? L" (active)" : L"") + L"   ·   " + count;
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
    const auto saved = selected >= 0 && (size_t)selected < state.items.size()
        ? state.items[selected].name : std::wstring();
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(list);
    state.items.clear();
    SetWindowTextW(PaneControl(pane, FM_PATH), state.directory.c_str());
    WIN32_FIND_DATAW file = {};
    HANDLE iterator = FindFirstFileW(JoinFilePath(state.directory, L"*").c_str(), &file);
    state.available = iterator != INVALID_HANDLE_VALUE;
    if (!state.available) {
        const DWORD error = GetLastError();
        state.available = error == ERROR_FILE_NOT_FOUND && DirExistsW(state.directory.c_str());
    } else {
        do {
            if (wcscmp(file.cFileName, L".") && wcscmp(file.cFileName, L".."))
                state.items.push_back({file.cFileName, file});
        } while (FindNextFileW(iterator, &file));
        state.available = GetLastError() == ERROR_NO_MORE_FILES;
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
        auto size = item.data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? L"Folder" :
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
    DWORD length = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
    if (!length) return;
    std::wstring full(length, L'\0');
    const DWORD written = GetFullPathNameW(path.c_str(), length, &full[0], nullptr);
    if (!written || written >= length) return;
    full.resize(written);
    if (!DirExistsW(full.c_str())) { SetStatus(L"Folder not found or inaccessible"); return; }
    if (!PathIsRootW(full.c_str()) && full.back() == L'\\') full.pop_back();
    g_filePanes[pane].directory = full;
    ActivateFilePane(pane);
    RefreshFilePane(pane);
}

static void LayoutFileManager(int width, int height) {
    if (!FileControl(FM_DUAL)) return;
    const int margin = 24;
    const bool wide = width >= 700;
    const int total = max(300, width - 2 * margin);
    int buttonX = margin;
    int buttonY = 111;
    for (const int id : {FM_DUAL, FM_BROWSE, FM_REFRESH, FM_NEW, FM_COPY, FM_PASTE,
                         FM_RENAME, FM_DELETE, FM_COPY_OTHER}) {
        if (id == FM_COPY_OTHER && !g_dualPane) continue;
        HWND button = FileControl(id);
        RECT bounds;
        GetWindowRect(button, &bounds);
        const int buttonWidth = bounds.right - bounds.left;
        if (buttonX != margin && buttonX + buttonWidth > margin + total) {
            buttonX = margin;
            buttonY += 40;
        }
        SetWindowPos(button, nullptr, buttonX, buttonY, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        buttonX += buttonWidth + 6;
    }
    const int top = buttonY + 47;
    const int paneWidth = g_dualPane && wide ? (total - 12) / 2 : total;
    const int area = max(300, height - top - 27);
    const int paneHeight = g_dualPane && !wide ? (area - 12) / 2 : area;
    for (int side = 0; side < 2; ++side) {
        const int x = margin + (wide && side ? paneWidth + 12 : 0);
        const int y = top + (!wide && side ? paneHeight + 12 : 0);
        MoveWindow(PaneControl(side, FM_CAPTION), x, y, paneWidth, 23, TRUE);
        MoveWindow(PaneControl(side, FM_PATH), x, y + 26, paneWidth - 95, 30, TRUE);
        MoveWindow(PaneControl(side, FM_GO), x + paneWidth - 90, y + 25, 42, 31, TRUE);
        MoveWindow(PaneControl(side, FM_UP), x + paneWidth - 43, y + 25, 43, 31, TRUE);
        HWND list = PaneControl(side, FM_LIST);
        MoveWindow(list, x, y + 63, paneWidth, paneHeight - 63, TRUE);
        ListView_SetColumnWidth(list, 0, max(100, paneWidth - 224));
        ListView_SetColumnWidth(list, 1, 78);
        ListView_SetColumnWidth(list, 2, 124);
    }
}

static void ShowFileManager() {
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
                      int id, const wchar_t* tip = nullptr) {
        HWND window = MkWnd(1, type, label, style, x, 111, width, 34, (HMENU)(INT_PTR)id);
        if (tip) BootTip(window, tip);
        return window;
    };
    control(L"BUTTON", L"Dual pane", BS_AUTOCHECKBOX | WS_TABSTOP, 24, 94, FM_DUAL,
            L"Show two independent folders. Turn this off to return to one pane.");
    control(L"BUTTON", L"Browse…", WS_TABSTOP, 124, 75, FM_BROWSE, L"Choose a folder for the active pane.");
    control(L"BUTTON", L"Refresh", WS_TABSTOP, 205, 73, FM_REFRESH, L"Reload the active folder.");
    control(L"BUTTON", L"New folder", WS_TABSTOP, 284, 90, FM_NEW, L"Create a folder here and enter its name.");
    control(L"BUTTON", L"Copy", WS_TABSTOP, 380, 55, FM_COPY, L"Copy the selected item. Use Paste in the destination folder.");
    control(L"BUTTON", L"Paste", WS_TABSTOP, 441, 55, FM_PASTE, L"Copy the saved item into the active folder.");
    control(L"BUTTON", L"Rename", WS_TABSTOP, 502, 71, FM_RENAME, L"Rename the selected item. F2 also works.");
    control(L"BUTTON", L"Delete", WS_TABSTOP, 579, 63, FM_DELETE, L"Review and delete the selected item.");
    control(L"BUTTON", L"Copy to right →", WS_TABSTOP, 654, 140, FM_COPY_OTHER,
            L"Copy the selected item into the opposite pane. An existing file is kept and the incoming copy is renamed.");
    for (int side = 0; side < 2; ++side) {
        control(L"STATIC", L"", SS_LEFT, 24, 200, PaneId(side, FM_CAPTION));
        HWND path = control(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL | WS_BORDER, 24, 200,
                            PaneId(side, FM_PATH), L"Type a folder path and press Enter or choose Go.");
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
    return state.available && index >= 0 && (size_t)index < state.items.size()
        ? JoinFilePath(state.directory, state.items[index].name) : L"";
}

static void OpenPaneItem(int pane) {
    const auto path = SelectedFilePath(pane);
    if (path.empty()) return;
    if (DirExistsW(path.c_str())) NavigateFilePane(pane, path);
    else if ((INT_PTR)ShellExecuteW(g_hMain, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32)
        SetStatus(L"Windows could not open this file");
}

static void CopyIntoPane(const std::wstring& source, int destination) {
    const auto& target = g_filePanes[destination].directory;
    if (source.empty() || !FileExistsW(source.c_str()) || !DirExistsW(target.c_str())) {
        SetStatus(L"Source or destination is unavailable");
        return;
    }
    const auto prefix = JoinFilePath(source, L"");
    if (DirExistsW(source.c_str()) && (_wcsicmp(source.c_str(), target.c_str()) == 0 ||
        _wcsnicmp(target.c_str(), prefix.c_str(), prefix.size()) == 0)) {
        SetStatus(L"Choose a destination outside the source folder");
        return;
    }
    const std::wstring from = source + L'\0';
    const std::wstring to = target + L'\0';
    SHFILEOPSTRUCTW operation = {};
    operation.hwnd = g_hMain;
    operation.wFunc = FO_COPY;
    operation.pFrom = from.c_str();
    operation.pTo = to.c_str();
    operation.fFlags = FOF_RENAMEONCOLLISION | FOF_NOCONFIRMMKDIR;
    const int result = SHFileOperationW(&operation);
    RefreshFilePane(destination);
    if (g_dualPane && _wcsicmp(target.c_str(), g_filePanes[1 - destination].directory.c_str()) == 0)
        RefreshFilePane(1 - destination);
    SetStatus(operation.fAnyOperationsAborted ? L"Copy cancelled" : result ? L"Copy failed" : L"Copy complete");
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
            if (!CreateDirectoryW(JoinFilePath(g_filePanes[pane].directory, name).c_str(), nullptr)) {
                if (GetLastError() == ERROR_ALREADY_EXISTS) continue;
                SetStatus(L"Could not create the folder");
                break;
            }
            RefreshFilePane(pane);
            const auto& items = g_filePanes[pane].items;
            for (size_t i = 0; i < items.size(); ++i) if (items[i].name == name) {
                HWND list = PaneControl(pane, FM_LIST);
                SetFocus(list);
                ListView_SetItemState(list, (int)i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                ListView_EnsureVisible(list, (int)i, FALSE);
                ListView_EditLabel(list, (int)i);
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
    if (notice->idFrom == PaneId(0, FM_LIST)) pane = 0;
    else if (notice->idFrom == PaneId(1, FM_LIST)) pane = 1;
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
        if (tip->iItem >= 0 && (size_t)tip->iItem < state.items.size())
            lstrcpynW(tip->pszText, JoinFilePath(state.directory, state.items[tip->iItem].name).c_str(), tip->cchTextMax);
        break;
    }
    case LVN_ENDLABELEDITW: {
        const auto& edit = reinterpret_cast<NMLVDISPINFOW*>(notice)->item;
        const auto& state = g_filePanes[pane];
        if (!edit.pszText || edit.iItem < 0 || (size_t)edit.iItem >= state.items.size()) break;
        const std::wstring name = edit.pszText;
        if (name.empty() || name == L"." || name == L".." || name.back() == L'.' || name.back() == L' ' ||
            name.find_first_of(L"\\/:*?\"<>|") != std::wstring::npos) { SetStatus(L"Enter a valid file name"); break; }
        const auto from = JoinFilePath(state.directory, state.items[edit.iItem].name);
        if (MoveFileW(from.c_str(), JoinFilePath(state.directory, name).c_str())) {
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
