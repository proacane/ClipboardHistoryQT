#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef PackageDir
  #define PackageDir "..\..\dist\ClipboardHistory-" + AppVersion + "-Windows-x64"
#endif

[Setup]
#ifdef TestAppId
AppId={#TestAppId}
AppName=Clipboard History Installer Test
DefaultDirName={tmp}\{#TestAppId}
#else
AppId={{DAB4076C-D37F-4878-81CC-61EEAB162F70}
AppName=Clipboard History
DefaultDirName={localappdata}\Programs\ClipboardHistory
#endif
AppVersion={#AppVersion}
AppPublisher=ClipboardHistory
UsePreviousAppDir=yes
UsePreviousTasks=yes
DisableDirPage=auto
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
DisableProgramGroupPage=yes
OutputDir=..\..\dist
VersionInfoVersion={#AppVersion}.0
#ifdef TestAppId
OutputBaseFilename={#TestAppId}-Setup
#else
OutputBaseFilename=ClipboardHistory-{#AppVersion}-Windows-x64-Setup
#endif
SetupIconFile=..\..\resources\app-icon.ico
UninstallDisplayIcon={app}\ClipboardHistory.exe
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
RestartApplications=no
InfoBeforeFile=upgrade-info.txt

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked

[Files]
Source: "{#PackageDir}\*"; DestDir: "{app}"; Excludes: "\data\*,\themes\*,\ClipboardHistory.ini,.clipboardhistory-registered,\debug-storage\*,\test-storage\*,installed.mode,\custom-theme.json,\qmltooling\*,Qt6Quick3DUtils.dll,Qt6Test.dll,tst_*.exe,*.pdb"; Flags: ignoreversion recursesubdirs createallsubdirs

#ifndef TestAppId
Source: "installed.mode"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Clipboard History"; Filename: "{app}\ClipboardHistory.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\Clipboard History"; Filename: "{app}\ClipboardHistory.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\ClipboardHistory.exe"; Description: "Launch Clipboard History"; Flags: nowait postinstall skipifsilent unchecked
#endif
