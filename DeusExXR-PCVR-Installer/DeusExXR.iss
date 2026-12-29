; Makes DeusExXR-<version>-PCVR-Setup.exe with Inno Setup 6. Run build-pcvr.ps1 first.

#define MyAppName "DeusExXR"
#define MyAppVersion "0.2.1-alpha"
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
OutputBaseFilename=DeusExXR-{#MyAppVersion}-PCVR-Setup
SetupIconFile=..\cmake\msvc\deusexxr.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
; The picture page takes the place of the welcome page.
DisableWelcomePage=yes
AlwaysShowDirOnReadyPage=yes
; Closes a running game before it is replaced.
CloseApplications=yes
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Tasks]
Name: "steamvr"; Description: "Show DeusExXR in the &SteamVR library"; GroupDescription: "{cm:AdditionalIcons}"
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#BuildDir}\*"; DestDir: "{app}"; Excludes: "*.pdb,*.exp,*.lib"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "files\deusexxr_steamvr.png"; Flags: dontcopy

[Icons]
Name: "{autoprograms}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Parameters: "--steamvr add"; Flags: runhidden; Tasks: steamvr
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{app}\{#MyAppExeName}"; Parameters: "--steamvr remove"; Flags: runhidden; RunOnceId: "SteamVR"

[Code]
procedure InitializeWizard();
var
  Page: TWizardPage;
  Picture: TBitmapImage;
  Words: TNewStaticText;
begin
  Page := CreateCustomPage(wpWelcome, 'DeusExXR', 'Deus Ex in virtual reality, for PC VR headsets');
  ExtractTemporaryFile('deusexxr_steamvr.png');
  Picture := TBitmapImage.Create(Page);
  Picture.Parent := Page.Surface;
  Picture.Width := Page.SurfaceWidth;
  Picture.Height := Page.SurfaceWidth * 430 div 920;
  Picture.Stretch := True;
  Picture.PngImage.LoadFromFile(ExpandConstant('{tmp}\deusexxr_steamvr.png'));
  Words := TNewStaticText.Create(Page);
  Words.Parent := Page.Surface;
  Words.Top := Picture.Height + ScaleY(10);
  Words.Width := Page.SurfaceWidth;
  Words.AutoSize := False;
  Words.WordWrap := True;
  Words.Height := Page.SurfaceHeight - Words.Top;
  Words.Caption := 'You need your own copy of Deus Ex: Game of the Year Edition from Steam or GOG, installed on this PC. DeusExXR finds it by itself and never changes it.';
end;
