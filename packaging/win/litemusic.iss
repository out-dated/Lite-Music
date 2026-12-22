; Lite Music - Windows installer (Inno Setup 6).
; Works on Windows 7 SP1, Windows 8.1, Windows 10 and Windows 11 (64-bit).
; Build: ISCC.exe /DAppVersion=0.6.0 /DSourceDir=dist\LiteMusic-C-win64 packaging\win\litemusic.iss

#ifndef AppVersion
  #define AppVersion "0.6.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\dist\LiteMusic-C-win64"
#endif

[Setup]
AppId={{7E2B1A54-64E7-4C2F-9B4B-4C1D9F2E6A11}
AppName=Lite Music
AppVersion={#AppVersion}
AppVerName=Lite Music {#AppVersion}
AppPublisher=Lite Music
AppPublisherURL=https://github.com/out-dated/Lite-Music
AppSupportURL=https://github.com/out-dated/Lite-Music/issues
AppUpdatesURL=https://github.com/out-dated/Lite-Music/releases
DefaultDirName={autopf}\Lite Music
DefaultGroupName=Lite Music
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=6.1sp1
OutputDir=..\..\dist
OutputBaseFilename=LiteMusic-{#AppVersion}-Windows-Setup
SetupIconFile=icon.ico
UninstallDisplayIcon={app}\litemusic-c.exe
UninstallDisplayName=Lite Music
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=admin
CloseApplications=yes
RestartApplications=no
VersionInfoVersion={#AppVersion}.0
VersionInfoProductName=Lite Music
VersionInfoDescription=Lite Music installer

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Shortcuts:"; Flags: unchecked

[Files]
Source: "{#SourceDir}\litemusic-c.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\litemusic-server.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\libmpv-2.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\libcurl-x64.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\resources\*"; DestDir: "{app}\resources"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#SourceDir}\LICENSES.txt"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist

[Icons]
Name: "{group}\Lite Music"; Filename: "{app}\litemusic-c.exe"; WorkingDir: "{app}"
Name: "{group}\Uninstall Lite Music"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Lite Music"; Filename: "{app}\litemusic-c.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\litemusic-c.exe"; Description: "Launch Lite Music"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: filesandordirs; Name: "{app}\resources"
