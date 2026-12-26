#ifndef MyAppVersion
  #define MyAppVersion "1.0.0"
#endif

[Setup]
AppId={{8E3F2A1B-4C5D-4E6F-9A7B-1C2D3E4F5A6B}
AppName=MediaSlim
AppVersion={#MyAppVersion}
DefaultDirName={autopf}\MediaSlim
DefaultGroupName=MediaSlim
OutputDir=installer_out
OutputBaseFilename=MediaSlim-Setup-{#MyAppVersion}
SetupIconFile=assets\mediaslim.ico
Compression=lzma2
SolidCompression=yes
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\MediaSlim.exe

[Files]
Source: "dist\MediaSlim.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "dist\tools\*"; DestDir: "{app}\tools"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\MediaSlim"; Filename: "{app}\MediaSlim.exe"
Name: "{autodesktop}\MediaSlim"; Filename: "{app}\MediaSlim.exe"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Additional icons:"

[Run]
Filename: "{app}\MediaSlim.exe"; Description: "Launch MediaSlim"; Flags: nowait postinstall skipifsilent