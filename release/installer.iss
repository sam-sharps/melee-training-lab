[Setup]
AppId={{31A3B843-7EC4-482F-A4CA-8248A765CEDA}
AppName=Melee Training Lab
AppVersion={#AppVersion}
VersionInfoVersion={#AppVersion}.0
DefaultDirName={localappdata}\Programs\MeleeTrainingLab
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
DisableProgramGroupPage=yes
DisableDirPage=yes
SetupIconFile=..\assets\app-icon.ico
UninstallDisplayIcon={app}\Melee Training Lab.exe
OutputDir={#Output}
OutputBaseFilename=MeleeTrainingLab-Setup
Compression=lzma2/fast
SolidCompression=yes
WizardStyle=modern
ChangesAssociations=yes

[Registry]
Root: HKCU; Subkey: "Software\Classes\.mtlab"; ValueType: string; ValueData: "MeleeTrainingLab.Situation"; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKCU; Subkey: "Software\Classes\MeleeTrainingLab.Situation"; ValueType: string; ValueData: "Training Lab situation"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\MeleeTrainingLab.Situation\DefaultIcon"; ValueType: string; ValueData: "{app}\Training-Lab-Replay.ico"
Root: HKCU; Subkey: "Software\Classes\MeleeTrainingLab.Situation\shell\open\command"; ValueType: string; ValueData: """{app}\Melee Training Lab.exe"" ""%1"""

[Files]
Source: "{#Payload}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "..\assets\app-icon.ico"; DestDir: "{app}"; DestName: "Training-Lab-Replay.ico"; Flags: ignoreversion

[Icons]
Name: "{userprograms}\Melee Training Lab"; Filename: "{app}\Melee Training Lab.exe"; IconFilename: "{app}\Training-Lab-Replay.ico"
Name: "{userdesktop}\Melee Training Lab"; Filename: "{app}\Melee Training Lab.exe"; IconFilename: "{app}\Training-Lab-Replay.ico"

[Run]
Filename: "{app}\Melee Training Lab.exe"; Description: "Open Melee Training Lab"; Flags: postinstall nowait skipifsilent
