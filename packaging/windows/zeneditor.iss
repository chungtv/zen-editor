; Per-user installer, no administrator rights needed.
; ISCC /DVersion=0.1.0 /DSource=<folder with ZenEditor.exe and katex> zeneditor.iss
#ifndef Version
  #define Version "0.0.0"
#endif

[Setup]
AppId={{6F0B7C1E-3C55-4E0B-9C62-5B7C4A1D8E21}
AppName=ZenEditor
AppVersion={#Version}
AppPublisher=ZENTECH
DefaultDirName={autopf}\ZenEditor
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputBaseFilename=ZenEditor-{#Version}-windows-x64-setup
SetupIconFile=..\..\resources\icons\zeneditor.ico
UninstallDisplayIcon={app}\ZenEditor.exe
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Tasks]
Name: contextmenu; Description: "Add ""Open with ZenEditor"" to the Explorer right-click menu"
Name: desktopicon; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[Files]
Source: "{#Source}\ZenEditor.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Source}\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Source}\THIRD-PARTY-NOTICES.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Source}\katex\*"; DestDir: "{app}\katex"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{autoprograms}\ZenEditor"; Filename: "{app}\ZenEditor.exe"
Name: "{autodesktop}\ZenEditor"; Filename: "{app}\ZenEditor.exe"; Tasks: desktopicon

[Registry]
; Files
Root: HKA; Subkey: "Software\Classes\*\shell\ZenEditor"; ValueType: string; ValueData: "Open with ZenEditor"; Flags: uninsdeletekey; Tasks: contextmenu
Root: HKA; Subkey: "Software\Classes\*\shell\ZenEditor"; ValueType: string; ValueName: "Icon"; ValueData: "{app}\ZenEditor.exe"; Tasks: contextmenu
Root: HKA; Subkey: "Software\Classes\*\shell\ZenEditor\command"; ValueType: string; ValueData: """{app}\ZenEditor.exe"" ""%1"""; Tasks: contextmenu
; Folders
Root: HKA; Subkey: "Software\Classes\Directory\shell\ZenEditor"; ValueType: string; ValueData: "Open with ZenEditor"; Flags: uninsdeletekey; Tasks: contextmenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\ZenEditor"; ValueType: string; ValueName: "Icon"; ValueData: "{app}\ZenEditor.exe"; Tasks: contextmenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\ZenEditor\command"; ValueType: string; ValueData: """{app}\ZenEditor.exe"" ""%1\."""; Tasks: contextmenu
; Empty space inside a folder. The \. keeps a drive root from escaping the quote.
Root: HKA; Subkey: "Software\Classes\Directory\Background\shell\ZenEditor"; ValueType: string; ValueData: "Open with ZenEditor"; Flags: uninsdeletekey; Tasks: contextmenu
Root: HKA; Subkey: "Software\Classes\Directory\Background\shell\ZenEditor"; ValueType: string; ValueName: "Icon"; ValueData: "{app}\ZenEditor.exe"; Tasks: contextmenu
Root: HKA; Subkey: "Software\Classes\Directory\Background\shell\ZenEditor\command"; ValueType: string; ValueData: """{app}\ZenEditor.exe"" ""%V\."""; Tasks: contextmenu
; "Open with" list, and Win+R "zeneditor"
Root: HKA; Subkey: "Software\Classes\Applications\ZenEditor.exe\shell\open\command"; ValueType: string; ValueData: """{app}\ZenEditor.exe"" ""%1"""; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Microsoft\Windows\CurrentVersion\App Paths\zeneditor.exe"; ValueType: string; ValueData: "{app}\ZenEditor.exe"; Flags: uninsdeletekey

[Run]
Filename: "{app}\ZenEditor.exe"; Description: "{cm:LaunchProgram,ZenEditor}"; Flags: nowait postinstall skipifsilent
; A silent install started by the app's own update check opens it again.
Filename: "{app}\ZenEditor.exe"; Flags: nowait skipifnotsilent; Check: Relaunch

[Code]
function Relaunch: Boolean;
begin
  Result := ExpandConstant('{param:relaunch|0}') = '1';
end;
