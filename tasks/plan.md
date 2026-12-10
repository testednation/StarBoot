# StarBoot recovery expansion

StarBoot already provides DISM imaging, BCD repair and bootrec actions in a native Win32 app. The existing repair scan derives the Windows path from the running environment via `GetWindowsDirectoryW`. In WinRE or WinPE, recovery actions need an explicitly selected Windows installation and, for boot-file repair, a separately verified system partition.

## Recovery workflow

1. Select the Windows installation. Show physical disks, volumes, filesystem, partition roles and lock state. Validate the Windows directory and SYSTEM hive, and keep the selected target visible while browsing or running repairs. Distinguish an absent disk from a visible disk with a locked or unreadable Windows volume.
2. Run a read-only assessment for INACCESSIBLE_BOOT_DEVICE (0x7B). Inspect the selected installation's BCD, offline SYSTEM control set and storage stack, including storage and filter drivers, as well as pending servicing and available event logs. Present the evidence, likely causes and next action for each result. [Microsoft 0x7B troubleshooting](https://learn.microsoft.com/en-us/windows/client-management/troubleshoot-inaccessible-boot-device)
3. Offer repairs tied to the findings. If WinRE cannot see the disk, guide the user through checking firmware visibility, an unexpected AHCI/RAID/VMD mode change and loading a matching, signed storage INF into WinRE. Once the offline installation is accessible, offer installing the verified driver into that image when appropriate. If BCD points to the wrong volume or boot files are missing, back up the store and rebuild boot files for the selected UEFI or BIOS target. Offer offline SFC, DISM component repair with a compatible source, or pending-action rollback when the evidence supports those actions. Start filesystem checks read-only and offer repair after the user has a chance to copy files. Include a System Restore route when available. [Microsoft startup troubleshooting](https://learn.microsoft.com/en-us/troubleshoot/windows-client/performance/windows-boot-issues-troubleshooting)
   When an expected storage driver fails to load, inspect its signature and available Code Integrity events. If the evidence points to a test-signed storage driver, offer an opt-in Test Mode boot from a cloned entry in the verified BCD store. Keep the original entry available, check Secure Boot policy and BitLocker recovery implications, and provide undo. For an unsigned, corrupted, or incompatible driver, recommend a compatible signed replacement and explain that Test Mode supports test-signed drivers. [Microsoft Test Mode guidance](https://learn.microsoft.com/en-us/windows-hardware/drivers/install/the-testsigning-boot-configuration-option)
4. Provide a Win32 file manager for browsing volumes, copying files and folders to a recovery drive, and opening logs and dumps. Add progress, cancellation and conflict handling. Defer general move, rename and delete operations until backup and recovery workflows are verified.
5. Add an offline driver inventory and reversible quarantine. Show service name, INF, provider, version, signature status, start type and known device or filter bindings. For the first release, quarantine eligible third-party drivers by disabling the offline service while preserving the binary and package. Persist the original service configuration and target identity before making changes, and offer Restore from WinRE. Block storage, boot-critical, filter-bound and unresolved dependencies. [Microsoft guidance on storage filters and service settings](https://learn.microsoft.com/en-us/troubleshoot/windows-client/performance/stop-error-7b-or-inaccessible-boot-device-troubleshooting)
6. Add a BSOD Analyzer. Discover the selected installation's `Minidump` directory and `MEMORY.DMP`, allow browsing for another dump and accept a manually entered stop code when no dump is available. Use an optional Microsoft debugger integration on full Windows after verifying its supported invocation and output. Show bug check, parameters, suspect modules, symbol status and raw output. Treat module names as leads. In WinRE, support offline log inspection, stop-code guidance and dump export for analysis on a working PC. [Microsoft dump debugging documentation](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/opening-a-crash-dump-file-using-windbg)

7. Add an advanced BCD editor. Enumerate stores found on mounted system partitions and allow browsing to another BCD file. Show the store path, loader GUID, description and associated Windows volume. Preview edits to the selected entry, back up its store and verify values after applying. Provide individual undo and reset-to-inherited options. Support boot logging, driver names at startup (SOS), Safe Mode, boot menu timeout and order, and a separate test entry cloned from an existing loader. [Microsoft BCD options reference](https://learn.microsoft.com/en-us/windows-hardware/drivers/devtest/bcd-boot-options-reference)

   Include Test Mode (test signing) and documented advanced controls for DEP/NX, hypervisor launch and integrity checks where the target supports them. Display each flag's effect and any Secure Boot or BitLocker restrictions. Use opt-in changes and preserve the original boot entry for comparison and recovery. Treat ASLR settings as a separate Windows Exploit Protection investigation and verify supported settings before exposing controls. [Microsoft BCDEdit settings](https://learn.microsoft.com/en-us/windows-hardware/drivers/devtest/bcdedit--set) · [BCD settings and BitLocker](https://learn.microsoft.com/en-ca/windows/security/operating-system-security/data-protection/bitlocker/bcd-settings-and-bitlocker)

## Implementation decisions

- Keep the native Win32 UI and MinGW build. Extract target discovery, offline registry access and command handling from `StarBoot.cpp` as each feature needs them.
- Use the same verified target for diagnostics, repairs and quarantine. Revalidate the target before writes, preview the affected paths, keep backups on persistent storage, and make interrupted operations recoverable. Report tool exit codes and operation-specific verification.
- Keep crash analysis read-only. An analysis result may open a driver inventory entry or the 0x7B workflow for review. Require independent evidence and user confirmation for a repair or quarantine.
- Validate destructive paths on disposable VM snapshots. Include UEFI/GPT, BIOS/MBR, multiple Windows installations, BitLocker, missing storage drivers and interrupted recovery. Check the available recovery tools on supported WinRE builds before enabling their actions.

## Implementation order

1. Target Windows and recovery volumes
2. Diagnose 0x7B
3. Add targeted repair actions
4. Add recovery file manager
5. Add reversible driver quarantine
6. Add BSOD analysis
7. Add multi-store BCD editing and test profiles

See [implementation checklist](todo.md) for acceptance criteria and verification.
