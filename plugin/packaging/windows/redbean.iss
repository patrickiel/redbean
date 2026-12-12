; Windows installer for Redbean (Inno Setup 6). Built by .github/workflows/build.yml:
;   iscc /DVersion=1.2.3 /DSrc=<folder with Redbean.vst3, Redbean.exe, README.md, licenses> /O<out folder> redbean.iss
; Puts the VST3 in the system's VST3 folder, where every host looks, and the standalone app in Program Files.
; Not signed: Windows SmartScreen asks once (More info, Run anyway).
; The face is drawn by Microsoft's WebView2 runtime. When it is missing, setup downloads Microsoft's installer
; for it and runs it (see [Code]). Needs Inno Setup 6.1 or later, for DownloadTemporaryFile.

#if Ver < EncodeVer(6, 1, 0)
  #error Inno Setup 6.1 or later is needed
#endif
#ifndef Version
  #error Pass /DVersion=x.y.z
#endif
#ifndef Src
  #error Pass /DSrc=<folder with the built files>
#endif

[Setup]
; never change the AppId: Windows finds an installed Redbean by it, for updates and uninstalling
AppId={{5FCDAFA4-BEC8-4EF6-B84D-995AD85CA7F7}
AppName=Redbean
AppVersion={#Version}
AppVerName=Redbean {#Version}
AppPublisher=patrickiel
AppPublisherURL=https://github.com/patrickiel/redbean
AppSupportURL=https://github.com/patrickiel/redbean/issues
AppUpdatesURL=https://github.com/patrickiel/redbean/releases
DefaultDirName={autopf}\Redbean
DisableProgramGroupPage=yes
DisableDirPage=auto
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; the VST3 folder is shared by all users and needs administrator rights
PrivilegesRequired=admin
MinVersion=10.0
OutputBaseFilename=Redbean-Windows-Setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
; the paths are relative to this file
SetupIconFile=..\..\resources\icon.ico
UninstallDisplayIcon={app}\Redbean.exe
UninstallDisplayName=Redbean {#Version}
; a host that has the plugin loaded is asked to close, so that the plugin can be replaced
CloseApplications=yes

[Types]
Name: "full"; Description: "VST3 plugin and standalone app"
Name: "custom"; Description: "Choose"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plugin (for your DAW)"; Types: full custom
Name: "app"; Description: "Standalone app"; Types: full custom

[Tasks]
Name: "desktopicon"; Description: "A desktop shortcut for the app"; Components: app; Flags: unchecked

[Files]
Source: "{#Src}\Redbean.vst3\*"; DestDir: "{commoncf64}\VST3\Redbean.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Src}\Redbean.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion
; the licences go with every install, whichever parts are chosen
Source: "{#Src}\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Src}\licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion recursesubdirs createallsubdirs

[InstallDelete]
; files a former version may have left in the bundle
Type: filesandordirs; Name: "{commoncf64}\VST3\Redbean.vst3"; Components: vst3

[Icons]
Name: "{autoprograms}\Redbean"; Filename: "{app}\Redbean.exe"; Components: app
Name: "{autodesktop}\Redbean"; Filename: "{app}\Redbean.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\Redbean.exe"; Description: "Start Redbean"; Components: app; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\Redbean.vst3"

[Messages]
FinishedLabel=Redbean is installed. Your DAW finds the VST3 plugin the next time it scans for plugins.%n%nThe first time you open it, click the unit's display to add the PODxt firmware file (see the README).

[Code]
const
  // where the WebView2 runtime registers itself, per machine (32-bit view) or per user; see Microsoft's
  // "Distribute your app and the WebView2 Runtime", section "Detect if a WebView2 Runtime is already installed"
  WebView2Key = 'SOFTWARE\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}';
  // Microsoft's Evergreen bootstrapper, about 2 MB: it downloads and installs the current runtime
  WebView2Url = 'https://go.microsoft.com/fwlink/p/?LinkId=2124703';
  WebView2Setup = 'MicrosoftEdgeWebview2Setup.exe';
  WebView2Page = 'https://developer.microsoft.com/microsoft-edge/webview2/';

function HasWebView2In(RootKey: Integer): Boolean;
var
  Version: String;
begin
  Result := RegQueryStringValue(RootKey, WebView2Key, 'pv', Version) and (Version <> '') and (Version <> '0.0.0.0');
end;

function WebView2Installed: Boolean;
begin
  Result := HasWebView2In(HKLM32) or HasWebView2In(HKLM64) or HasWebView2In(HKCU);
end;

procedure WebView2Missing(Reason: String);
begin
  Log('WebView2: ' + Reason);
  SuppressibleMsgBox('Redbean is installed, but Microsoft Edge WebView2 could not be installed (' + Reason + ').' + #13#10#13#10 +
    'Redbean draws its window with WebView2; without it, the window stays empty. Install the "Evergreen Bootstrapper" from ' +
    WebView2Page, mbInformation, MB_OK, IDOK);
end;

// after the files are in place: install WebView2 if this machine lacks it (most Windows 10 and 11 have it)
procedure InstallWebView2;
var
  ResultCode: Integer;
  Params: String;
begin
  if WebView2Installed then begin
    Log('WebView2 is installed');
    exit;
  end;
  WizardForm.StatusLabel.Caption := 'Downloading Microsoft Edge WebView2...';
  WizardForm.ProgressGauge.Style := npbstMarquee;
  try
    try
      DownloadTemporaryFile(WebView2Url, WebView2Setup, '', nil);
    except
      WebView2Missing('the download failed: ' + GetExceptionMessage);
      exit;
    end;
    WizardForm.StatusLabel.Caption := 'Installing Microsoft Edge WebView2...';
    // its own progress window when setup has a window, none when it runs silently
    Params := '/install';
    if WizardSilent then Params := '/silent /install';
    if not Exec(ExpandConstant('{tmp}\') + WebView2Setup, Params, '', SW_SHOW, ewWaitUntilTerminated, ResultCode) then
      WebView2Missing('its installer did not start: ' + SysErrorMessage(ResultCode))
    else if not WebView2Installed then
      WebView2Missing('its installer ended with code ' + IntToStr(ResultCode))
    else
      Log('WebView2 is now installed');
  finally
    WizardForm.ProgressGauge.Style := npbstNormal;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then InstallWebView2;
end;
