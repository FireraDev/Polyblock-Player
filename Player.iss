[Setup]
AppName=Polyblock Player
AppVersion=0.4.0
AppId=PolyblockPlayer
DefaultDirName={localappdata}\Polyblock\Player
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ChangesAssociations=yes
DisableProgramGroupPage=yes
OutputDir=out
VersionInfoProductName=Polyblock Player
VersionInfoProductVersion=0.4.0.0
InfoBeforeFile=PRIVACY.txt
OutputBaseFilename=PolyblockSetup
WizardStyle=modern
UninstallDisplayIcon={app}\PolyblockPlayer.exe
SetupLogging=no

[Files]
Source: "{#Payload}\*"; DestDir: "{app}"; Flags: ignoreversion

[Registry]
Root: HKCU; Subkey: "Software\Classes\polyblock"; ValueType: string; ValueName: ""; ValueData: "URL:Polyblock Player"; Flags: uninsdeletekeyifempty uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\polyblock"; ValueType: string; ValueName: "URL Protocol"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\polyblock\shell"; Flags: uninsdeletekeyifempty
Root: HKCU; Subkey: "Software\Classes\polyblock\shell\open"; Flags: uninsdeletekeyifempty
Root: HKCU; Subkey: "Software\Classes\polyblock\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\PolyblockPlayer.exe"" --portal ""%1"""; Flags: uninsdeletekeyifempty uninsdeletevalue

[Code]
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Owner: String;
  Runtime: TFindRec;
begin
  Result := '';
  if RegKeyExists(HKCU, 'Software\Classes\polyblock') then
    if not RegQueryStringValue(HKCU, 'Software\Classes\polyblock', '', Owner) or (Owner <> 'URL:Polyblock Player') then
    begin
      Result := 'Another application owns Polyblock links.';
      exit;
    end;
  if FindFirst(ExpandConstant('{commonpf64}\dotnet\shared\Microsoft.WindowsDesktop.App\9.*'), Runtime) then
    FindClose(Runtime)
  else
    Result := 'Install the Microsoft .NET 9 Desktop Runtime (Windows x64) from dotnet.microsoft.com, then retry setup.';
end;
