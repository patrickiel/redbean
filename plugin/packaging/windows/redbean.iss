; Windows installer for Redbean (Inno Setup 6). Built by .github/workflows/build.yml:
;   iscc /DVersion=1.2.3 /DSrc=<folder with Redbean.vst3, Redbean.exe, README.md, licenses> /O<out folder> redbean.iss
; Puts the VST3 in the system's VST3 folder, where every host looks, and the standalone app in Program Files.
; Not signed: Windows SmartScreen asks once (More info, Run anyway).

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
