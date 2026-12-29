; Makes DeusExXR_PCVR_Setup.exe with Inno Setup 6. Run build-pcvr.ps1 first.

#define MyAppName "DeusExXR"
#define MyAppVersion "0.2.0-alpha"
#define MyAppURL "https://github.com/pytor19/DeusExXR"
#define MyAppExeName "DeusExXR.exe"
#define BuildDir "..\build-pcvr\bin\Release"

[Setup]
AppId={{6E0B9C1D-6B0E-4C53-9D0C-5C1F0A7D3E52}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}
DefaultDirName={autopf}\{#MyAppName}
DisableProgramGroupPage=yes
; Installs for the current user, so no administrator rights are needed.
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\build-pcvr
OutputBaseFilename=DeusExXR_PCVR_Setup
SetupIconFile=..\cmake\msvc\deusexxr.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
LicenseFile=..\LICENSE
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Tasks]
Name: "steamvr"; Description: "Show DeusExXR in the SteamVR library"
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[Files]
Source: "{#BuildDir}\*"; DestDir: "{app}"; Excludes: "*.pdb,*.exp,*.lib"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Parameters: "--steamvr add"; Flags: runhidden; Tasks: steamvr
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent unchecked

[UninstallRun]
Filename: "{app}\{#MyAppExeName}"; Parameters: "--steamvr remove"; Flags: runhidden; RunOnceId: "SteamVR"
