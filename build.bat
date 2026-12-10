@echo off
rem Build StarBoot with MinGW-w64 (w64devkit at C:\tools\w64devkit).
setlocal
cd /d "%~dp0"
for /f "usebackq delims=" %%V in (`powershell.exe -NoProfile -Command "$manifest = [xml](Get-Content -LiteralPath 'app.manifest' -Raw); ([version]$manifest.assembly.assemblyIdentity.version).ToString(3)"`) do set "STARBOOT_VERSION=%%V"
if not defined STARBOOT_VERSION (
  echo Could not read the version from app.manifest
  exit /b 1
)
set "STARBOOT_EXE=StarBoot-v%STARBOOT_VERSION%.exe"
if exist "C:\tools\w64devkit\bin\g++.exe" set "PATH=C:\tools\w64devkit\bin;%PATH%"
where g++ >nul 2>nul || (echo g++ not found & exit /b 1)

windres -i manifest.rc -O coff -o app.res || exit /b 1

g++ -O2 -DUNICODE -D_UNICODE -municode -static -s -mwindows ^
  -o "%STARBOOT_EXE%" StarBoot.cpp app.res ^
  -lkernel32 -luser32 -lgdi32 -ladvapi32 -lshell32 -lcomctl32 -lcomdlg32 -lshlwapi -lole32

if errorlevel 1 (
  echo BUILD FAILED
  exit /b 1
)
echo BUILD OK: %STARBOOT_EXE%
