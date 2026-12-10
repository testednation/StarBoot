# StarBoot recovery implementation checklist

## 1. Select the recovery target

Dependencies — none. Likely files — `StarBoot.cpp`, target discovery module and `build.bat`. Scope — medium.

- [ ] List and validate Windows installations and show disk, volume and lock state.
- [ ] Preserve the selected installation across recovery views and revalidate it before a write.
- [ ] Run `build.bat` and verify WinRE running from X: with two Windows installations, including a locked BitLocker volume.

## 2. Diagnose 0x7B

Dependencies — 1. Likely files — `StarBoot.cpp`, storage diagnostics and offline registry modules. Scope — medium.

- [ ] Distinguish missing or locked volumes, suspect storage driver or firmware changes, relevant BCD mismatches and pending servicing.
- [ ] Show findings with evidence and runnable next actions when supported. Surface storage driver signature status and available Code Integrity events.
- [ ] Run `build.bat` and verify read-only behavior on VM fixtures with wrong BCD, a missing storage driver and clean boot configuration.

## Checkpoint after 1–2

- [ ] Boot the recovery media and verify that the intended installation remains selected throughout diagnosis. Review results before enabling writes.

## 3. Add targeted repairs

Dependencies — 1–2. Likely files — `StarBoot.cpp`, recovery command and backup modules. Scope — medium.

- [ ] Preview explicit source and destination for storage-driver installation and UEFI/BIOS boot-file repair.
- [ ] Expose evidence-based offline servicing and filesystem actions with supported-tool checks, logging and applicable backups.
- [ ] Run `build.bat` and verify boot recovery on snapshots with incorrect boot files and a missing storage driver. Check failed commands and backup restoration.

## 4. Add a recovery file manager

Dependencies — 1. Likely files — `StarBoot.cpp`, file browser and copy worker. Scope — medium.

- [ ] Browse unlocked volumes and copy selected files or directories with progress, cancellation and conflict handling.
- [ ] Surface locked volumes and failed copies. Handle long paths and avoid silently traversing reparse points.
- [ ] Run `build.bat` and verify USB export, conflicts, cancellation, long paths and logs or dumps large enough to exercise progress.

## Checkpoint after 3–4

- [ ] Copy user files to external media, repair the applicable boot fault and verify both the copied files and Windows startup.

## 5. Add reversible driver quarantine

Dependencies — 1–2. Likely files — `StarBoot.cpp`, driver inventory, offline registry and quarantine journal modules. Scope — medium.

- [ ] Show offline driver metadata and bindings. Disable eligible third-party services only after persisting the rollback record.
- [ ] Block protected or uncertain drivers and restore the original configuration for a quarantined driver, including after recovery restarts.
- [ ] Run `build.bat` and verify quarantine and restore on snapshots with an eligible service, protected storage and filter drivers, and an interrupted journal write.

## 6. Add BSOD analysis

Dependencies — 1–2 for discovery and 0x7B guidance. Likely files — `StarBoot.cpp`, crash analysis and debugger adapter modules. Scope — medium.

- [ ] Discover dumps, accept a browsed dump or manual stop code, and display an offline fallback when debugging tools or symbols are unavailable.
- [ ] Show parameters, suspect modules and raw debugger output when available. Link 0x7B to diagnosis and support report or dump export.
- [ ] Run `build.bat` and verify valid, missing and corrupt dumps, missing symbols, debugger timeout and the manual 0x7B path.

## Checkpoint after 5–6

- [ ] Verify the full recovery path on Windows and WinRE, including report export, protected-driver refusal and quarantine restoration after restarting recovery.

## 7. Edit BCD stores and boot entries

Dependencies — 1 and 3. Likely files — `StarBoot.cpp`, BCD store editor and recovery backup modules. Scope — medium.

- [ ] Discover and browse BCD stores, select an explicit loader GUID, and preview boot diagnostics, boot menu and per-entry test settings. Allow a separate cloned test entry.
- [ ] Support documented test-signing and mitigation-related flags where applicable. Back up the selected store, verify results and restore original or inherited values. Surface policy errors without automatically changing firmware or encryption settings.
- [ ] Run `build.bat` and verify edits affect only the selected store and entry in a multi-boot VM. Test rollback, invalid stores, blocked policy changes and booting the original and test entries.

## 8. Offer Test Mode from 0x7B diagnosis

Dependencies — 2 and 7. Likely files — `StarBoot.cpp`, storage diagnostics and BCD store editor. Scope — small.

- [ ] Offer the cloned Test Mode boot entry when diagnostics identify a relevant test-signed storage driver. Show signed replacement guidance for unsigned, corrupt or incompatible drivers.
- [ ] Run `build.bat` and verify the offer, selected store, original boot entry, policy refusal and undo on VM snapshots with test-signed and unsigned driver fixtures.
