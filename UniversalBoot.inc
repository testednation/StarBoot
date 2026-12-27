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
    IDC_UB_DSE_PROBE,
    IDC_UB_FIX_HVCI,
    IDC_UB_F7_BOOT,
    IDC_UB_SELFSIGN,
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

// ============================================================================
// Windows 10 / 11 Integrity & Driver Signature Enforcement (DSE) Fixer Suite
// ============================================================================
static DWORD ReadRegDwordOrDefault(HKEY root, const wchar_t* subkey, const wchar_t* value, DWORD defVal) {
    HKEY hk = nullptr;
    DWORD out = defVal, cb = sizeof(out);
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ, &hk) == ERROR_SUCCESS) {
        RegQueryValueExW(hk, value, nullptr, nullptr, reinterpret_cast<LPBYTE>(&out), &cb);
        RegCloseKey(hk);
    }
    return out;
}

static starboot::Win1011DseState CollectWin1011DseState(HWND log) {
    starboot::Win1011DseState st;
    ScanSystemSnapshot();
    st.secureBootOn = (g_sys.secureBoot == SecureBootState::Enabled);

    // Inspect target SYSTEM hive (live HKLM\SYSTEM or offline RegLoadAppKeyW)
    wchar_t curWin[MAX_PATH] = {};
    GetWindowsDirectoryW(curWin, MAX_PATH);
    const bool liveSelf = !IsWinPE_() && (g_selectedWindowsDir.empty() || _wcsicmp(curWin, g_selectedWindowsDir.c_str()) == 0);
    HKEY hSys = nullptr;
    std::wstring cs = L"CurrentControlSet";
    if (liveSelf) {
        RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM", 0, KEY_READ, &hSys);
    } else if (!g_selectedWindowsDir.empty()) {
        hSys = OpenOfflineSystemHive(g_selectedWindowsDir, KEY_READ, cs, log);
    }
    if (hSys) {
        const std::wstring hvciKey = cs + L"\\Control\\DeviceGuard\\Scenarios\\HypervisorEnforcedCodeIntegrity";
        const std::wstring dgKey   = cs + L"\\Control\\DeviceGuard";
        const std::wstring ciKey   = cs + L"\\Control\\CI\\Config";
        st.hvciEnabled     = (ReadRegDwordOrDefault(hSys, hvciKey.c_str(), L"Enabled", 0) != 0);
        st.hvciUefiLocked  = (ReadRegDwordOrDefault(hSys, hvciKey.c_str(), L"Locked", 0) != 0);
        st.vbsEnabled      = (ReadRegDwordOrDefault(hSys, dgKey.c_str(), L"EnableVirtualizationBasedSecurity", 0) != 0);
        st.vulnBlocklistOn = (ReadRegDwordOrDefault(hSys, ciKey.c_str(), L"VulnerableDriverBlocklistEnable", 1) != 0);
        RegCloseKey(hSys);
    }

    // Check active WDAC/CI .cip policy files on ESP
    if (!g_selectedEspRoot.empty()) {
        std::wstring esp = g_selectedEspRoot;
        if (esp.compare(0, 10, L"\\\\?\\Volume") == 0 && IsAdmin_()) {
            std::wstring m = EnsureEspMountedLetter(esp);
            if (!m.empty()) esp = m;
        }
        WIN32_FIND_DATAW fd = {};
        HANDLE fh = FindFirstFileW((esp + L"EFI\\Microsoft\\Boot\\CiPolicies\\Active\\*.cip").c_str(), &fd);
        if (fh != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) ++st.activeCiPolicies;
            } while (FindNextFileW(fh, &fd));
            FindClose(fh);
        }
    }
    return st;
}

static void ProbeWin1011DseBlockers() {
    HWND log = UbCtl(IDC_UB_LOG);
    Log(log, L"=== Windows 10/11 Integrity & Driver Signature Blocker Check ===");
    const auto st = CollectWin1011DseState(log);
    Log(log, L"  UEFI Secure Boot:           %s", st.secureBootOn ? L"ON (BLOCKS BCD flags!)" : L"OFF / Legacy BIOS (OK)");
    Log(log, L"  HVCI (Memory Integrity):    %s%s", st.hvciEnabled ? L"ON (OVERRIDES BCD!)" : L"OFF (OK)",
        st.hvciUefiLocked ? L" [UEFI LOCKED]" : L"");
    Log(log, L"  VBS (Device Guard):         %s", st.vbsEnabled ? L"ON" : L"OFF (OK)");
    Log(log, L"  Vulnerable Driver Blocklist:%s", st.vulnBlocklistOn ? L" ON (blocks older/unsigned .sys)" : L" OFF (OK)");
    Log(log, L"  ESP Active WDAC Policies:   %d (.cip file(s))", st.activeCiPolicies);

    const auto diag = starboot::EvaluateWin1011DseState(st);
    for (const auto& b : diag.blockers) Log(log, L"%s", b.c_str());
    for (const auto& f : diag.fixes)    Log(log, L"  -> %s", f.c_str());
    SetStatus(diag.blockers.empty() ? L"No Win10/11 DSE blockers detected"
                                    : L"Found Win10/11 DSE blockers — see log for 1-click fixes");
}

static void DisableHvciAndBlocklist() {
    HWND log = UbCtl(IDC_UB_LOG);
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator to disable HVCI & Vulnerable Driver Blocklist."); return; }

    wchar_t curWin[MAX_PATH] = {};
    GetWindowsDirectoryW(curWin, MAX_PATH);
    const bool liveSelf = !IsWinPE_() && (g_selectedWindowsDir.empty() || _wcsicmp(curWin, g_selectedWindowsDir.c_str()) == 0);
    const std::wstring targetLabel = liveSelf ? L"Live Windows (HKLM\\SYSTEM)" : g_selectedWindowsDir;

    if (!ConfirmBootAction(L"Disable Windows 10/11 HVCI (Memory Integrity), VBS, and Microsoft Vulnerable Driver Blocklist?\n\n"
                           L"Target: " + targetLabel + L"\n\n"
                           L"Changes (reversible via rollback journal):\n"
                           L"  \x2022 HypervisorEnforcedCodeIntegrity\\Enabled = 0\n"
                           L"  \x2022 DeviceGuard\\EnableVirtualizationBasedSecurity = 0\n"
                           L"  \x2022 CI\\Config\\VulnerableDriverBlocklistEnable = 0\n\n"
                           L"Reboot required for changes to take effect.")) return;

    HKEY hSys = nullptr;
    std::wstring cs = L"CurrentControlSet";
    if (liveSelf) {
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM", 0, KEY_READ | KEY_WRITE, &hSys) != ERROR_SUCCESS) {
            Log(log, L"Could not open HKLM\\SYSTEM for write.");
            return;
        }
    } else {
        hSys = OpenOfflineSystemHive(g_selectedWindowsDir, KEY_READ | KEY_WRITE, cs, log);
        if (!hSys) return;
    }

    auto setDword = [&](const std::wstring& sub, const wchar_t* name, DWORD val, DWORD& origOut) -> bool {
        HKEY hk = nullptr;
        if (RegCreateKeyExW(hSys, sub.c_str(), 0, nullptr, 0, KEY_READ | KEY_WRITE, nullptr, &hk, nullptr) != ERROR_SUCCESS)
            return false;
        DWORD cb = sizeof(origOut);
        origOut = 1;
        RegQueryValueExW(hk, name, nullptr, nullptr, reinterpret_cast<LPBYTE>(&origOut), &cb);
        LONG r = RegSetValueExW(hk, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&val), sizeof(val));
        RegCloseKey(hk);
        return r == ERROR_SUCCESS;
    };

    DWORD origHvci = 0, origVbs = 0, origBlk = 1;
    bool ok1 = setDword(cs + L"\\Control\\DeviceGuard\\Scenarios\\HypervisorEnforcedCodeIntegrity", L"Enabled", 0, origHvci);
    bool ok2 = setDword(cs + L"\\Control\\DeviceGuard", L"EnableVirtualizationBasedSecurity", 0, origVbs);
    bool ok3 = setDword(cs + L"\\Control\\CI\\Config", L"VulnerableDriverBlocklistEnable", 0, origBlk);
    RegFlushKey(hSys);
    RegCloseKey(hSys);

    std::string extra = "hvci=" + std::to_string(origHvci) + ";vbs=" + std::to_string(origVbs) + ";blocklist=" + std::to_string(origBlk);
    std::wstring jtx = BeginJournalTx("disable_hvci_blocklist", targetLabel, L"", extra);
    if (ok1 || ok2 || ok3) {
        UpdateJournalTxState(jtx, "COMMITTED");
        Log(log, L"[OK] Disabled HVCI=%s, VBS=%s, VulnerableDriverBlocklist=%s (originals journaled). Reboot to apply.",
            ok1 ? L"0" : L"err", ok2 ? L"0" : L"err", ok3 ? L"0" : L"err");
        SetStatus(L"HVCI & Driver Blocklist disabled — reboot required");
    } else {
        Log(log, L"[ERROR] Could not update HVCI / CI registry keys.");
    }
}

// Works EVEN WITH UEFI SECURE BOOT ON!
// Schedules Windows Advanced Startup Settings on next reboot so user simply presses 7 / F7
// ("Disable driver signature enforcement") without touching Secure Boot or UEFI settings.
static void TriggerF7OneTimeDseBoot() {
    HWND log = UbCtl(IDC_UB_LOG);
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator."); return; }
    if (!ConfirmBootAction(L"Schedule Windows Startup Settings (F7 — Disable Driver Signature Enforcement) for next boot?\n\n"
                           L"Why this works on Windows 10/11:\n"
                           L"  \x2022 Works EVEN WHEN UEFI Secure Boot is ENABLED!\n"
                           L"  \x2022 Sets: bcdedit /set {current} onetimeadvancedoptions on\n"
                           L"  \x2022 On restart, press key [7] or [F7] for 'Disable driver signature enforcement'.\n\n"
                           L"Set this flag now?")) return;
    if (!RunBcd(log, L"/set {current} onetimeadvancedoptions on", L"F7 DSE")) {
        // Fallback: shutdown /r /o launches WinRE Startup Settings directly
        Log(log, L"onetimeadvancedoptions returned error — you can reboot into WinRE Advanced Startup via 'shutdown /r /o /t 0'.");
    } else {
        Log(log, L"[OK] Armed F7 Startup Settings for next boot! Press [7] or [F7] when the menu appears.");
        SetStatus(L"F7 One-Time DSE Boot armed — restart and press 7 / F7");
    }
    if (MessageBoxW(g_hMain, L"Restart into the Windows Startup Settings menu now?\n\n(Save all open work first! Press [7] or [F7] at the menu.)",
                    L"Restart to F7 DSE Menu", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) == IDYES) {
        wchar_t sysDir[MAX_PATH] = {};
        if (GetSystemDirectoryW(sysDir, MAX_PATH)) {
            std::wstring cmd = starboot::QuoteCommandArgW(std::wstring(sysDir) + L"\\shutdown.exe") + L" /r /t 0";
            RunCapture(log, cmd.c_str(), L"REBOOT");
        }
    }
}

// Self-Sign any unsigned .sys / .cat driver using Windows built-in PowerShell (zero WDK needed!)
// Installs a local StarBoot Test Code-Signing cert into LocalMachine\Root + TrustedPublisher
// so Windows 10/11 loads the driver persistently under 'testsigning on' (Secure Boot OFF + HVCI OFF).
static void SelfSignDriverForTestMode() {
    HWND log = UbCtl(IDC_UB_LOG);
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator to create/trust a local test-signing cert and sign a driver."); return; }
    wchar_t drvPath[1024] = {};
    BrowseFile(g_hMain, L"Driver / Catalog / Binary (*.sys;*.cat;*.exe;*.dll)\0*.sys;*.cat;*.exe;*.dll\0All files (*.*)\0*.*\0",
               drvPath, ARRAYSIZE(drvPath));
    if (!drvPath[0] || !FileExistsW(drvPath)) return;

    const std::wstring target = drvPath;
    if (target.find_first_of(L"'\"\r\n") != std::wstring::npos) {
        Log(log, L"Driver path contains unsupported quote characters.");
        return;
    }
    if (!ConfirmBootAction(L"Self-sign this driver for persistent Windows 10/11 Test Mode loading?\n\n"
                           L"File: " + target + L"\n\n"
                           L"Why this fixes Windows 10/11:\n"
                           L"  \x2022 Windows 10/11 x64 refuses completely unsigned .sys drivers even with testsigning=on.\n"
                           L"  \x2022 StarBoot will create/reuse a local 'StarBoot Local Test Signing' cert,\n"
                           L"    trust it in LocalMachine\\Root + TrustedPublisher, and sign the file.\n"
                           L"  \x2022 A pre-signing backup copy (.orig) will be saved first.")) return;

    const std::wstring bak = target + L".starboot.orig";
    if (!FileExistsW(bak.c_str())) CopyFileW(target.c_str(), bak.c_str(), TRUE);

    std::wstring ps =
        L"powershell.exe -NoProfile -ExecutionPolicy Bypass -Command \""
        L"$c = Get-ChildItem Cert:\\LocalMachine\\My | Where-Object { $_.Subject -eq 'CN=StarBoot Local Test Signing' } | Select-Object -First 1; "
        L"if (-not $c) { "
        L"  $c = New-SelfSignedCertificate -Type CodeSigningCert -Subject 'CN=StarBoot Local Test Signing' -CertStoreLocation Cert:\\LocalMachine\\My -NotAfter (Get-Date).AddYears(10); "
        L"  $cer = Join-Path $env:TEMP 'StarBootTestCert.cer'; "
        L"  Export-Certificate -Cert $c -FilePath $cer -Force | Out-Null; "
        L"  Import-Certificate -FilePath $cer -CertStoreLocation Cert:\\LocalMachine\\Root | Out-Null; "
        L"  Import-Certificate -FilePath $cer -CertStoreLocation Cert:\\LocalMachine\\TrustedPublisher | Out-Null; "
        L"  Remove-Item $cer -ErrorAction SilentlyContinue; "
        L"}; "
        L"$r = Set-AuthenticodeSignature -FilePath '" + target + L"' -Certificate $c -HashAlgorithm SHA256; "
        L"Write-Output ('Status: ' + $r.Status + ' | ' + $r.StatusMessage + ' | Thumbprint: ' + $c.Thumbprint)\"";

    Log(log, L"Self-signing driver for persistent Win10/11 Test Mode: %s", target.c_str());
    RunCommandAsync(log, ps, L"SELF-SIGN");
}

// 1-Click Clone Unrestricted Windows Entry (Upgraded for Windows 10/11!)
// Sets hypervisorlaunchtype=off + debug=on (dbgsettings local) + testsigning=on + nointegritychecks=on
// so Windows 10/11 ci.dll ACTUALLY honors nointegritychecks when Secure Boot is OFF!
static void CloneUnrestrictedWindowsEntry() {
    HWND log = UbCtl(IDC_UB_LOG);
    if (!IsAdmin_()) { Log(log, L"Run StarBoot as Administrator to create an unrestricted boot entry."); return; }

    const auto st = CollectWin1011DseState(log);
    if (st.secureBootOn) {
        int choice = MessageBoxW(g_hMain,
            L"UEFI Secure Boot is currently ENABLED!\n\n"
            L"On Windows 10/11, Secure Boot blocks bcdedit from setting 'nointegritychecks', 'testsigning', and 'debug'\n"
            L"(\"The value is protected by Secure Boot policy\").\n\n"
            L"Choose how to proceed:\n"
            L"  \x2022 YES = Arm 'F7 One-Time DSE Boot' (works RIGHT NOW with Secure Boot ON!)\n"
            L"  \x2022 NO  = Restart into UEFI Setup so you can disable Secure Boot for persistent mode\n"
            L"  \x2022 CANCEL = Do nothing",
            L"Secure Boot Blocks BCD Integrity Flags", MB_YESNOCANCEL | MB_ICONWARNING);
        if (choice == IDYES) TriggerF7OneTimeDseBoot();
        else if (choice == IDNO) RestartIntoFirmware();
        return;
    }

    const bool noRec = SendMessageW(UbCtl(IDC_UB_NOREC_CHK), BM_GETCHECK, 0, 0) == BST_CHECKED;
    const bool oneShot = SendMessageW(UbCtl(IDC_UB_ONESHOT_CHK), BM_GETCHECK, 0, 0) == BST_CHECKED;

    std::wstring preview =
        L"Clone the current/default Windows boot entry into a Win10/11-compatible unrestricted entry?\n\n"
        L"Why this actually works on Windows 10/11 (original stock entry stays untouched):\n"
        L"  \x2022 hypervisorlaunchtype off  (stops HVCI/VBS from overriding BCD)\n"
        L"  \x2022 debug on + dbgsettings local  (makes Win10/11 ci.dll honor nointegritychecks!)\n"
        L"  \x2022 nointegritychecks on + testsigning on\n"
        L"  \x2022 loadoptions DISABLE_INTEGRITY_CHECKS + bootstatuspolicy IgnoreAllFailures\n" +
        std::wstring(noRec ? L"  \x2022 recoveryenabled No (skip WinRE loop)\n" : L"") +
        std::wstring(oneShot ? L"  \x2022 bootsequence (1-shot failsafe watchdog)\n" : L"") +
        std::wstring((st.hvciEnabled || st.vulnBlocklistOn)
            ? L"\n[TIP] HVCI or Vulnerable Driver Blocklist is still ON in registry — also click 'Disable HVCI & Blocklist'!"
            : L"") +
        L"\nHave your BitLocker recovery key ready or click 'BitLocker 1-Boot Suspend' first.";
    if (!ConfirmBootAction(preview)) return;

    std::wstring jtx;
    if (!BackupBeforeBootEdit(&jtx, "clone_unrestricted")) return;

    const std::wstring sourceId = IsWinPE_() ? L"{default}" : L"{current}";
    std::wstring copyOut;
    if (!RunBcd(log, L"/copy " + sourceId + L" /d \"Windows (Unrestricted / No Sig Check)\"", L"Unrestricted", &copyOut)) {
        if (sourceId != L"{default}" &&
            !RunBcd(log, L"/copy {default} /d \"Windows (Unrestricted / No Sig Check)\"", L"Unrestricted", &copyOut))
            return;
    }
    const std::wstring cloneId = starboot::ExtractFirstGuidW(copyOut);
    if (!IsLoaderGuid(cloneId)) {
        Log(log, L"Could not identify cloned loader GUID.");
        return;
    }

    // Configure local kernel debugging transport so 'debug on' never stalls waiting on COM1!
    RunBcd(log, L"/dbgsettings local", L"Unrestricted");

    starboot::UnrestrictedBootOptions opt;
    opt.disableHypervisor = true;
    opt.noIntegrityChecks = true;
    opt.testSigning = true;
    opt.enableKernelDebug = true;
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
        Log(log, L"[OK] Created Win10/11 Unrestricted Entry %s (hypervisorlaunchtype=off, debug=on, testsigning=on, nointegritychecks=on)!", cloneId.c_str());
        Log(log, L"Tip: For unsigned .sys drivers without kernel debug, use 'Self-Sign Driver (.sys)' so Test Mode loads them cleanly.");
        SetStatus(L"Win10/11 Unrestricted boot entry created");
    } else {
        Log(log, L"[WARN] One or more flags were rejected by firmware policy. Click 'Check Win10/11 DSE Blockers' or 'F7 One-Time DSE Boot'.");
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

    // Row 1: Universal scan & multi-OS registration actions
    MkWnd(tab, L"BUTTON", L"Scan All Bootable Targets", BS_PUSHBUTTON | WS_TABSTOP, L, y, 184, 32, (HMENU)IDC_UB_SCAN);
    MkWnd(tab, L"BUTTON", L"Add Selected to Menu", BS_PUSHBUTTON | WS_TABSTOP, L + 190, y, 152, 32, (HMENU)IDC_UB_ADD_SEL);
    MkWnd(tab, L"BUTTON", L"Boot Selected Once", BS_PUSHBUTTON | WS_TABSTOP, L + 348, y, 142, 32, (HMENU)IDC_UB_BOOT_ONCE);
    MkWnd(tab, L"BUTTON", L"Browse Any .efi / Kernel", BS_PUSHBUTTON | WS_TABSTOP, L + 496, y, 166, 32, (HMENU)IDC_UB_ADD_EFI);
    MkWnd(tab, L"BUTTON", L"Add VHD/VHDX", BS_PUSHBUTTON | WS_TABSTOP, L + 668, y, 112, 32, (HMENU)IDC_UB_ADD_VHDX);
    MkWnd(tab, L"BUTTON", L"Add WIM", BS_PUSHBUTTON | WS_TABSTOP, L + 786, y, 80, 32, (HMENU)IDC_UB_ADD_WIM);
    MkWnd(tab, L"BUTTON", L"Add Legacy/XP/GRUB", BS_PUSHBUTTON | WS_TABSTOP, L + 872, y, 154, 32, (HMENU)IDC_UB_ADD_LEGACY);
    y += 38;

    // Row 2: Windows 10/11 Integrity & Driver Signature Fixes
    MkWnd(tab, L"BUTTON", L"Check Win10/11 DSE Blockers", BS_PUSHBUTTON | WS_TABSTOP, L, y, 206, 32, (HMENU)IDC_UB_DSE_PROBE);
    MkWnd(tab, L"BUTTON", L"Disable HVCI && Blocklist", BS_PUSHBUTTON | WS_TABSTOP, L + 212, y, 182, 32, (HMENU)IDC_UB_FIX_HVCI);
    MkWnd(tab, L"BUTTON", L"F7 One-Time DSE Boot", BS_PUSHBUTTON | WS_TABSTOP, L + 400, y, 168, 32, (HMENU)IDC_UB_F7_BOOT);
    MkWnd(tab, L"BUTTON", L"Self-Sign Driver (.sys)", BS_PUSHBUTTON | WS_TABSTOP, L + 574, y, 162, 32, (HMENU)IDC_UB_SELFSIGN);
    MkWnd(tab, L"BUTTON", L"Clone Unrestricted Entry", BS_PUSHBUTTON | WS_TABSTOP, L + 742, y, 184, 32, (HMENU)IDC_UB_CLONE_UNRES);
    y += 38;

    // Row 3: Opt-in flags + custom kernel/EFI loadoptions
    HWND disChk = MkWnd(tab, L"BUTTON", L"Disregard Sig/Integrity (HVCI off + Debug + TestSign)",
                        BS_AUTOCHECKBOX | WS_TABSTOP, L, y + 3, 366, 24, (HMENU)IDC_UB_DISREGARD_CHK);
    BootTip(disChk, L"Applies hypervisorlaunchtype=off, debug=on, nointegritychecks=on, testsigning=on, IgnoreAllFailures, and /ForceUnsigned for DISM driver injection.");
    MkWnd(tab, L"BUTTON", L"Skip WinRE Loop", BS_AUTOCHECKBOX | WS_TABSTOP, L + 370, y + 3, 130, 24, (HMENU)IDC_UB_NOREC_CHK);
    HWND oneChk = MkWnd(tab, L"BUTTON", L"1-Shot Watchdog", BS_AUTOCHECKBOX | WS_TABSTOP, L + 504, y + 3, 130, 24, (HMENU)IDC_UB_ONESHOT_CHK);
    SendMessageW(oneChk, BM_SETCHECK, BST_CHECKED, 0);
    HWND optEdit = MkWnd(tab, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, L + 640, y + 1, 480, 27, (HMENU)IDC_UB_OPTS_EDIT, WS_EX_CLIENTEDGE);
    SendMessageW(optEdit, EM_SETCUEBANNER, FALSE,
                 reinterpret_cast<LPARAM>(L"Optional Kernel/EFI LoadOptions (e.g. root=UUID=... initrd=\\initramfs.img)"));
    y += 34;

    // Discovered bootable targets ListView
    MkList(tab, IDC_UB_LIST, L, y, 1120, 200);
    HWND lv = UbCtl(IDC_UB_LIST);
    SetWindowLongPtrW(lv, GWL_STYLE, GetWindowLongPtrW(lv, GWL_STYLE) | LVS_SINGLESEL | WS_TABSTOP);
    AddCol(lv, L"Bootable OS / Loader", 250, 0);
    AddCol(lv, L"Type", 140, 1);
    AddCol(lv, L"Arch / Signature", 160, 2);
    AddCol(lv, L"Path", 540, 3);
    y += 208;

    // Log
    HWND logEd = MkWnd(tab, L"EDIT", L"", WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                       L, y, 1120, 172, (HMENU)IDC_UB_LOG, WS_EX_CLIENTEDGE);
    SendMessageW(logEd, WM_SETFONT, reinterpret_cast<WPARAM>(g_fMono), TRUE);
}

static bool UniversalBootCommand(int id, int /*code*/) {
    switch (id) {
    case IDC_UB_SCAN:        ScanAllUniversalTargets(); return true;
    case IDC_UB_ADD_SEL:     RegisterSelectedUniversalTarget(false); return true;
    case IDC_UB_BOOT_ONCE:   RegisterSelectedUniversalTarget(true); return true;
    case IDC_UB_DSE_PROBE:   ProbeWin1011DseBlockers(); return true;
    case IDC_UB_FIX_HVCI:    DisableHvciAndBlocklist(); return true;
    case IDC_UB_F7_BOOT:     TriggerF7OneTimeDseBoot(); return true;
    case IDC_UB_SELFSIGN:    SelfSignDriverForTestMode(); return true;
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
