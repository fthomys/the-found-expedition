; The Windows installer, built by Inno Setup from the folder tools/package.py made:
;   ISCC /DVersion=v0.1.0 /DSource=dist\the-found-expedition /DOutput=dist installer.iss
; Per user without administrator rights, in German or English after the Windows
; display language; uninstalling asks before it deletes the saved games.
;
; It looks like the launcher's notebook: the pictures are drawn by tools/package_art.py,
; the way on the map grows with the installation, and the end gets a stamp.
#if VER < EncodeVer(6, 7, 0)
  #error Inno Setup 6.7 or newer is needed: pictures behind the pages came with it
#endif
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
; As many as tools/package_art.py draws.
#define RouteSteps 24

[Setup]
AppId={{6F1C2B7E-3D4A-4E8B-9A51-7C2E0D9B4F18}
AppName=The Found Expedition
AppVersion={#Version}
AppVerName=The Found Expedition {#Version}
AppPublisher=The Found Expedition
AppPublisherURL=https://github.com/fthomys/the-found-expedition
AppSupportURL=https://github.com/fthomys/the-found-expedition/issues
DefaultDirName={autopf}\The Found Expedition
DefaultGroupName=The Found Expedition
DisableProgramGroupPage=yes
DisableWelcomePage=no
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
WizardStyle=modern light windows11 hidebevels
WizardBackImageFile=..\..\assets\installer-page.png
WizardBackColor=#ecdebd
WizardImageFile=
WizardSmallImageFile=

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "de"; MessagesFile: "compiler:Languages\German.isl"

[Messages]
en.WelcomeLabel1=Ready for the expedition?
de.WelcomeLabel1=Bereit für die Expedition?
en.WelcomeLabel2=Installs The Found Expedition on this PC.%n%nTo play, you need an image of your own Xbox disc. The game is not included.
de.WelcomeLabel2=Installiert The Found Expedition auf diesem PC.%n%nZum Spielen brauchst du ein Abbild deiner eigenen Xbox-Disc. Das Spiel ist nicht enthalten.
en.ClickNext=
de.ClickNext=
en.SelectDirLabel3=The Found Expedition goes into this folder.
de.SelectDirLabel3=The Found Expedition kommt in diesen Ordner.
en.SelectDirBrowseLabel=
de.SelectDirBrowseLabel=
en.DiskSpaceMBLabel=Needs [mb] MB of disk space.
de.DiskSpaceMBLabel=Braucht [mb] MB Speicherplatz.
en.SelectTasksLabel2=
de.SelectTasksLabel2=
en.WizardSelectDir=Where to?
de.WizardSelectDir=Wohin?
en.WizardSelectTasks=Shortcut
de.WizardSelectTasks=Verknüpfung
en.WizardInstalling=On the way ...
de.WizardInstalling=Unterwegs ...
en.InstallingLabel=
de.InstallingLabel=
en.FinishedHeadingLabel=You made it!
de.FinishedHeadingLabel=Angekommen!
en.FinishedLabel=The Found Expedition is installed. Next, choose your disc image in the launcher.
en.FinishedLabelNoIcons=The Found Expedition is installed. Next, choose your disc image in the launcher.
de.FinishedLabel=The Found Expedition ist installiert. Wähle als Nächstes im Launcher das Abbild deiner Disc.
de.FinishedLabelNoIcons=The Found Expedition ist installiert. Wähle als Nächstes im Launcher das Abbild deiner Disc.
en.ClickFinish=
de.ClickFinish=

[CustomMessages]
en.End=installer-end-en.png
de.End=installer-end-de.png
en.DeleteData=Also delete the saved games and settings of The Found Expedition?%n%n%1%n%nKeep them if you want to play on after reinstalling.
de.DeleteData=Auch die Spielstände und Einstellungen von The Found Expedition löschen?%n%n%1%n%nBehalte sie, wenn du nach einer Neuinstallation weiterspielen willst.

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; First, or the whole program would be unpacked before the window opens.
Source: "..\..\assets\installer-*.png"; Flags: dontcopy noencryption
Source: "..\..\third_party\fonts\hand.ttf"; Flags: dontcopy noencryption
Source: "{#Source}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{autoprograms}\The Found Expedition"; Filename: "{app}\{#Program}"
; Windows puts a new shortcut into the first free place of the desktop, so one that is there
; stays as it is.
Name: "{autodesktop}\The Found Expedition"; Filename: "{app}\{#Program}"; Tasks: desktopicon; Check: NeedsDesktopIcon

[Run]
Filename: "{app}\{#Program}"; Description: "{cm:LaunchProgram,The Found Expedition}"; Flags: nowait postinstall skipifsilent
; The launcher puts a new version over itself silently and comes back with it.
Filename: "{app}\{#Program}"; Flags: nowait runasoriginaluser; Check: ComesBack

[Code]
function ComesBack: Boolean;
begin
  Result := WizardSilent and (ExpandConstant('{param:RELAUNCH|0}') = '1');
end;

// Also when the program moved to another folder, as the old one would lead nowhere.
function NeedsDesktopIcon: Boolean;
begin
  Result := not FileExists(ExpandConstant('{autodesktop}\The Found Expedition.lnk')) or
            (CompareText(RemoveBackslash(WizardForm.PrevAppDir), RemoveBackslash(ExpandConstant('{app}'))) <> 0);
end;

const
  Ink = $141F29;
  Pencil = $465C6E;
  Red = $1628B0;
  // Windows' LB_GETITEMHEIGHT.
  GetItemHeight = $1A1;
  // The size the pictures are drawn for.
  PageWidth = 596;
  PageHeight = 432;

var
  Plain, Map: TPngImage;
  Route: TBitmapImage;
  Percent: TNewStaticText;
  Step, Shown: Integer;

function AddFontResourceEx(Name: String; Flags, Reserved: Cardinal): Integer;
  external 'AddFontResourceExW@gdi32.dll stdcall';

function X(Value: Integer): Integer;
begin
  Result := Value * WizardForm.ClientWidth div PageWidth;
end;

function Y(Value: Integer): Integer;
begin
  Result := Value * WizardForm.ClientHeight div PageHeight;
end;

function Picture(Name: String): TPngImage;
begin
  Result := TPngImage.Create;
  Result.LoadFromFile(ExpandConstant('{tmp}\') + Name);
end;

// A clear picture of the window's size over the map, on one of the wizard's pages.
function OverMap(Page: TNewNotebookPage): TBitmapImage;
var
  Around: TControl;
  Left, Top: Integer;
begin
  Around := Page;
  while Around <> WizardForm do begin
    Left := Left - Around.Left;
    Top := Top - Around.Top;
    Around := Around.Parent;
  end;
  Result := TBitmapImage.Create(WizardForm);
  Result.Parent := Page;
  Result.Stretch := True;
  Result.BackColor := clNone;
  Result.SetBounds(Left, Top, WizardForm.ClientWidth, WizardForm.ClientHeight);
end;

procedure Show(Over: TBitmapImage; Name: String);
begin
  Over.PngImage.LoadFromFile(ExpandConstant('{tmp}\') + Name);
end;

procedure ShowPage(WithMap: Boolean);
begin
  if WithMap then
    WizardSetBackImage([Map], True, True, 255)
  else
    WizardSetBackImage([Plain], True, True, 255);
end;

procedure Place(Control: TControl; Left, Top, Width, Height: Integer);
begin
  Control.SetBounds(X(Left), Y(Top), X(Width), Y(Height));
end;

procedure Write(Control: TNewStaticText; Size, Colour: Integer);
begin
  Control.Font.Name := 'Patrick Hand';
  Control.Font.Style := [];
  Control.Font.Size := Size;
  // Else the style of the window decides about the colour.
  Control.StyleElements := [seClient, seBorder];
  Control.Font.Color := Colour;
end;

procedure InitializeWizard;
begin
  // For this process only; nothing is installed.
  ExtractTemporaryFile('hand.ttf');
  AddFontResourceEx(ExpandConstant('{tmp}\hand.ttf'), $10, 0);

  // All of them now: nothing can be unpacked while the files are being installed.
  ExtractTemporaryFiles('{tmp}\installer-*.png');
  Plain := Picture('installer-page.png');
  Map := Picture('installer-map.png');

  with WizardForm do begin
    Write(WelcomeLabel1, 17, Ink);
    Place(WelcomeLabel1, 30, 88, 240, 30);
    Write(WelcomeLabel2, 12, Pencil);
    Place(WelcomeLabel2, 30, 126, 236, 230);
    Write(FinishedHeadingLabel, 17, Ink);
    Place(FinishedHeadingLabel, 30, 88, 240, 30);
    Write(FinishedLabel, 12, Pencil);

    // Below the title that is in the picture.
    Place(MainPanel, 0, 74, PageWidth, 56);
    Write(PageNameLabel, 17, Ink);
    Place(PageNameLabel, 30, 12, 500, 30);
    PageDescriptionLabel.Visible := False;
    Place(InnerNotebook, 30, 130, PageWidth - 60, 240);
    Write(SelectDirLabel, 12, Pencil);
    Place(SelectDirLabel, 0, 0, 500, 24);
    SelectDirBitmapImage.Visible := False;
    SelectDirBrowseLabel.Visible := False;
    DirEdit.Top := Y(36);
    DirBrowseButton.Top := DirEdit.Top + (DirEdit.Height - DirBrowseButton.Height) div 2;
    Write(DiskSpaceLabel, 12, Pencil);
    DiskSpaceLabel.Top := DirEdit.Top + DirEdit.Height + Y(16);
    DiskSpaceLabel.Height := Y(24);
    SelectTasksLabel.Visible := False;
    TasksList.Top := 0;
    TasksList.Font.Name := 'Patrick Hand';
    TasksList.Font.Size := 12;
    RunList.Font.Name := 'Patrick Hand';
    RunList.Font.Size := 12;

    // Each change of a text paints the page again, so there is one only for each percent.
    ProgressGauge.Visible := False;
    StatusLabel.Visible := False;
    FilenameLabel.Visible := False;
    Percent := TNewStaticText.Create(WizardForm);
    Percent.Parent := InstallingPage;
    Percent.AutoSize := False;
    Write(Percent, 34, Red);
    Percent.SetBounds(0, 0, X(200), Y(60));
  end;
  Route := OverMap(WizardForm.InstallingPage);
  Show(OverMap(WizardForm.FinishedPage), CustomMessage('End'));
end;

procedure CurPageChanged(Page: Integer);
begin
  ShowPage((Page = wpWelcome) or (Page = wpInstalling) or (Page = wpFinished));
  if Page = wpSelectTasks then
    WizardForm.NextButton.Caption := SetupMessage(msgButtonInstall)
  else if Page = wpFinished then begin
    // Only now: Setup changes both while it fills the page, and the text would cover the list.
    Place(WizardForm.FinishedLabel, 30, 126, 236, 88);
    // No higher than its entries: the empty part of a list shows the wrong piece of the picture.
    Place(WizardForm.RunList, 28, 220, 240, 60);
    WizardForm.RunList.Height := WizardForm.RunList.Items.Count * SendMessage(WizardForm.RunList.Handle, GetItemHeight, 0, 0);
    WizardForm.NextButton.Left := WizardForm.CancelButton.Left + WizardForm.CancelButton.Width - WizardForm.NextButton.Width;
  end else
    WizardForm.NextButton.Caption := SetupMessage(msgButtonNext);
end;

procedure CurInstallProgressChanged(Done, All: Integer);
var
  Wanted: Integer;
begin
  if All <= 0 then
    Exit;
  Wanted := Trunc(100.0 * Done / All);
  if Wanted <> Shown then begin
    Shown := Wanted;
    Percent.Caption := IntToStr(Shown) + ' %';
  end;
  Wanted := Trunc(1.0 * {#RouteSteps} * Done / All);
  if Wanted > Step then begin
    Step := Wanted;
    Show(Route, Format('installer-route-%.2d.png', [Step]));
  end;
end;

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
