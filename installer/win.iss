; Inno Setup 6. Build: iscc /DAppVersion=1.0.0 [/DSourceExe="path\Junk Drawer.exe"] [/O"outdir"] installer\win.iss
; Adapted from DISTRHO Cardinal's utils/inno/win64.iss
#ifndef AppVersion
  #error Pass /DAppVersion=x.y.z
#endif
#ifndef SourceExe
  #define SourceExe "..\build\JunkDrawer_artefacts\Release\Junk Drawer.exe"
#endif

[Setup]
AppId={{6F1B7A52-3C0E-4D8B-9A47-2E5D81C3B9F4}
AppName=Jeremiah's Junk Drawer
AppVersion={#AppVersion}
AppPublisher=jeremiahmvze
AppPublisherURL=https://github.com/jeremiahmvze/junk-drawer
DefaultDirName={autopf}\Junk Drawer
DefaultGroupName=Junk Drawer
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64
PrivilegesRequired=admin
CloseApplications=yes
UninstallDisplayIcon={app}\Junk Drawer.exe
OutputBaseFilename=junk-drawer-{#AppVersion}-win
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Tasks]
Name: desktopicon; Description: "Create a &desktop icon"; Flags: unchecked

[Files]
Source: "{#SourceExe}"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Junk Drawer"; Filename: "{app}\Junk Drawer.exe"
Name: "{autodesktop}\Junk Drawer"; Filename: "{app}\Junk Drawer.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\Junk Drawer.exe"; Description: "Launch Junk Drawer"; Flags: nowait postinstall skipifsilent
; after a silent self-update the app passes /RELAUNCH
Filename: "{app}\Junk Drawer.exe"; Flags: nowait skipifnotsilent; Check: WantRelaunch

[Code]
function WantRelaunch: Boolean;
var i: Integer;
begin
  Result := False;
  for i := 1 to ParamCount do
    if CompareText(ParamStr(i), '/RELAUNCH') = 0 then Result := True;
end;
