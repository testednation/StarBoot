// BootImages.inc — Upgraded Tab 0 ("Boot Images"):
//   - Async DISM execution with live % progress bar & Cancel button
//   - Automatic WIM/ESD index discovery & selector (no hardcoded /Index:1!)
//   - /Verify & /CheckIntegrity safety checkboxes + pre-flight free-space check
//   - ESD -> WIM conversion & FAT32 3800 MB /Split-Image support
//   - 1-Click "Inject StarBoot into WinRE (winre.wim)" for self-contained rescue availability
#pragma once

enum {
    IDC_IMG_INDEX_COMBO = 2120,
    IDC_IMG_VERIFY_CHK,
    IDC_IMG_SPLIT_BTN,
    IDC_IMG_CONVERT_BTN,
    IDC_IMG_WINRE_INJECT_BTN
};

struct ImgItem { std::wstring path; ULONGLONG size = 0; };
static std::vector<ImgItem> g_imgs;

static void ImgPopulateIndicesFromInfo(const std::wstring& dismOut) {
    HWND cb = GetDlgItem(g_hMain, IDC_IMG_INDEX_COMBO);
    if (!cb) return;
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    size_t pos = 0;
    std::wstring curIdx;
    int added = 0;
    while (pos < dismOut.size()) {
        size_t eol = dismOut.find_first_of(L"\r\n", pos);
        std::wstring line = starboot::TrimW(dismOut.substr(pos, eol == std::wstring::npos ? std::wstring::npos : eol - pos));
        if (line.compare(0, 8, L"Index : ") == 0) {
            curIdx = starboot::TrimW(line.substr(8));
        } else if (line.compare(0, 7, L"Name : ") == 0 && !curIdx.empty()) {
            std::wstring label = curIdx + L" — " + starboot::TrimW(line.substr(7));
            SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
            curIdx.clear();
            ++added;
        }
        if (eol == std::wstring::npos) break;
        pos = dismOut.find_first_not_of(L"\r\n", eol);
    }
    if (added == 0) SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"1 — Default Index 1"));
    SendMessageW(cb, CB_SETCURSEL, 0, 0);
}

static int ImgSelectedIndex() {
    HWND cb = GetDlgItem(g_hMain, IDC_IMG_INDEX_COMBO);
    if (!cb) return 1;
    std::wstring s = GetCtlText(cb);
    int idx = _wtoi(s.c_str());
    return idx >= 1 ? idx : 1;
}

static void ImgRefreshList(HWND list, const wchar_t* dir) {
    ListView_DeleteAllItems(list);
    g_imgs.clear();
    wchar_t pattern[1100]; _snwprintf(pattern, 1099, L"%s\\*", dir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    static const wchar_t* kImgExts[] = { L".wim", L".esd", L".swm", L".iso", L".vhd", L".vhdx" };
    int i = 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        const wchar_t* rawExt = PathFindExtensionW(fd.cFileName);
        if (!rawExt || !rawExt[0]) continue;
        std::wstring ext = starboot::ToLowerW(rawExt);
        bool match = false;
        for (auto e : kImgExts) if (ext == e) { match = true; break; }
        if (!match) continue;
        ULONGLONG sz = (static_cast<ULONGLONG>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
        ImgItem it; it.path = std::wstring(dir) + L"\\" + fd.cFileName; it.size = sz;
        g_imgs.push_back(it);
        LVITEMW lvi = {};
        lvi.mask = LVIF_TEXT; lvi.iItem = i; lvi.pszText = fd.cFileName;
        ListView_InsertItem(list, &lvi);
        std::wstring szs = HumanSize(sz);
        ListView_SetItemText(list, i, 1, const_cast<LPWSTR>(szs.c_str()));
        ListView_SetItemText(list, i, 2, const_cast<LPWSTR>(ext.c_str() + 1));
        ListView_SetItemText(list, i, 3, const_cast<LPWSTR>(it.path.c_str()));
        ++i;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    wchar_t n[64]; _snwprintf(n, 63, L"%d image(s)", i);
    SetStatus(n);
}

static void ImgDoInfo(HWND log) {
    std::wstring img = GetCtlText(GetDlgItem(g_hMain, IDC_IMG_PATH_EDIT));
    if (img.empty() || !FileExistsW(img.c_str())) {
        MessageBoxW(g_hMain, L"Choose an existing image file first.", L"StarBoot", MB_ICONWARNING);
        return;
    }
    const std::wstring qImg = starboot::QuoteCommandArgW(img);
    if (qImg.empty()) return;
    Log(log, L"Reading image info: %s", img.c_str());
    RunCommandAsync(log, L"dism.exe /English /Get-WimInfo /WimFile:" + qImg, L"INFO",
                    [](DWORD code, bool, const std::wstring& out) {
                        if (code == 0) ImgPopulateIndicesFromInfo(out);
                    });
}

static void ImgDoApply(HWND log) {
    std::wstring img = GetCtlText(GetDlgItem(g_hMain, IDC_IMG_PATH_EDIT));
    std::wstring dir = GetCtlText(GetDlgItem(g_hMain, IDC_IMG_APPLY_EDIT));
    if (img.empty() || !FileExistsW(img.c_str())) { MessageBoxW(g_hMain, L"Choose an existing image file first.", L"StarBoot", MB_ICONWARNING); return; }
    if (dir.empty() || !DirExistsW(dir.c_str())) { MessageBoxW(g_hMain, L"Choose an existing folder to apply into.", L"StarBoot", MB_ICONWARNING); return; }

    // Pre-flight free space check
    ULARGE_INTEGER freeB = {}, totB = {};
    if (dir.size() >= 3 && GetDiskFreeSpaceExW(dir.substr(0, 3).c_str(), &freeB, &totB, nullptr)) {
        WIN32_FILE_ATTRIBUTE_DATA fad = {};
        ULONGLONG imgSize = 0;
        if (GetFileAttributesExW(img.c_str(), GetFileExInfoStandard, &fad))
            imgSize = (static_cast<ULONGLONG>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
        if (imgSize > 0 && freeB.QuadPart < imgSize * 2) {
            if (MessageBoxW(g_hMain,
                (L"Warning: Destination free space (" + HumanSize(freeB.QuadPart) +
                 L") is less than 2x the compressed image size (" + HumanSize(imgSize) +
                 L"). Applying may run out of disk space.\n\nContinue anyway?").c_str(),
                L"Low Free Space", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) return;
        }
    }

    const int index = ImgSelectedIndex();
    const bool verify = SendMessageW(GetDlgItem(g_hMain, IDC_IMG_VERIFY_CHK), BM_GETCHECK, 0, 0) == BST_CHECKED;
    if (MessageBoxW(g_hMain,
        (L"Apply image index " + std::to_wstring(index) + L" into:\n\n" + dir +
         L"\n\nExisting files may be overwritten." + (verify ? L"\nIntegrity verification (/CheckIntegrity /Verify) enabled." : L"")).c_str(),
        L"Apply Image", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES) return;

    std::wstring applyDir = dir;
    if (!applyDir.empty() && applyDir.back() != L'\\') applyDir += L'\\';
    std::wstring cmd = L"dism.exe /English /Apply-Image /ImageFile:" + starboot::QuoteCommandArgW(img) +
                       L" /Index:" + std::to_wstring(index) +
                       L" /ApplyDir:" + starboot::QuoteCommandArgW(applyDir) +
                       (verify ? L" /CheckIntegrity /Verify" : L"");
    Log(log, L"Applying index %d of %s -> %s", index, img.c_str(), applyDir.c_str());
    RunCommandAsync(log, cmd, L"APPLY");
}

static void ImgDoCapture(HWND log) {
    std::wstring dir = GetCtlText(GetDlgItem(g_hMain, IDC_IMG_CAP_DIR_EDIT));
    std::wstring name = GetCtlText(GetDlgItem(g_hMain, IDC_IMG_CAP_NAME_EDIT));
    std::wstring img = GetCtlText(GetDlgItem(g_hMain, IDC_IMG_PATH_EDIT));
    if (dir.empty() || !DirExistsW(dir.c_str())) { MessageBoxW(g_hMain, L"Choose an existing folder to capture.", L"StarBoot", MB_ICONWARNING); return; }
    if (img.empty()) { MessageBoxW(g_hMain, L"Set the target .wim path in the Image box first.", L"StarBoot", MB_ICONWARNING); return; }
    if (name.empty()) name = L"StarBoot capture";
    const bool verify = SendMessageW(GetDlgItem(g_hMain, IDC_IMG_VERIFY_CHK), BM_GETCHECK, 0, 0) == BST_CHECKED;

    std::wstring cmd = L"dism.exe /English /Capture-Image /ImageFile:" + starboot::QuoteCommandArgW(img) +
                       L" /CaptureDir:" + starboot::QuoteCommandArgW(dir) +
                       L" /Name:" + starboot::QuoteCommandArgW(name) +
                       (verify ? L" /CheckIntegrity /Verify" : L"");
    Log(log, L"Capturing %s -> %s", dir.c_str(), img.c_str());
    RunCommandAsync(log, cmd, L"CAPTURE", [img](DWORD, bool, const std::wstring&) {
        size_t p = img.find_last_of(L"\\/");
        std::wstring folder = (p == std::wstring::npos) ? L"." : img.substr(0, p);
        ImgRefreshList(GetDlgItem(g_hMain, IDC_IMG_LIST), folder.c_str());
    });
}

static void ImgDoSplitFat32(HWND log) {
    std::wstring img = GetCtlText(GetDlgItem(g_hMain, IDC_IMG_PATH_EDIT));
    if (img.empty() || !FileExistsW(img.c_str())) { MessageBoxW(g_hMain, L"Choose a .wim file to split first.", L"StarBoot", MB_ICONWARNING); return; }
    std::wstring swm = img;
    size_t dot = swm.find_last_of(L'.');
    if (dot != std::wstring::npos) swm = swm.substr(0, dot);
    swm += L".swm";
    if (MessageBoxW(g_hMain,
        (L"Split WIM into 3800 MB FAT32-compatible .swm parts?\n\nSource: " + img + L"\nOutput: " + swm).c_str(),
        L"Split WIM for FAT32 USB", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    std::wstring cmd = L"dism.exe /English /Split-Image /ImageFile:" + starboot::QuoteCommandArgW(img) +
                       L" /SWMFile:" + starboot::QuoteCommandArgW(swm) + L" /FileSize:3800 /CheckIntegrity";
    Log(log, L"Splitting WIM for FAT32: %s -> %s", img.c_str(), swm.c_str());
    RunCommandAsync(log, cmd, L"SPLIT-WIM");
}

static void ImgDoExportEsdToWim(HWND log) {
    std::wstring img = GetCtlText(GetDlgItem(g_hMain, IDC_IMG_PATH_EDIT));
    if (img.empty() || !FileExistsW(img.c_str())) { MessageBoxW(g_hMain, L"Choose a .wim or .esd image first.", L"StarBoot", MB_ICONWARNING); return; }
    const int idx = ImgSelectedIndex();
    const bool isEsd = (starboot::ToLowerW(PathFindExtensionW(img.c_str())) == L".esd");
    std::wstring out = img;
    size_t dot = out.find_last_of(L'.');
    if (dot != std::wstring::npos) out = out.substr(0, dot);
    out += isEsd ? L"-converted.wim" : L"-compressed.esd";
    const wchar_t* compress = isEsd ? L"max" : L"recovery";

    if (MessageBoxW(g_hMain,
        (L"Export index " + std::to_wstring(idx) + L" to " + (isEsd ? L"WIM" : L"ESD") + L"?\n\nOutput: " + out).c_str(),
        L"Convert ESD <-> WIM", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    std::wstring cmd = L"dism.exe /English /Export-Image /SourceImageFile:" + starboot::QuoteCommandArgW(img) +
                       L" /SourceIndex:" + std::to_wstring(idx) +
                       L" /DestinationImageFile:" + starboot::QuoteCommandArgW(out) +
                       L" /Compress:" + compress + L" /CheckIntegrity";
    Log(log, L"Exporting index %d -> %s", idx, out.c_str());
    RunCommandAsync(log, cmd, L"CONVERT");
}

// 1-Click Inject StarBoot into a mounted/selected WinRE image (winre.wim / boot.wim)
static void ImgInjectStarBootIntoWinRE(HWND log) {
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator to inject into WinRE (winre.wim)."); return; }
    wchar_t wimPath[1024] = {};
    if (!g_selectedWindowsDir.empty()) {
        std::wstring defWinRe = g_selectedWindowsDir + L"\\System32\\Recovery\\Winre.wim";
        if (FileExistsW(defWinRe.c_str())) lstrcpynW(wimPath, defWinRe.c_str(), ARRAYSIZE(wimPath));
    }
    if (!wimPath[0]) {
        BrowseFile(g_hMain, L"WinRE / WinPE Image (*.wim)\0*.wim\0", wimPath, ARRAYSIZE(wimPath));
    }
    if (!wimPath[0] || !FileExistsW(wimPath)) {
        Log(log, L"Select Winre.wim or boot.wim to inject StarBoot into.");
        return;
    }
    wchar_t selfExe[MAX_PATH] = {};
    if (!GetModuleFileNameW(nullptr, selfExe, MAX_PATH)) return;

    if (MessageBoxW(g_hMain,
        (L"Inject StarBoot into WinRE/WinPE image?\n\nTarget WIM: " + std::wstring(wimPath) +
         L"\nBinary: " + selfExe + L"\n\nStarBoot will back up the WIM first, mount index 1, copy StarBoot.exe to "
         L"Windows\\System32\\StarBoot.exe, and commit cleanly.").c_str(),
        L"Inject StarBoot into WinRE", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES) return;

    const std::wstring wimStr = wimPath;
    const std::wstring bak = wimStr + L".starboot-backup";
    if (!FileExistsW(bak.c_str()) && !CopyFileW(wimStr.c_str(), bak.c_str(), TRUE)) {
        Log(log, L"Could not back up %s before injection (err %lu). Aborted.", wimStr.c_str(), GetLastError());
        return;
    }
    wchar_t tmpDir[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tmpDir);
    const std::wstring mountDir = std::wstring(tmpDir) + L"StarBootWinREMount";
    CreateDirectoryW(mountDir.c_str(), nullptr);

    std::wstring jtx = BeginJournalTx("winre_inject", wimStr, bak);
    // Run chained mount -> copy -> unmount via cmd.exe /C so cleanup happens reliably in the Job Object!
    std::wstring script =
        L"cmd.exe /C \"dism.exe /English /Mount-Wim /WimFile:" + starboot::QuoteCommandArgW(wimStr) +
        L" /Index:1 /MountDir:" + starboot::QuoteCommandArgW(mountDir) +
        L" && copy /Y " + starboot::QuoteCommandArgW(selfExe) + L" " +
        starboot::QuoteCommandArgW(mountDir + L"\\Windows\\System32\\StarBoot.exe") +
        L" && dism.exe /English /Unmount-Wim /MountDir:" + starboot::QuoteCommandArgW(mountDir) + L" /Commit\"";
    Log(log, L"Injecting StarBoot into %s (backup: %s)...", wimStr.c_str(), bak.c_str());
    RunCommandAsync(log, script, L"WINRE-INJECT", [jtx, mountDir, log](DWORD code, bool, const std::wstring&) {
        if (code == 0) {
            UpdateJournalTxState(jtx, "COMMITTED");
            Log(log, L"[OK] StarBoot.exe injected into WinRE! Launch it in WinRE Command Prompt by typing: StarBoot");
        } else {
            Log(log, L"[WARN] Injection did not complete cleanly; discarding mount point if still mounted.");
            RunCapture(log, (L"dism.exe /English /Unmount-Wim /MountDir:" + starboot::QuoteCommandArgW(mountDir) + L" /Discard").c_str(), L"CLEANUP", nullptr, 30000);
        }
        RemoveDirectoryW(mountDir.c_str());
    });
}
