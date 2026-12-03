#define AppVersion "0.1.0"
[Setup]
AppId={{DFEF1A95-61A4-4D66-851C-9A7B272ABBD6}
AppName=CC Thumbnails
AppVersion={#AppVersion}
AppPublisher=CC Thumbnails contributors
DefaultDirName={localappdata}\Programs\CC Thumbnails
DefaultGroupName=CC Thumbnails
PrivilegesRequired=lowest
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0.22000
OutputDir=..\dist
OutputBaseFilename=CCThumbnails-{#AppVersion}-x64-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
SetupIconFile=..\.artifacts\assets\app.ico
UninstallDisplayIcon={app}\CCThumbnails.Settings.exe
CloseApplications=yes
RestartApplications=no
LicenseFile=..\LICENSE
DisableProgramGroupPage=yes
ChangesAssociations=yes

[Files]
Source: "..\.artifacts\app\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\CC Thumbnails"; Filename: "{app}\CCThumbnails.Settings.exe"

[Run]
Filename: "{app}\CCThumbnails.Settings.exe"; Description: "Choose thumbnail settings"; Flags: nowait postinstall skipifsilent

[Code]
const
  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{DFEF1A95-61A4-4D66-851C-9A7B272ABBD6}_is1';
  ProviderKey = 'Software\Classes\CLSID\{7767D830-15C5-4BB8-A231-4E57F335A819}\InprocServer32';

function InitializeSetup(): Boolean;
var
  InstalledVersion, InstalledPath, ProviderPath, Message: String;
  Installed: Boolean;
begin
  Result := True;
  if WizardSilent() then Exit;
  Installed := RegQueryStringValue(HKCU, UninstallKey, 'DisplayVersion', InstalledVersion);
  if Installed then
  begin
    RegQueryStringValue(HKCU, UninstallKey, 'InstallLocation', InstalledPath);
    if CompareText(InstalledVersion, '{#AppVersion}') = 0 then
      Message := 'CC Thumbnails ' + InstalledVersion + ' is already installed.' + #13#10#13#10 + 'Continue to repair (reinstall) it? Your current settings are kept.'
    else
      Message := 'CC Thumbnails ' + InstalledVersion + ' is already installed.' + #13#10#13#10 + 'Continue to update it to version {#AppVersion}? Your current settings are kept.';
    Result := MsgBox(Message, mbConfirmation, MB_YESNO) = IDYES;
    Exit;
  end;
  // Not installed, but a portable copy may already be registered for this account.
  if RegQueryStringValue(HKCU, ProviderKey, '', ProviderPath) and (ProviderPath <> '') then
  begin
    Message := 'A portable copy of CC Thumbnails is registered from:' + #13#10 + ExtractFileDir(ProviderPath) + #13#10#13#10 +
      'The installed version will take over its registrations and keep your current settings. You can delete the portable folder afterwards (close Explorer windows first).' + #13#10#13#10 + 'Continue?';
    Result := MsgBox(Message, mbConfirmation, MB_YESNO) = IDYES;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var Code: Integer;
begin
  if CurStep = ssPostInstall then
  begin
    if not Exec(ExpandConstant('{app}\CCThumbnails.Register.exe'), 'install', '', SW_HIDE, ewWaitUntilTerminated, Code) then
      RaiseException('Could not start thumbnail registration.');
    if Code <> 0 then
      RaiseException('Thumbnail registration failed. Please run the settings application to retry.');
  end;
end;

function InitializeUninstall(): Boolean;
var Code: Integer;
begin
  Result := Exec(ExpandConstant('{app}\CCThumbnails.Register.exe'), 'uninstall', '', SW_HIDE, ewWaitUntilTerminated, Code);
  if Result then Result := Code = 0;
  if not Result then MsgBox('Could not restore previous thumbnail settings. Uninstall has stopped so your registration backup is preserved. Close CC Thumbnails and try again.', mbError, MB_OK);
end;
