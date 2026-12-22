#ifndef Version
  #define Version "0.0.0"
#endif
[Setup]
AppId={{7C1B6E0A-5B0E-4D53-9A6E-6D1F0C2A6606}
AppName=UNIT 6
AppVersion={#Version}
AppPublisher=Transistor Labs
AppPublisherURL=https://ticcoross.gumroad.com/
DefaultDirName={autopf}\Transistor Labs\UNIT 6
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\dist
OutputBaseFilename=UNIT-6-{#Version}-Windows-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
[Types]
Name: "full"; Description: "VST3 plugin and standalone app"
Name: "custom"; Description: "Choose"; Flags: iscustom
[Components]
Name: "vst3"; Description: "VST3 plugin"; Types: full custom
Name: "app"; Description: "Standalone app"; Types: full custom
[Files]
Source: "..\build\UNIT6_artefacts\Release\VST3\UNIT 6.vst3\*"; DestDir: "{commoncf64}\VST3\UNIT 6.vst3"; Flags: recursesubdirs ignoreversion; Components: vst3
Source: "..\build\UNIT6_artefacts\Release\Standalone\UNIT 6.exe"; DestDir: "{app}"; Flags: ignoreversion; Components: app
[Icons]
Name: "{autoprograms}\UNIT 6"; Filename: "{app}\UNIT 6.exe"; Components: app
