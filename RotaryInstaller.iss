[Setup]
AppName=Hammond Rotary
AppVersion=0.2.0
AppPublisher=Vule Audio
DefaultDirName={commonpf}\Common Files\VST3\Vule Audio\Hammond Rotary.vst3
DisableDirPage=yes
DefaultGroupName=Hammond Rotary
OutputDir=installer-out
OutputBaseFilename=Hammond-Rotary-Windows-Setup
Compression=lzma
SolidCompression=yes
ArchitecturesAllowed=x64compatible arm64
ArchitecturesInstallIn64BitMode=x64compatible arm64

[Files]
Source: "build\RotarySpeaker_artefacts\Release\VST3\Hammond Rotary.vst3\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
