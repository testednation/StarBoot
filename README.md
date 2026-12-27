# StarBoot v2.2.0

A **bulletproof, zero-dependency** Win32 C++17 GUI universal multi-OS boot manager, boot-image toolkit, WinRE/WinPE recovery suite, offline 0x7B & BSOD analyzer, safe BCD/UEFI/GPT editor, and long-path file rescue utility for Windows (x64 & x86).

![StarBoot v2.2.0 Universal Boot & Win10/11 DSE Fixer](screenshots/starboot.png)

## What's New in v2.2.0 ("Windows 10/11 Integrity & DSE Fixer")

Why `bcdedit /set nointegritychecks on` alone fails on Windows 10/11 — and how StarBoot v2.2.0 fixes every layer:

- **1-Click `Check Win10/11 DSE Blockers`**: Probes all 5 real Windows 10/11 blockers in one click — **UEFI Secure Boot** (which blocks `bcdedit` with *"The value is protected by Secure Boot policy"*), **HVCI / Memory Integrity** (which overrides BCD inside the hypervisor), **VBS (Device Guard)**, **Microsoft Vulnerable Driver Blocklist**, and active **ESP WDAC `.cip` policies**.
- **1-Click `Disable HVCI & Blocklist` (Live & Offline `SYSTEM` Hive)**: Safely disables `HypervisorEnforcedCodeIntegrity\Enabled`, `EnableVirtualizationBasedSecurity`, and `VulnerableDriverBlocklistEnable` with SHA-256 rollback journaling so HVCI & the driver blocklist stop rejecting custom/legacy `.sys` drivers.
- **1-Click `F7 One-Time DSE Boot` (Works EVEN WITH Secure Boot ON!)**: Sets `bcdedit /set {current} onetimeadvancedoptions on` and offers instant reboot directly into Windows Startup Settings where pressing **7 / F7** disables Driver Signature Enforcement cleanly for that boot.
- **1-Click `Self-Sign Driver (.sys)` (Zero WDK Required)**: Because Windows 10/11 x64 refuses *completely unsigned* `.sys` drivers even under `testsigning on`, StarBoot creates/reuses a local `StarBoot Local Test Signing` code-signing certificate, installs it into `LocalMachine\Root` + `TrustedPublisher`, backs up `.orig`, and Authenticode-signs the driver with SHA-256 for persistent Test Mode loading.
- **Upgraded `Clone Unrestricted Entry` for Windows 10/11**: Configures the full working Windows 10/11 stack (`hypervisorlaunchtype off` + `dbgsettings local` + `debug on` so `ci.dll` honors `nointegritychecks` + `nointegritychecks on` + `testsigning on` + `bootstatuspolicy IgnoreAllFailures`) — and if Secure Boot is ON, offers immediate **F7 One-Time DSE Boot** or **Restart into UEFI Setup** instead of failing cryptically.

## Universal Boot Manager (v2.1.0+)

- **Universal Multi-OS & Multi-Format Boot Manager (`Universal Boot` tab)**:
  - **1-Click Universal Scanner**: Scans all disks & partitions (auto-mounting unlettered FAT32 ESPs safely) to discover Windows (Vista–11 + legacy XP/2003 `ntldr`), Linux (**GRUB2** for Ubuntu/Debian/Fedora/Arch/openSUSE/Kali/Manjaro, **systemd-boot**, **shim**), **rEFInd**, **OpenCore**, **Clover**, **Ventoy**, **FreeBSD**, **UEFI Shell**, **MemTest86**, **Linux EFISTUB kernels** (`vmlinuz`/`bzImage`), standalone **VHD/VHDX**, **WIM/WinPE**, and Legacy BIOS **GRUB4DOS** (`grldr.mbr`) / VBR chainloaders.
  - **Built-In PE/UEFI Binary Inspector**: Verifies x64 / IA32 / ARM64 architecture, `EFI_APPLICATION` subsystem, and Authenticode certificate table presence before registering any `.efi` binary.
  - **Direct Linux EFISTUB & Custom `.efi` Boot**: Register any `.efi` application or Linux EFISTUB kernel with custom kernel `loadoptions` + 1-shot UEFI `BootNext` watchdog.
  - **Standalone VHD/VHDX, Auto-`boot.sdi` WIM & Legacy BIOS/CSM Chainloader** + `/ForceUnsigned` offline INF driver injection.

## Core Resilience Highlights (v2.0.0+)

- **Non-Blocking Async Engine**: Job-Object worker threads (`JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`) with live log streaming, DISM/SFC percentage progress bar, explicit **Cancel**, UTF-8/UTF-16/OEM auto-decoding, and non-hanging stdin for `bootrec /rebuildbcd`.
- **Unified WinRE / Offline-Target Recovery Bar**: All tabs share a verified Target OS + auto-mounted/auto-unmounted FAT32 ESP (never accidentally runs `bcdboot X:\Windows` in WinRE).
- **Locale-Independent BCD Hive Reader (`RegLoadAppKeyW`)**: Reads offline BCD stores directly via binary element IDs — works identically on English, German, French, Spanish, Japanese, and other localized Windows/WinRE builds.
- **SHA-256 Write-Ahead Rollback Journal**: Atomic `.tmp` + flush + rename pre-change backups with SHA-256 tamper verification and automatic detection of interrupted transactions on startup.
- **BitLocker, Secure Boot & SMART Pre-Flight Guards**: Detects `-FVE-FS-` BitLocker volumes, offers **1-Boot BitLocker Protector Suspend**, checks UEFI Secure Boot state before `testsigning`/`nointegritychecks`, audits ESP free space (<15 MB warning), and queries disk SMART health before heavy repairs.
- **Deep Offline 0x7B & BSOD Diagnostics (`Diagnostics & BSOD` tab)**:
  - Inspects offline `SYSTEM` hive for disabled boot-start storage drivers (`storahci`, `stornvme`, `iaStorV`, `iaStorVD`, `vmd`, `pciide`) with **1-Click Enable Start=0** + rollback journal.
  - Audits DiskDrive/Volume/SCSI `UpperFilters`/`LowerFilters`, scans missing PCI storage/Intel VMD controllers (`SetupAPI`), injects storage INFs (`drvload` + `dism /Add-Driver` with optional `/ForceUnsigned`), reverts stuck `WinSxS\pending.xml` Windows Updates, runs offline SFC, and restores corrupt `SYSTEM` hives from `RegBack` or Volume Shadow Copies.
  - **Reversible Offline Driver Quarantine**: Verifies driver signatures (`WinVerifyTrust`), blocks boot-critical storage/core drivers from accidental disabling, and journals original `Start` types for instant Restore from WinRE.
  - **Zero-Dependency Offline BSOD Crash Dump Parser**: Parses `MDMP` minidumps and `PAGEDU64`/`PAGEDUMP` kernel dumps directly in pure C++ (no WinDbg or internet required) with a 30+ Stop-Code advisor and faulting module resolution.
- **4Kn + GPT CRC32 Mirror Repair & UEFI NVRAM Snapshot**: Validates Primary ↔ Backup GPT headers and partition entry tables (both 512B and 4096B 4Kn sectors), repairs damaged GPT mirrors with backup, and snapshots/restores UEFI `BootOrder` & `Boot####` NVRAM variables.
- **Resilient Long-Path File Rescue & Upgraded DISM Imaging**:
  - Async `\\?\` extended-length file copy engine with explicit junction/symlink safety, **Bad-Sector Rescue** retry mode for dying drives, optional **SHA-256 verification**, and a Volume / ESP / **Volume Shadow Copy (VSS)** quick-picker.
  - Multi-index WIM/ESD picker, `/CheckIntegrity /Verify` toggle, pre-flight free-space check, FAT32 3800 MB WIM splitting, ESD ↔ WIM conversion, and **1-Click Inject StarBoot into WinRE (`winre.wim`)**.
- **Zero External DLL Dependencies**: Statically linked MinGW-w64 x64 & x86 single-EXE binaries verified via automated PE import table audits (only stock Windows system DLLs — runs cleanly inside bare WinPE/WinRE).

## Download

Get the latest compiled x64 & x86 binaries, portable ZIPs, Inno Setup installers, and `SHA256SUMS.txt` on the **[GitHub Releases page](https://github.com/testednation/StarBoot/releases/tag/v2.2.0)**:

- `StarBoot-v2.2.0-x64.exe` (Standalone 64-bit EXE, zero dependencies)
- `StarBoot-v2.2.0-x86.exe` (Standalone 32-bit EXE, zero dependencies)
- `StarBoot-v2.2.0-portable-x64.zip` / `StarBoot-v2.2.0-portable-x86.zip`
- `StarBoot-v2.2.0-setup-x64.exe` / `StarBoot-v2.2.0-setup-x86.exe` (Inno Setup installers)
- `SHA256SUMS.txt`

## Build & Verify

### Linux / WSL Cross-Compilation (x64 + x86 + Unit Tests + PE Audit)
```bash
sudo apt-get install -y g++-mingw-w64-x86-64 g++-mingw-w64-i686 zip
bash scripts/build-all.sh
```

### Windows Native Build (MinGW-w64 / w64devkit)
```cmd
build.bat
```

## Architecture
- [`StarBoot.cpp`](StarBoot.cpp) — Win32 Fluent GUI, global Recovery Target bar, Boot Fixer, progress/cancel bar, and `--shot`/`--self-test` hooks
- [`CoreUtils.hpp`](CoreUtils.hpp) — Cross-platform pure C++17 SHA-256, CRC32, MBR/GPT 4Kn mirror repair, MDMP/PAGEDU64 BSOD parser, Stop-Code DB, locale-independent BCD decoder, BitLocker detector, and SHA-256 write-ahead journal
- [`AsyncRunner.inc`](AsyncRunner.inc) — Non-blocking Job-Object process execution, live progress parsing, cancellation, and SEH crash logger
- [`SystemProbe.inc`](SystemProbe.inc) — Disk/volume/SMART/BitLocker/Secure Boot/VSS discovery, temporary ESP auto-mount, VMD PCI scanner, `RegLoadAppKeyW` BCD hive reader, and persistent rollback journal
- [`OfflineDiagnostics.inc`](OfflineDiagnostics.inc) — 0x7B offline `SYSTEM` hive diagnostics, storage Start=0 fix, INF injection, pending-update rollback, offline SFC, hive restore, reversible driver quarantine, and BSOD analyzer
- [`AdvancedBoot.inc`](AdvancedBoot.inc) — Multi-store BCD editor, failsafe `bootsequence`, dry-run preview, UEFI NVRAM backup/restore, and GPT CRC32 mirror repair
- [`FileManager.inc`](FileManager.inc) — Async `\\?\` file rescue engine with Bad-Sector Rescue, SHA-256 verification, and VSS/ESP volume picker
- [`BootImages.inc`](BootImages.inc) — Async DISM multi-index apply/capture, FAT32 split, ESD↔WIM conversion, and WinRE injection
- [`tests/test_core.cpp`](tests/test_core.cpp) — 46 native unit tests covering crypto, GPT 4Kn mirror repair, MDMP/PAGEDU64 crash dumps, localized BCD parsing, and journal tamper detection
