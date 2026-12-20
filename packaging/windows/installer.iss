; The Windows installer, built by Inno Setup from the folder tools/package.py made:
;   ISCC /DVersion=v0.1.0 /DSource=dist\the-found-expedition /DOutput=dist installer.iss
; Per user without administrator rights, in German or English after the Windows
; display language; uninstalling asks before it deletes the saved games.
#ifndef Version
  #define Version "dev"
#endif
#ifndef Source
  #define Source "..\..\dist\the-found-expedition"
#endif
#ifndef Output
  #define Output "..\..\dist"
#endif
#define Program "the-found-expedition.exe"

[Setup]
AppId={{6F1C2B7E-3D4A-4E8B-9A51-7C2E0D9B4F18}
AppName=The Found Expedition
AppVersion={#Version}
AppVerName=The Found Expedition {#Version}
AppPublisher=The Found Expedition
AppPublisherURL=https://github.com/fthomys/the-found-expedition-xboxrecomp
AppSupportURL=https://github.com/fthomys/the-found-expedition-xboxrecomp/issues
DefaultDirName={autopf}\The Found Expedition
DefaultGroupName=The Found Expedition
DisableProgramGroupPage=yes
DisableReadyPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=commandline
ShowLanguageDialog=auto
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#Output}
OutputBaseFilename=the-found-expedition-{#Version}-windows-x86_64-setup
SetupIconFile=..\..\assets\launcher.ico
UninstallDisplayIcon={app}\{#Program}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "de"; MessagesFile: "compiler:Languages\German.isl"

[Messages]
en.WelcomeLabel2=This will install [name/ver] on your computer.%n%nThe Found Expedition runs Pitfall: The Lost Expedition from the original Xbox as a native program. The game is not included: you need your own disc.%n%nThis is an early build: it holds no game yet, and the launcher that translates your disc is still being built.
de.WelcomeLabel2=Dieser Assistent installiert [name/ver] auf deinem Computer.%n%nThe Found Expedition spielt Pitfall: The Lost Expedition von der Original-Xbox als natives Programm. Das Spiel ist nicht enthalten: Du brauchst deine eigene Disc.%n%nDies ist eine frühe Version: Sie enthält noch kein Spiel, und der Launcher, der deine Disc übersetzt, entsteht noch.

[CustomMessages]
en.DeleteData=Also delete the saved games and settings of The Found Expedition?%n%n%1%n%nKeep them to play on after installing it again.
de.DeleteData=Auch die Spielstände und Einstellungen von The Found Expedition löschen?%n%n%1%n%nBehalte sie, um nach einer neuen Installation weiterzuspielen.

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#Source}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{autoprograms}\The Found Expedition"; Filename: "{app}\{#Program}"
Name: "{autodesktop}\The Found Expedition"; Filename: "{app}\{#Program}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#Program}"; Description: "{cm:LaunchProgram,The Found Expedition}"; Flags: nowait postinstall skipifsilent

[Code]
// The saved games and settings live where runtime/options.c puts them; a silent
// uninstall keeps them, since nobody was asked.
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Data: String;
begin
  if CurUninstallStep <> usPostUninstall then
    Exit;
  Data := ExpandConstant('{localappdata}\The Found Expedition');
  if DirExists(Data) and not UninstallSilent and
     (MsgBox(FmtMessage(CustomMessage('DeleteData'), [Data]), mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES) then
    DelTree(Data, True, True, True);
end;
