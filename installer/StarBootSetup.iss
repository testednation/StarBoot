#ifndef AppVersion
  #define AppVersion "2.1.0"
#endif
#ifndef AppArch
  #define AppArch "x64"
#endif
#ifndef SourceExe
  #define SourceExe "..\dist\StarBoot-v2.1.0-x64.exe"
#endif

[Setup]
AppId={{8F63A9C2-4D1B-4F37-9E2E-7C55F04A2B11}
AppName=StarBoot
AppVersion={#AppVersion}
AppPublisher=StarWare
AppPublisherURL=https://github.com/testednation/StarBoot
DefaultDirName={autopf}\StarBoot
DefaultGroupName=StarBoot
OutputDir=..\dist
OutputBaseFilename=StarBoot-v{#AppVersion}-setup-{#AppArch}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=admin
#if AppArch == "x64"
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
#endif

[Files]
Source: "{#SourceExe}"; DestDir: "{app}"; DestName: "StarBoot.exe"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\StarBoot"; Filename: "{app}\StarBoot.exe"
Name: "{autodesktop}\StarBoot"; Filename: "{app}\StarBoot.exe"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Create a &desktop shortcut"; GroupDescription: "Additional icons:"; Flags: unchecked

[Run]
Filename: "{app}\StarBoot.exe"; Description: "Launch StarBoot"; Flags: nowait postinstall skipifsilent
