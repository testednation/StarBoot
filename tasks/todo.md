# StarBoot v2.0.0 Resilience & Recovery Implementation Checklist

## 1. Select the recovery target & global pre-flight guards
- [x] Unified Recovery Target bar across all tabs with disk, volume, SMART health, BitLocker `-FVE-FS-`, Secure Boot, and ESP free-space probing (`SystemProbe.inc`, `StarBoot.cpp`).
- [x] Automatic temporary FAT32 ESP mounting/unmounting on exit; never accidentally targets WinPE `X:\Windows`.
- [x] Locale-independent BCD store reading via `RegLoadAppKeyW` with multi-locale text fallback (`SystemProbe.inc`, `CoreUtils.hpp`).

## 2. Diagnose 0x7B & offline registry integrity
- [x] Offline `SYSTEM` hive inspection for boot-start storage drivers (`storahci`, `stornvme`, `iaStorV`, `iaStorVD`, `vmd`, `pciide`), `UpperFilters`/`LowerFilters`, missing PCI VMD/NVMe controllers (`SetupAPI`), and `WinSxS\pending.xml` (`OfflineDiagnostics.inc`).
- [x] 1-click `Start=0` boot-storage repair, storage INF injection (`drvload` + `dism /Add-Driver`), pending update rollback (`DISM /RevertPendingActions`), offline SFC, and `RegBack`/VSS `SYSTEM` hive restore.

## 3. Non-blocking async execution & SHA-256 rollback journal
- [x] Job-Object worker thread (`AsyncRunner.inc`) with live log streaming, DISM/SFC progress bar, explicit Cancel, non-hanging stdin (`bootrec /rebuildbcd`), and SEH crash logger.
- [x] Atomic write-ahead transaction journal (`CoreUtils.hpp`, `SystemProbe.inc`) with SHA-256 tamper verification and startup detection of interrupted operations.

## 4. Resilient recovery file manager & upgraded DISM imaging
- [x] Async `\\?\` extended-length file rescue worker (`FileManager.inc`) with junction safety, Bad-Sector Rescue chunk retry mode, optional SHA-256 verification, and Volume/ESP/VSS Shadow Copy picker.
- [x] Multi-index WIM/ESD apply/capture, `/CheckIntegrity /Verify`, pre-flight free-space check, FAT32 3800 MB WIM splitting, ESD↔WIM conversion, and 1-click WinRE (`winre.wim`) injection (`BootImages.inc`).

## 5. Reversible offline driver quarantine
- [x] Offline driver inventory with `WinVerifyTrust` signature verification, boot-critical storage protection, and SHA-256 journaled `Start=4` quarantine & WinRE restore (`OfflineDiagnostics.inc`).

## 6. Native zero-dependency BSOD analyzer
- [x] Pure C++17 `MDMP` minidump & `PAGEDU64`/`PAGEDUMP` kernel dump binary parser with faulting module resolution and 30+ stop-code knowledge base (`CoreUtils.hpp`, `OfflineDiagnostics.inc`, `GuidedRecovery.inc`).

## 7. Multi-store BCD, UEFI NVRAM & 4Kn GPT CRC32 mirror repair
- [x] Dry-run diff previews, one-shot failsafe `bootsequence` watchdog, SOS/DEP-NX/Hypervisor/NoIntegrity controls, UEFI NVRAM `BootOrder`/`Boot####` snapshot & restore, and 512B + 4Kn GPT Primary ↔ Backup CRC32 audit & repair (`AdvancedBoot.inc`).

## 8. CI/CD, unit tests & zero-dependency PE audit
- [x] 46 native C++17 unit tests (`tests/test_core.cpp`), MinGW-w64 x64 & x86 cross-builds with PE zero-dep import audit (`scripts/build-all.sh`), Wine 9.0 rendered screenshot (`screenshots/starboot.png`), and GitHub Actions release pipeline (`.github/workflows/ci-release.yml`).
