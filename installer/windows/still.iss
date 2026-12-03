; Still - Windows installer
; AppVersion / AppVerName are rewritten by .github/workflows/build-windows.yml
; from the project version in CMakeLists.txt. Do not hand-edit them.
;
; OutputBaseFilename is intentionally unversioned so that
; https://github.com/mixedbysoda-stack/still/releases/latest/download/Still-Windows-Installer.exe
; stays valid across releases, matching how the macOS pkg is linked.

[Setup]
AppName=Still
AppVersion=1.0.1
AppVerName=Still v1.0.1
AppPublisher=Carbonated Audio
AppPublisherURL=https://carbonatedaudio.com
AppSupportURL=https://carbonatedaudio.com/still
DefaultDirName={autopf}\Carbonated Audio\Still
DefaultGroupName=Carbonated Audio
OutputDir=..\..\dist\Windows\Installer
OutputBaseFilename=Still-Windows-Installer
Compression=lzma
SolidCompression=yes
ArchitecturesInstallIn64BitMode=x64compatible
DisableProgramGroupPage=yes
PrivilegesRequired=admin
UninstallDisplayName=Still
WizardStyle=modern

[Files]
; VST3 goes to the shared 64-bit VST3 folder every Windows DAW scans.
Source: "..\..\dist\Windows\VST3\Still.vst3\*"; DestDir: "{commoncf64}\VST3\Still.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

; Standalone app
Source: "..\..\dist\Windows\Standalone\Still.exe"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\Still"; Filename: "{app}\Still.exe"
Name: "{group}\Uninstall Still"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\Still.exe"; Description: "Launch Still"; Flags: nowait postinstall skipifsilent
