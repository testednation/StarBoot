# StarBoot

A GUI boot-image toolkit, file manager and boot fixer for Windows, in pure Win32 C++ (MinGW-w64 build, no CRT UI dependencies). A prebuilt `StarBoot-v1.6.1.exe` and a screenshot (`starboot_shot.png`) are included in the repository.

## Features

From the source and `tasks/plan.md`:

- DISM imaging, BCD repair and bootrec actions
- Recovery workflow for a selected Windows installation (including in WinRE/WinPE): disk/volume inspection, read-only assessment for INACCESSIBLE_BOOT_DEVICE (0x7B), and repairs tied to the findings
- Advanced boot, guided recovery and file-manager components (`AdvancedBoot.inc`, `GuidedRecovery.inc`, `FileManager.inc`) for browsing volumes and copying files to a recovery drive

## Download

See the [Releases page](https://gitlab.com/ibay770/starboot/-/releases) (tag `v1.0.0`), or run the included `StarBoot-v1.6.1.exe`.

## Build

On Windows with MinGW-w64 `g++` (w64devkit at `C:\tools\w64devkit` per the script), run `build.bat`; it reads the version from `app.manifest` and produces `StarBoot-v<version>.exe`.

<!-- latest-release:start -->
## Latest release: StarBoot v1.0.0

Released 2026-12-16. [Release notes](https://gitlab.com/ibay770/starboot/-/releases/v1.0.0)

Downloads:
- [starboot-v1.0.0-setup-x86.exe (Inno Setup installer, x86)](https://gitlab.com/api/v4/projects/90159036/packages/generic/starboot/1.0.0/starboot-v1.0.0-setup-x86.exe)
- [starboot-v1.0.0-setup-x64.exe (Inno Setup installer, x64)](https://gitlab.com/api/v4/projects/90159036/packages/generic/starboot/1.0.0/starboot-v1.0.0-setup-x64.exe)
- [starboot-v1.0.0-portable-x86.zip (Portable ZIP, 32-bit x86)](https://gitlab.com/api/v4/projects/90159036/packages/generic/starboot/1.0.0/starboot-v1.0.0-portable-x86.zip)
- [starboot-x86.exe (32-bit x86)](https://gitlab.com/api/v4/projects/90159036/packages/generic/starboot/1.0.0/starboot-x86.exe)
- [starboot-v1.0.0-portable.zip (Portable ZIP)](https://gitlab.com/api/v4/projects/90159036/packages/generic/starboot/1.0.0/starboot-v1.0.0-portable.zip)
- [starboot.exe (64-bit x64)](https://gitlab.com/api/v4/projects/90159036/packages/generic/starboot/1.0.0/starboot.exe)

<!-- latest-release:end -->
