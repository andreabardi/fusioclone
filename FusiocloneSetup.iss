#define ReleaseDir "build\Fusioclone_artefacts\Release"
#define Version "1.0.0"
[Setup]
AppId=AndreaBardi.Fusioclone
AppName=Fusioclone
AppVersion={#Version}
AppPublisher=Andrea Bardi
AppPublisherURL=https://github.com/andreabardi/fusioclone
DefaultDirName={autopf}\Fusioclone
DisableDirPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
LicenseFile=LICENSE
OutputDir=.
OutputBaseFilename=Fusioclone-{#Version}-Win64-Setup
Compression=lzma2
SolidCompression=yes

[Files]
Source: "{#ReleaseDir}\VST3\Fusioclone.vst3\*"; DestDir: "{commoncf64}\VST3\Fusioclone.vst3"; Excludes: "*.lib,*.exp,*.pdb"; Flags: ignoreversion recursesubdirs
Source: "{#ReleaseDir}\Standalone\Fusioclone.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "LICENSE"; DestDir: "{app}"
Source: "NOTICE.md"; DestDir: "{app}"
Source: "build\GPL-3.0.txt"; DestDir: "{app}"
Source: "build\JUCE-8.0.8.zip"; DestDir: "{app}\Source"; Flags: nocompression
Source: "src\*"; DestDir: "{app}\Source\src"; Flags: recursesubdirs
Source: "tests\*"; DestDir: "{app}\Source\tests"; Excludes: "*.pyc"
Source: "CMakeLists.txt"; DestDir: "{app}\Source"
Source: "FusiocloneSetup.iss"; DestDir: "{app}\Source"
Source: "README.md"; DestDir: "{app}\Source"

[Icons]
Name: "{commonprograms}\Fusioclone"; Filename: "{app}\Fusioclone.exe"
