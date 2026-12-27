// UniversalBoot.inc — Tab 6 ("Universal Boot"):
//   "Boot Almost Anything" Universal Multi-OS & Multi-Format Boot Manager +
//   Disregard Integrity / Driver Signature Check Option:
//   - Scans ALL disks & partitions (including unmounted FAT32 ESPs) for:
//       * UEFI .efi bootloaders (GRUB2, Ubuntu/Fedora/Arch/Debian, systemd-boot, rEFInd,
//         OpenCore, Clover, Ventoy, FreeBSD, UEFI Shell, MemTest86, Linux EFISTUB kernels)
//       * Windows installations (Vista/7/8/10/11/Server) & Legacy Windows XP/2003 (ntldr)
//       * Standalone VHD / VHDX virtual disks, WIM / WinPE images, and Legacy BIOS bootsectors (grldr.mbr / VBR)
//   - Inspects every .efi PE binary (arch x64/IA32/ARM64, EFI_APPLICATION subsystem, Authenticode table)
//   - 1-Click "Add to Boot Menu" or "Boot Once (Failsafe Watchdog)"
//   - Register ANY custom .efi or Linux EFISTUB kernel with custom loadoptions (kernel cmdline)
//   - Standalone VHD/VHDX & Auto-boot.sdi WIM/ISO registration (no existing template loader needed)
//   - Legacy BIOS/CSM real-mode chainloader (Windows XP ntldr, GRUB4DOS grldr.mbr, Linux VBR .bin)
//   - Explicit "Disregard Integrity & Signature Checks" mode:
//       * nointegritychecks on + testsigning on + loadoptions DISABLE_INTEGRITY_CHECKS + bootstatuspolicy IgnoreAllFailures
//       * 1-Click "Clone Unrestricted Windows Entry" preserving stock entry untouched!
#pragma once

enum {
    IDC_UB_SCAN = 2800,
    IDC_UB_ADD_SEL,
    IDC_UB_BOOT_ONCE,
    IDC_UB_ADD_EFI,
    IDC_UB_ADD_VHDX,
    IDC_UB_ADD_WIM,
    IDC_UB_ADD_LEGACY,
    IDC_UB_CLONE_UNRES,
    IDC_UB_DISREGARD_CHK,
    IDC_UB_NOREC_CHK,
    IDC_UB_ONESHOT_CHK,
    IDC_UB_OPTS_EDIT,
    IDC_UB_LIST,
    IDC_UB_LOG
};

enum class UniversalTargetKind {
    UefiApp,
    LinuxEfistub,
    WindowsOs,
    LegacyNtldr,
    LegacyBootSector,
    VhdxDisk,
    WimImage
};

struct UniversalBootTarget {
    std::wstring displayName;
    UniversalTargetKind kind = UniversalTargetKind::UefiApp;
    std::wstring kindLabel;
    std::wstring archAndSig;
    std::wstring fullPath;       // e.g. S:\EFI\ubuntu\grubx64.efi or D:\VMs\Win11.vhdx
    std::wstring driveColon;     // e.g. S:
    std::wstring relativePath;   // e.g. \EFI\ubuntu\grubx64.efi
};

static std::vector<UniversalBootTarget> g_ubTargets;

static HWND UbCtl(int id) { return GetDlgItem(g_hMain, id); }

static bool IsDisregardIntegrityChecked() {
    HWND chk = UbCtl(IDC_UB_DISREGARD_CHK);
    return chk && SendMessageW(chk, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

static starboot::PeInspection InspectFilePe(const std::wstring& path) {
    HANDLE h = CreateFileW(starboot::ToExtendedPathW(path).c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    uint8_t buf[4096] = {};
    DWORD got = 0;
    ReadFile(h, buf, sizeof(buf), &got, nullptr);
    CloseHandle(h);
    return starboot::InspectPeBytes(buf, got);
}

static void ScanEfiTreeRecursive(const std::wstring& rootDrive, const std::wstring& relDir, int depth) {
    if (depth > 3) return;
    const std::wstring fullDir = rootDrive + relDir;
    WIN32_FIND_DATAW fd = {};
    HANDLE h = FindFirstFileW((fullDir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        const std::wstring subRel = relDir + L"\\" + fd.cFileName;
        const std::wstring subFull = rootDrive + subRel;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            ScanEfiTreeRecursive(rootDrive, subRel, depth + 1);
            continue;
        }
        const std::wstring lowName = starboot::ToLowerW(fd.cFileName);
        const bool isEfiExt = (lowName.size() > 4 && lowName.compare(lowName.size() - 4, 4, L".efi") == 0);
        const bool isKernel = (lowName.find(L"vmlinuz") != std::wstring::npos || lowName.find(L"bzimage") != std::wstring::npos);
        if (!isEfiExt && !isKernel) continue;

        auto pe = InspectFilePe(subFull);
        if (!pe.validPe && !isEfiExt) continue;

        UniversalBootTarget t;
        t.displayName = starboot::IdentifyEfiBootloader(subFull);
        t.kind = isKernel ? UniversalTargetKind::LinuxEfistub : UniversalTargetKind::UefiApp;
        t.kindLabel = isKernel ? L"Linux EFISTUB" : (pe.isEfiApp ? L"UEFI App" : pe.kindName);
        t.archAndSig = (pe.validPe ? pe.archName : L"Raw") + L" | " +
                       (pe.hasAuthenticodeTable ? L"Signed PE" : L"Unsigned");
        t.fullPath = subFull;
        t.driveColon = rootDrive.substr(0, 2);
        t.relativePath = subRel;
        g_ubTargets.push_back(std::move(t));
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static void ScanAllUniversalTargets() {
    HWND log = UbCtl(IDC_UB_LOG);
    HWND lv = UbCtl(IDC_UB_LIST);
    ListView_DeleteAllItems(lv);
    g_ubTargets.clear();

    ScanSystemSnapshot();
    Log(log, L"=== Scanning all disks & partitions for bootable OSes, UEFI loaders, VHDX, WIM & legacy chainloaders ===");

    for (const auto& v : g_sys.volumes) {
        if (v.isBitLockerLocked) continue;
        std::wstring root = v.mountPoint;
        // Auto-mount unlettered FAT32 ESPs temporarily so we can inspect Linux/GRUB/OpenCore/rEFInd/Clover!
        if (root.empty() && v.isEsp && IsAdmin_()) {
            root = EnsureEspMountedLetter(v.volumeGuid, log);
        }
        if (root.size() < 3 || root[1] != L':' || root[2] != L'\\') continue;
        const std::wstring driveColon = root.substr(0, 2);

        // 1. UEFI \EFI\**\.efi & Linux EFISTUB kernels
        if (DirExistsW((root + L"EFI").c_str())) {
            ScanEfiTreeRecursive(driveColon, L"\\EFI", 0);
        }

        // 2. Windows installations (Vista/7/8/10/11/Server)
        if (v.isWindows && !v.windowsDir.empty()) {
            UniversalBootTarget t;
            t.displayName = L"Windows OS (" + driveColon + L")";
            t.kind = UniversalTargetKind::WindowsOs;
            t.kindLabel = L"Windows OS";
            t.archAndSig = FileExistsW((v.windowsDir + L"\\System32\\winload.efi").c_str()) ? L"UEFI+BIOS" : L"BIOS";
            t.fullPath = v.windowsDir;
            t.driveColon = driveColon;
            t.relativePath = L"\\Windows";
            g_ubTargets.push_back(std::move(t));
        }

        // 3. Legacy Windows XP/2003 (ntldr) & GRUB4DOS (grldr.mbr)
        if (FileExistsW((root + L"ntldr").c_str())) {
            UniversalBootTarget t;
            t.displayName = L"Legacy Windows XP / 2003 (NTLDR)";
            t.kind = UniversalTargetKind::LegacyNtldr;
            t.kindLabel = L"Legacy NTLDR";
            t.archAndSig = L"BIOS/CSM";
            t.fullPath = root + L"ntldr";
            t.driveColon = driveColon;
            t.relativePath = L"\\ntldr";
            g_ubTargets.push_back(std::move(t));
        }
        if (FileExistsW((root + L"grldr.mbr").c_str())) {
            UniversalBootTarget t;
            t.displayName = L"GRUB4DOS / Universal ISO Loader";
            t.kind = UniversalTargetKind::LegacyBootSector;
            t.kindLabel = L"Legacy BootSector";
            t.archAndSig = L"BIOS/CSM";
            t.fullPath = root + L"grldr.mbr";
            t.driveColon = driveColon;
            t.relativePath = L"\\grldr.mbr";
            g_ubTargets.push_back(std::move(t));
        }

        // 4. Local bootable .vhdx / .vhd / .wim images in common top-level folders
        for (const wchar_t* sub : {L"", L"\\Boot", L"\\Images", L"\\VMs", L"\\VHD", L"\\sources"}) {
            const std::wstring dir = driveColon + sub;
            if (!DirExistsW(dir.c_str())) continue;
            WIN32_FIND_DATAW fd = {};
            HANDLE fh = FindFirstFileW((dir + L"\\*").c_str(), &fd);
            if (fh == INVALID_HANDLE_VALUE) continue;
            do {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                const std::wstring ext = starboot::ToLowerW(PathFindExtensionW(fd.cFileName));
                if (ext != L".vhdx" && ext != L".vhd" && ext != L".wim") continue;
                UniversalBootTarget t;
                t.displayName = fd.cFileName;
                t.kind = (ext == L".wim") ? UniversalTargetKind::WimImage : UniversalTargetKind::VhdxDisk;
                t.kindLabel = (ext == L".wim") ? L"WinPE WIM" : L"Native VHD/VHDX";
                ULONGLONG sz = (static_cast<ULONGLONG>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
                t.archAndSig = HumanSize(sz);
                t.fullPath = dir + L"\\" + fd.cFileName;
                t.driveColon = driveColon;
                t.relativePath = std::wstring(sub) + L"\\" + fd.cFileName;
                g_ubTargets.push_back(std::move(t));
            } while (FindNextFileW(fh, &fd));
            FindClose(fh);
        }
    }

    for (size_t i = 0; i < g_ubTargets.size(); ++i) {
        const auto& t = g_ubTargets[i];
        LVITEMW lvi = {};
        lvi.mask = LVIF_TEXT;
        lvi.iItem = static_cast<int>(i);
        lvi.pszText = const_cast<wchar_t*>(t.displayName.c_str());
        ListView_InsertItem(lv, &lvi);
        ListView_SetItemText(lv, lvi.iItem, 1, const_cast<wchar_t*>(t.kindLabel.c_str()));
        ListView_SetItemText(lv, lvi.iItem, 2, const_cast<wchar_t*>(t.archAndSig.c_str()));
        ListView_SetItemText(lv, lvi.iItem, 3, const_cast<wchar_t*>(t.fullPath.c_str()));
    }
    Log(log, L"Universal scan complete: discovered %zu bootable target(s).", g_ubTargets.size());
    SetStatus((L"Universal Boot: " + std::to_wstring(g_ubTargets.size()) + L" bootable target(s) discovered").c_str());
}

// Helper: execute a sequence of bcdedit args with automatic journaled backup & cleanup on failure
static bool ExecuteBcdSequence(HWND log, const std::vector<std::wstring>& argsList,
                               const std::string& journalOp, const std::wstring& cleanupGuid = L"") {
    std::wstring jtx;
    if (!BackupBeforeBootEdit(&jtx, journalOp)) return false;
    bool allOk = true;
    for (const auto& args : argsList) {
        if (!RunBcd(log, args, L"Universal Boot")) {
            allOk = false;
            break;
        }
    }
    if (allOk) {
        UpdateJournalTxState(jtx, "COMMITTED");
        return true;
    }
    if (!cleanupGuid.empty() && IsLoaderGuid(cleanupGuid)) {
        RunBcd(log, L"/delete " + cleanupGuid, L"Cleanup");
    }
    return false;
}

// Automatically locate boot.sdi on the system so users don't have to hunt for it manually
static std::wstring AutoLocateBootSdi() {
    std::vector<std::wstring> roots;
    if (!g_selectedWindowsDir.empty() && g_selectedWindowsDir.size() >= 3)
        roots.push_back(g_selectedWindowsDir.substr(0, 3));
    for (const auto& v : g_sys.volumes) {
        if (!v.mountPoint.empty()) roots.push_back(v.mountPoint);
    }
    static const wchar_t* kRelSdis[] = {
        L"Windows\\Boot\\DVD\\EFI\\boot.sdi",
        L"Windows\\Boot\\DVD\\PCAT\\boot.sdi",
        L"Boot\\boot.sdi",
        L"boot\\boot.sdi"
    };
    for (const auto& r : roots) {
        for (const auto* rel : kRelSdis) {
            std::wstring cand = r + rel;
            if (FileExistsW(cand.c_str())) return cand;
        }
    }
    return L"";
}

static void RegisterAnyEfiBinary(const std::wstring& fullEfiPath, const std::wstring& customTitle,
                                 const std::wstring& loadOpts, bool bootOnce) {
    HWND log = UbCtl(IDC_UB_LOG);
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator to register UEFI boot entries."); return; }
    if (!IsEFI()) { Log(log, L"UEFI .efi chainloading requires UEFI firmware (system is Legacy BIOS)."); return; }
    if (fullEfiPath.size() < 5 || fullEfiPath[1] != L':' || fullEfiPath[2] != L'\\' || !FileExistsW(fullEfiPath.c_str())) {
        Log(log, L"Select an existing local .efi / kernel file on a mounted FAT32 partition.");
        return;
    }

    auto pe = InspectFilePe(fullEfiPath);
    const std::wstring title = customTitle.empty() ? starboot::IdentifyEfiBootloader(fullEfiPath) : customTitle;
    const std::wstring driveColon = fullEfiPath.substr(0, 2);
    const std::wstring relPath = fullEfiPath.substr(2);

    std::wstring warn;
    if (!pe.hasAuthenticodeTable && g_sys.secureBoot == SecureBootState::Enabled) {
        warn = L"\n\n[NOTE] This EFI binary appears unsigned while Secure Boot is ON. Disable Secure Boot in UEFI Setup (Advanced Boot -> Restart into UEFI setup) if firmware refuses to launch it.";
    }
    if (!ConfirmBootAction(L"Register universal UEFI bootloader?\n\nTitle: " + title +
                           L"\nPath: " + fullEfiPath +
                           L"\nArch/PE: " + (pe.validPe ? pe.archName + L" " + pe.kindName : L"Custom binary") +
                           (loadOpts.empty() ? L"" : L"\nLoadOptions: " + loadOpts) +
                           (bootOnce ? L"\nMode: One-Shot Failsafe BootNext" : L"\nMode: Add to UEFI BootOrder") + warn))
        return;

    std::wstring out;
    if (!RunBcd(log, L"/copy {bootmgr} /d " + starboot::QuoteCommandArgW(title), L"Universal EFI", &out)) return;
    const std::wstring id = starboot::ExtractFirstGuidW(out);
    if (!IsLoaderGuid(id)) { Log(log, L"Could not read new UEFI firmware entry GUID."); return; }

    auto cmds = starboot::BuildUniversalEfiArgs(id, driveColon, relPath, loadOpts, bootOnce);
    if (ExecuteBcdSequence(log, cmds, "universal_efi_add", id)) {
        Log(log, L"[OK] Registered '%s' (%s)%s.", title.c_str(), id.c_str(),
            bootOnce ? L" and scheduled for NEXT BOOT (1-shot)" : L"");
        SetStatus(L"Universal UEFI entry registered");
    }
}

static void RegisterStandaloneVhdx(const std::wstring& fullVhdxPath, bool bootOnce) {
    HWND log = UbCtl(IDC_UB_LOG);
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator."); return; }
    std::wstring path = fullVhdxPath;
    if (path.empty()) path = BootFileDialog(L"Virtual Hard Disk (*.vhdx;*.vhd)\0*.vhdx;*.vhd\0All files\0*.*\0", false);
    if (path.size() < 5 || !FileExistsW(path.c_str())) return;

    const bool disregard = IsDisregardIntegrityChecked();
    const std::wstring fname = PathFindFileNameW(path.c_str());
    const std::wstring title = L"StarBoot VHDX: " + fname + (disregard ? L" [No Sig Check]" : L"");
    const std::wstring id = NewBootGuid();
    if (id.empty()) return;

    auto cmds = starboot::BuildStandaloneVhdxArgs(id, title, path, IsEFI(), disregard, bootOnce);
    std::wstring preview = L"Create standalone native-boot VHD/VHDX entry (no template required)?\n\nTitle: " + title +
                           L"\nImage: " + path +
                           (disregard ? L"\nIntegrity/Sig Checks: DISREGARDED (nointegritychecks + testsigning + IgnoreAllFailures)" : L"");
    if (!ConfirmBootAction(preview)) return;

    if (ExecuteBcdSequence(log, cmds, "universal_vhdx_add", id)) {
        Log(log, L"[OK] Registered standalone VHD/VHDX '%s' (%s).", title.c_str(), id.c_str());
    }
}

static void RegisterWimWithAutoSdi(const std::wstring& fullWimPath, bool bootOnce) {
    HWND log = UbCtl(IDC_UB_LOG);
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator."); return; }
    std::wstring wim = fullWimPath;
    if (wim.empty()) wim = BootFileDialog(L"Bootable WIM (*.wim)\0*.wim\0All files\0*.*\0", false);
    if (wim.size() < 5 || !FileExistsW(wim.c_str())) return;

    std::wstring sdi = AutoLocateBootSdi();
    if (sdi.empty()) {
        Log(log, L"Could not auto-locate boot.sdi; please browse for boot.sdi.");
        sdi = BootFileDialog(L"RAM Disk SDI (*.sdi)\0*.sdi\0All files\0*.*\0", false);
    } else {
        Log(log, L"Auto-located boot.sdi: %s", sdi.c_str());
    }
    if (sdi.size() < 5 || !FileExistsW(sdi.c_str())) return;

    const bool disregard = IsDisregardIntegrityChecked();
    const std::wstring devGuid = NewBootGuid();
    const std::wstring ldrGuid = NewBootGuid();
    if (devGuid.empty() || ldrGuid.empty()) return;
    const std::wstring title = L"StarBoot WIM: " + std::wstring(PathFindFileNameW(wim.c_str())) +
                               (disregard ? L" [No Sig Check]" : L"");
    if (!ConfirmBootAction(L"Register RAM-disk WinPE/WIM entry?\n\nWIM: " + wim + L"\nSDI: " + sdi +
                           (disregard ? L"\nIntegrity/Sig Checks: DISREGARDED" : L""))) return;

    std::vector<std::wstring> cmds;
    cmds.push_back(L"/create " + devGuid + L" /d \"StarBoot RAM Disk\" /device");
    cmds.push_back(L"/set " + devGuid + L" ramdisksdidevice partition=" + sdi.substr(0, 2));
    cmds.push_back(L"/set " + devGuid + L" ramdisksdipath " + starboot::QuoteCommandArgW(sdi.substr(2)));
    cmds.push_back(L"/create " + ldrGuid + L" /d " + starboot::QuoteCommandArgW(title) + L" /application osloader");
    const std::wstring ramSpec = L"ramdisk=[" + wim.substr(0, 2) + L"]" + wim.substr(2) + L"," + devGuid;
    const std::wstring set = L"/set " + ldrGuid + L" ";
    cmds.push_back(set + L"device " + starboot::QuoteCommandArgW(ramSpec));
    cmds.push_back(set + L"osdevice " + starboot::QuoteCommandArgW(ramSpec));
    cmds.push_back(set + L"path " + (IsEFI() ? L"\\Windows\\System32\\winload.efi" : L"\\Windows\\System32\\winload.exe"));
    cmds.push_back(set + L"systemroot \\Windows");
    cmds.push_back(set + L"winpe yes");
    cmds.push_back(set + L"detecthal yes");
    if (disregard) {
        cmds.push_back(set + L"nointegritychecks on");
        cmds.push_back(set + L"testsigning on");
        cmds.push_back(set + L"loadoptions DISABLE_INTEGRITY_CHECKS");
    }
    cmds.push_back(L"/displayorder " + ldrGuid + L" /addlast");
    if (bootOnce) cmds.push_back(L"/bootsequence " + ldrGuid);

    if (ExecuteBcdSequence(log, cmds, "universal_wim_add", ldrGuid)) {
        Log(log, L"[OK] Registered RAM-disk WIM '%s' (%s).", title.c_str(), ldrGuid.c_str());
    } else {
        RunBcd(log, L"/delete " + devGuid, L"Cleanup");
    }
}

static void RegisterLegacyChainload(const std::wstring& fullSectorPath, bool isNtldr, bool bootOnce) {
    HWND log = UbCtl(IDC_UB_LOG);
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator."); return; }
    std::wstring path = fullSectorPath;
    if (path.empty()) {
        path = BootFileDialog(L"Legacy Bootloader / Sector (grldr.mbr;*.mbr;*.bin;ntldr)\0grldr.mbr;*.mbr;*.bin;ntldr\0All files\0*.*\0", false);
    }
    if (path.size() < 4 || path[1] != L':' || path[2] != L'\\' || !FileExistsW(path.c_str())) return;
    const std::wstring fname = PathFindFileNameW(path.c_str());
    if (_wcsicmp(fname.c_str(), L"ntldr") == 0) isNtldr = true;
    const std::wstring id = NewBootGuid();
    if (id.empty()) return;
    const std::wstring title = isNtldr ? L"Legacy Windows XP / 2003 (NTLDR)" : (L"Legacy Chainload: " + fname);

    if (!ConfirmBootAction(L"Register Legacy BIOS / CSM real-mode chainload entry?\n\nTitle: " + title +
                           L"\nFile: " + path + L"\n\nNote: Real-mode bootsector / NTLDR entries boot in Legacy BIOS / CSM mode."))
        return;

    auto cmds = starboot::BuildLegacyChainloadArgs(id, title, path.substr(0, 2), path.substr(2), isNtldr, bootOnce);
    if (ExecuteBcdSequence(log, cmds, "universal_legacy_add", id)) {
        Log(log, L"[OK] Registered legacy chainloader '%s' (%s).", title.c_str(), id.c_str());
    }
}

// 1-Click Clone Unrestricted Windows Entry (Disregard Integrity & Driver Signature Checks)
static void CloneUnrestrictedWindowsEntry() {
    HWND log = UbCtl(IDC_UB_LOG);
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator to create an unrestricted boot entry."); return; }

    std::wstring warn;
    if (g_sys.secureBoot == SecureBootState::Enabled) {
        warn = L"\n\n[POLICY NOTE] UEFI Secure Boot is currently ENABLED. Windows firmware policy usually blocks 'nointegritychecks' and 'testsigning' until Secure Boot is disabled in UEFI Setup.";
    }
    const bool noRec = SendMessageW(UbCtl(IDC_UB_NOREC_CHK), BM_GETCHECK, 0, 0) == BST_CHECKED;
    const bool oneShot = SendMessageW(UbCtl(IDC_UB_ONESHOT_CHK), BM_GETCHECK, 0, 0) == BST_CHECKED;

    std::wstring preview =
        L"Clone the current/default Windows boot entry into a separate unrestricted entry?\n\n"
        L"Flags applied ONLY to the cloned entry (original Windows entry stays untouched):\n"
        L"  \x2022 nointegritychecks on\n"
        L"  \x2022 testsigning on\n"
        L"  \x2022 loadoptions DISABLE_INTEGRITY_CHECKS\n"
        L"  \x2022 bootstatuspolicy IgnoreAllFailures\n" +
        std::wstring(noRec ? L"  \x2022 recoveryenabled No (skip WinRE loop)\n" : L"") +
        std::wstring(oneShot ? L"  \x2022 bootsequence (1-shot failsafe watchdog)\n" : L"") +
        L"\nHave your BitLocker recovery key ready or click 'BitLocker 1-Boot Suspend' first." + warn;
    if (!ConfirmBootAction(preview)) return;

    std::wstring jtx;
    if (!BackupBeforeBootEdit(&jtx, "clone_unrestricted")) return;

    const std::wstring sourceId = IsWinPE_() ? L"{default}" : L"{current}";
    std::wstring copyOut;
    if (!RunBcd(log, L"/copy " + sourceId + L" /d \"Windows (No Integrity / Sig Checks)\"", L"Unrestricted", &copyOut)) {
        // Fallback to {default} if {current} unavailable
        if (sourceId != L"{default}" &&
            !RunBcd(log, L"/copy {default} /d \"Windows (No Integrity / Sig Checks)\"", L"Unrestricted", &copyOut))
            return;
    }
    const std::wstring cloneId = starboot::ExtractFirstGuidW(copyOut);
    if (!IsLoaderGuid(cloneId)) {
        Log(log, L"Could not identify cloned loader GUID.");
        return;
    }

    starboot::UnrestrictedBootOptions opt;
    opt.noIntegrityChecks = true;
    opt.testSigning = true;
    opt.disableIntegrityOpt = true;
    opt.ignoreAllFailures = true;
    opt.disableRecoveryLoop = noRec;
    opt.showDriversSos = true;
    opt.oneShotWatchdog = oneShot;

    auto cmds = starboot::BuildUnrestrictedBcdArgs(cloneId, opt);
    bool allOk = true;
    for (const auto& c : cmds) {
        if (!RunBcd(log, c, L"Unrestricted")) allOk = false;
    }
    if (allOk) {
        UpdateJournalTxState(jtx, "COMMITTED");
        Log(log, L"[OK] Created unrestricted boot entry %s! Select 'Windows (No Integrity / Sig Checks)' at boot.", cloneId.c_str());
        SetStatus(L"Unrestricted boot entry created (original entry preserved)");
    } else {
        Log(log, L"[WARN] One or more flags were rejected by firmware policy (check Secure Boot). Entry GUID: %s", cloneId.c_str());
    }
}

static void RegisterSelectedUniversalTarget(bool bootOnce) {
    HWND lv = UbCtl(IDC_UB_LIST);
    HWND log = UbCtl(IDC_UB_LOG);
    int sel = ListView_GetNextItem(lv, -1, LVNI_SELECTED);
    if (sel < 0 || static_cast<size_t>(sel) >= g_ubTargets.size()) {
        Log(log, L"Select a discovered target from the list first (click 'Scan All Bootable Targets').");
        return;
    }
    const auto& t = g_ubTargets[sel];
    const std::wstring extraOpts = GetCtlText(UbCtl(IDC_UB_OPTS_EDIT));
    switch (t.kind) {
    case UniversalTargetKind::UefiApp:
    case UniversalTargetKind::LinuxEfistub:
        RegisterAnyEfiBinary(t.fullPath, t.displayName, extraOpts, bootOnce);
        break;
    case UniversalTargetKind::VhdxDisk:
        RegisterStandaloneVhdx(t.fullPath, bootOnce);
        break;
    case UniversalTargetKind::WimImage:
        RegisterWimWithAutoSdi(t.fullPath, bootOnce);
        break;
    case UniversalTargetKind::LegacyNtldr:
        RegisterLegacyChainload(t.fullPath, true, bootOnce);
        break;
    case UniversalTargetKind::LegacyBootSector:
        RegisterLegacyChainload(t.fullPath, false, bootOnce);
        break;
    case UniversalTargetKind::WindowsOs: {
        // Add Windows OS via bcdboot directly into active firmware/ESP!
        if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator."); return; }
        std::wstring esp = (IsEFI() && !g_selectedEspRoot.empty()) ? EnsureEspMountedLetter(g_selectedEspRoot, log) : L"";
        std::wstring cmd = L"bcdboot.exe " + starboot::QuoteCommandArgW(t.fullPath) +
                           (IsEFI() && esp.size() >= 2 ? L" /s " + esp.substr(0, 2) + L" /f UEFI" : (IsEFI() ? L" /f UEFI" : L" /f BIOS"));
        if (ConfirmBootAction(L"Register Windows installation into boot menu?\n\nCommand: " + cmd))
            RunCommandAsync(log, cmd, L"BCDBOOT");
        break;
    }
    }
}

static void CreateUniversalBootControls() {
    const int tab = 6;
    int y = kHeaderH + 46;
    const int L = 24;

    // Row 1: Universal scan & registration actions
    MkWnd(tab, L"BUTTON", L"Scan All Bootable Targets", BS_PUSHBUTTON | WS_TABSTOP, L, y, 184, 34, (HMENU)IDC_UB_SCAN);
    MkWnd(tab, L"BUTTON", L"Add Selected to Menu", BS_PUSHBUTTON | WS_TABSTOP, L + 190, y, 156, 34, (HMENU)IDC_UB_ADD_SEL);
    MkWnd(tab, L"BUTTON", L"Boot Selected Once", BS_PUSHBUTTON | WS_TABSTOP, L + 352, y, 146, 34, (HMENU)IDC_UB_BOOT_ONCE);
    MkWnd(tab, L"BUTTON", L"Browse Any .efi / Kernel", BS_PUSHBUTTON | WS_TABSTOP, L + 504, y, 168, 34, (HMENU)IDC_UB_ADD_EFI);
    MkWnd(tab, L"BUTTON", L"Add VHD/VHDX", BS_PUSHBUTTON | WS_TABSTOP, L + 678, y, 114, 34, (HMENU)IDC_UB_ADD_VHDX);
    MkWnd(tab, L"BUTTON", L"Add WIM", BS_PUSHBUTTON | WS_TABSTOP, L + 798, y, 82, 34, (HMENU)IDC_UB_ADD_WIM);
    MkWnd(tab, L"BUTTON", L"Add Legacy/XP/GRUB", BS_PUSHBUTTON | WS_TABSTOP, L + 886, y, 152, 34, (HMENU)IDC_UB_ADD_LEGACY);
    y += 40;

    // Row 2: Disregard Integrity / Signature Checks & Kernel Options
    HWND disChk = MkWnd(tab, L"BUTTON", L"Disregard Integrity && Sig Checks (No Verify / TestSigning)",
                        BS_AUTOCHECKBOX | WS_TABSTOP, L, y + 4, 386, 26, (HMENU)IDC_UB_DISREGARD_CHK);
    BootTip(disChk, L"Applies nointegritychecks on, testsigning on, loadoptions DISABLE_INTEGRITY_CHECKS, bootstatuspolicy IgnoreAllFailures (and /ForceUnsigned for driver injection).");
    MkWnd(tab, L"BUTTON", L"Skip WinRE Loop", BS_AUTOCHECKBOX | WS_TABSTOP, L + 392, y + 4, 134, 26, (HMENU)IDC_UB_NOREC_CHK);
    HWND oneChk = MkWnd(tab, L"BUTTON", L"1-Shot Watchdog", BS_AUTOCHECKBOX | WS_TABSTOP, L + 532, y + 4, 134, 26, (HMENU)IDC_UB_ONESHOT_CHK);
    SendMessageW(oneChk, BM_SETCHECK, BST_CHECKED, 0);
    MkWnd(tab, L"BUTTON", L"Clone Unrestricted Windows Entry", BS_PUSHBUTTON | WS_TABSTOP, L + 674, y, 234, 34, (HMENU)IDC_UB_CLONE_UNRES);
    y += 40;

    // Row 3: Custom kernel / EFI loadoptions input (for Linux EFISTUB or Windows custom switches)
    MkWnd(tab, L"STATIC", L"Kernel / EFI LoadOptions (optional):", SS_LEFT, L, y + 5, 232, 22, nullptr);
    HWND optEdit = MkWnd(tab, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, L + 236, y, 802, 28, (HMENU)IDC_UB_OPTS_EDIT, WS_EX_CLIENTEDGE);
    SendMessageW(optEdit, EM_SETCUEBANNER, FALSE,
                 reinterpret_cast<LPARAM>(L"e.g. root=UUID=... ro initrd=\\EFI\\Linux\\initramfs.img  (or DISABLE_INTEGRITY_CHECKS)"));
    y += 36;

    // Discovered bootable targets ListView
    MkList(tab, IDC_UB_LIST, L, y, 1120, 224);
    HWND lv = UbCtl(IDC_UB_LIST);
    SetWindowLongPtrW(lv, GWL_STYLE, GetWindowLongPtrW(lv, GWL_STYLE) | LVS_SINGLESEL | WS_TABSTOP);
    AddCol(lv, L"Bootable OS / Loader", 250, 0);
    AddCol(lv, L"Type", 140, 1);
    AddCol(lv, L"Arch / Signature", 160, 2);
    AddCol(lv, L"Path", 540, 3);
    y += 234;

    // Log
    HWND logEd = MkWnd(tab, L"EDIT", L"", WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                       L, y, 1120, 174, (HMENU)IDC_UB_LOG, WS_EX_CLIENTEDGE);
    SendMessageW(logEd, WM_SETFONT, reinterpret_cast<WPARAM>(g_fMono), TRUE);
}

static bool UniversalBootCommand(int id, int /*code*/) {
    switch (id) {
    case IDC_UB_SCAN:        ScanAllUniversalTargets(); return true;
    case IDC_UB_ADD_SEL:     RegisterSelectedUniversalTarget(false); return true;
    case IDC_UB_BOOT_ONCE:   RegisterSelectedUniversalTarget(true); return true;
    case IDC_UB_ADD_EFI: {
        wchar_t p[1024] = {};
        BrowseFile(g_hMain, L"UEFI Bootloader / EFISTUB Kernel (*.efi;vmlinuz*;bzImage*)\0*.efi;vmlinuz*;bzImage*\0All files (*.*)\0*.*\0", p, ARRAYSIZE(p));
        if (p[0]) {
            const bool oneShot = SendMessageW(UbCtl(IDC_UB_ONESHOT_CHK), BM_GETCHECK, 0, 0) == BST_CHECKED;
            RegisterAnyEfiBinary(p, L"", GetCtlText(UbCtl(IDC_UB_OPTS_EDIT)), oneShot);
        }
        return true;
    }
    case IDC_UB_ADD_VHDX:
        RegisterStandaloneVhdx(L"", SendMessageW(UbCtl(IDC_UB_ONESHOT_CHK), BM_GETCHECK, 0, 0) == BST_CHECKED);
        return true;
    case IDC_UB_ADD_WIM:
        RegisterWimWithAutoSdi(L"", SendMessageW(UbCtl(IDC_UB_ONESHOT_CHK), BM_GETCHECK, 0, 0) == BST_CHECKED);
        return true;
    case IDC_UB_ADD_LEGACY:
        RegisterLegacyChainload(L"", false, SendMessageW(UbCtl(IDC_UB_ONESHOT_CHK), BM_GETCHECK, 0, 0) == BST_CHECKED);
        return true;
    case IDC_UB_CLONE_UNRES: CloneUnrestrictedWindowsEntry(); return true;
    default: return false;
    }
}
