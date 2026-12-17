[Setup]
AppName=Vintage Rotary
AppVersion=0.1.0
DefaultDirName={commonpf}\Common Files\VST3\Vintage Rotary.vst3
DisableDirPage=yes
DefaultGroupName=Vintage Rotary
OutputDir=installer-out
OutputBaseFilename=Vintage-Rotary-Windows-Setup
Compression=lzma
SolidCompression=yes
ArchitecturesAllowed=x64compatible arm64
ArchitecturesInstallIn64BitMode=x64compatible arm64

[Files]
Source: "build\RotarySpeaker_artefacts\Release\VST3\Vintage Rotary.vst3\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
