; Inno Setup 6 script for Qt File Manager.
; Normally run by build-release.ps1, which passes the three defines below:
;   ISCC.exe /DAppVersion=1.0.0 /DSourceDir=..\..\dist\QtFileManager /DOutputDir=..\..\dist installer.iss

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\dist\QtFileManager"
#endif
#ifndef OutputDir
  #define OutputDir "..\..\dist"
#endif

#define AppName "Qt File Manager"
#define AppExe  "qfilemanager.exe"

[Setup]
; Keep this AppId the same in every release so upgrades replace the old version.
AppId={{6C1F3B9E-6E8B-4C0E-9C55-2B7F1A4D9E21}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=Qt File Manager project
AppPublisherURL=https://github.com/MRUnal1232/File-Manager-using-C-and-Qt
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
; Per-user install by default (no admin prompt); the user can choose all users.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutputDir}
OutputBaseFilename=QtFileManager-{#AppVersion}-win64-setup
SetupIconFile=..\icons\qfilemanager.ico
UninstallDisplayIcon={app}\{#AppExe}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "contextmenu"; Description: "Add ""Open in Qt File Manager"" to the folder right-click menu"; GroupDescription: "Explorer integration:"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{group}\User Manual"; Filename: "{app}\user-manual.md"; Check: FileExists(ExpandConstant('{app}\user-manual.md'))
Name: "{group}\Uninstall {#AppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Registry]
; Right-click a folder, or the background of an open folder, in Explorer.
Root: HKCU; Subkey: "Software\Classes\Directory\shell\QtFileManager"; ValueType: string; ValueName: ""; ValueData: "Open in Qt File Manager"; Tasks: contextmenu; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\Directory\shell\QtFileManager"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\{#AppExe}"""; Tasks: contextmenu
Root: HKCU; Subkey: "Software\Classes\Directory\shell\QtFileManager\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExe}"" ""%1"""; Tasks: contextmenu
Root: HKCU; Subkey: "Software\Classes\Directory\Background\shell\QtFileManager"; ValueType: string; ValueName: ""; ValueData: "Open in Qt File Manager"; Tasks: contextmenu; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\Directory\Background\shell\QtFileManager"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\{#AppExe}"""; Tasks: contextmenu
Root: HKCU; Subkey: "Software\Classes\Directory\Background\shell\QtFileManager\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExe}"" ""%V"""; Tasks: contextmenu

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent
