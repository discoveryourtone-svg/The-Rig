; Inno Setup script for The Rig (Windows installer).
; Built by .github/workflows/build.yml. Pass the version on the command line:
;   ISCC.exe /DMyAppVersion=0.1.0 installer\TheRig.iss

#ifndef MyAppVersion
  #define MyAppVersion "0.0.0"
#endif

#define MyAppName "The Rig"
#define MyAppPublisher "Discover Your Tone"

[Setup]
AppId={{6B1F0C2E-5D7A-4C8B-9E31-7A2D4F6B8C10}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
OutputDir=..\dist
OutputBaseFilename=TheRig-{#MyAppVersion}-win-Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
UninstallDisplayName={#MyAppName}

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked

[Files]
; Standalone app
Source: "..\build\TheRig_artefacts\Release\Standalone\The Rig.exe"; DestDir: "{app}"; Flags: ignoreversion
; VST3 plugin (a folder bundle, installed to the system VST3 folder so DAWs find it)
Source: "..\build\TheRig_artefacts\Release\VST3\The Rig.vst3\*"; DestDir: "{commoncf}\VST3\The Rig.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\The Rig.exe"
Name: "{group}\Uninstall {#MyAppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\The Rig.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\The Rig.exe"; Description: "Launch {#MyAppName}"; Flags: nowait postinstall skipifsilent
