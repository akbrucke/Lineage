#define MyAppName "Lineage"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "Hanging Puppet Audio"
#define MyAppURL "https://github.com/hangingpuppetaudio/Lineage"

[Setup]
AppId={{8F4B2C19-6D3A-4E8B-9A12-5C7E0D4B3F1A}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
DefaultDirName={autopf}\{#MyAppPublisher}\{#MyAppName}
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
OutputDir=..\installer_out
OutputBaseFilename=Lineage-{#MyAppVersion}-Windows-x64-Setup

[Types]
Name: "full"; Description: "Full installation (VST3 + CLAP + Manual)"
Name: "custom"; Description: "Custom installation"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 Plugin (Lineage.vst3)"; Types: full custom; Flags: fixed
Name: "clap"; Description: "CLAP Plugin (Lineage.clap)"; Types: full custom
Name: "manual"; Description: "User Manual (PDF)"; Types: full custom

[Files]
; VST3 bundle (recursive copy of the .vst3 folder)
Source: "..\build\Lineage_artefacts\Release\VST3\Lineage.vst3\*"; DestDir: "{commoncf}\VST3\Lineage.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs

; CLAP single-file binary
Source: "..\build\Lineage_artefacts\Release\CLAP\Lineage.clap"; DestDir: "{commoncf}\CLAP"; Components: clap; Flags: ignoreversion

; User Manual PDF
Source: "..\docs\Lineage User Manual.pdf"; DestDir: "{app}"; Components: manual; Flags: ignoreversion