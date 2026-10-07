#define AppName "KEFF"
#define AppVersion "0.5.1"
#define AppPublisher "Solomon Lim"
#define AppUrl "https://keff-official.web.app"
#define AppExe "keff.exe"
#define BuildDir "..\build\Release"

[Setup]
AppId={{6F4B8E1C-3A52-4D7B-9C21-5E0A7D3B8F14}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisherURL={#AppUrl}
AppSupportURL={#AppUrl}
AppCopyright=Copyright (C) Solomon Lim
AppPublisher={#AppPublisher}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
UninstallDisplayIcon={app}\{#AppExe}
SetupIconFile=..\resources\keff.ico
OutputDir=Output
OutputBaseFilename=KEFF-Setup-{#AppVersion}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
DisableWelcomePage=yes
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=yes
DisableReadyMemo=yes
CloseApplications=yes
ChangesAssociations=yes
LicenseFile=license.txt
InfoBeforeFile=info_before.txt
UninstallDisplayName={#AppName} {#AppVersion}
VersionInfoVersion={#AppVersion}
AppMutex=KEFF_RUNNING

[Files]
Source: "{#BuildDir}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "..\THIRD_PARTY_NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "license.txt"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
#if DirExists(SourcePath + "data")
Source: "data\*"; DestDir: "{app}\data"; Flags: recursesubdirs createallsubdirs ignoreversion
#endif

[Icons]
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"

[Registry]
Root: HKA; Subkey: "Software\Classes\.kfs"; ValueType: string; ValueName: ""; ValueData: "KEFF.Simulation"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.kfp"; ValueType: string; ValueName: ""; ValueData: "KEFF.Part"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.kfa"; ValueType: string; ValueName: ""; ValueData: "KEFF.Assembly"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.kfr"; ValueType: string; ValueName: ""; ValueData: "KEFF.Results"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\KEFF.Simulation"; ValueType: string; ValueName: ""; ValueData: "KEFF Simulation"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\KEFF.Simulation\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#AppExe},0"
Root: HKA; Subkey: "Software\Classes\KEFF.Simulation\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExe}"" ""%1"""
Root: HKA; Subkey: "Software\Classes\KEFF.Part"; ValueType: string; ValueName: ""; ValueData: "KEFF Part"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\KEFF.Part\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#AppExe},0"
Root: HKA; Subkey: "Software\Classes\KEFF.Part\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExe}"" ""%1"""
Root: HKA; Subkey: "Software\Classes\KEFF.Assembly"; ValueType: string; ValueName: ""; ValueData: "KEFF Assembly"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\KEFF.Assembly\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#AppExe},0"
Root: HKA; Subkey: "Software\Classes\KEFF.Assembly\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExe}"" ""%1"""
Root: HKA; Subkey: "Software\Classes\KEFF.Results"; ValueType: string; ValueName: ""; ValueData: "KEFF Results"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\KEFF.Results\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#AppExe},0"
Root: HKA; Subkey: "Software\Classes\KEFF.Results\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExe}"" ""%1"""

[Run]
Filename: "{app}\{#AppExe}"; Description: "Launch {#AppName}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: filesandordirs; Name: "{app}\data"; Check: DataFolderIsBundled

[Code]
function DataFolderIsBundled: Boolean;
begin
  Result := FileExists(ExpandConstant('{app}\data\cross_sections.xml'));
end;

function InitializeUninstall: Boolean;
begin
  Result := True;
  if CheckForMutexes('KEFF_RUNNING') then
  begin
    MsgBox('KEFF is currently running. Close the application and start the uninstaller again.', mbError, MB_OK);
    Result := False;
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  LogDir: String;
begin
  if CurUninstallStep = usPostUninstall then
  begin
    LogDir := ExpandConstant('{userappdata}\KEFF');
    if DirExists(LogDir) then
      if MsgBox('Delete the KEFF settings, run logs and crash reports stored in' + #13#10 + LogDir + ' ?', mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
        DelTree(LogDir, True, True, True);
  end;
end;
