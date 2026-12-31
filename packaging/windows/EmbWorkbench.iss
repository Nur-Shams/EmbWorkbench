; Inno Setup Script for EmbWorkbench Windows x64 Installer
#ifndef AppVersion
  #define AppVersion "0.3.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\dist\EmbWorkbench-win64"
#endif
#ifndef OutputDir
  #define OutputDir "..\..\dist"
#endif
#ifndef OutputBaseName
  #define OutputBaseName "EmbWorkbench-v0.3.0-win64-setup"
#endif

[Setup]
AppId={{8F64D4B1-4E93-4D25-8F29-2E94F71F0E6B}
AppName=EmbWorkbench
AppVersion={#AppVersion}
AppPublisher=Md. Nur A Shams
AppPublisherURL=https://github.com/Nur-Shams/EmbWorkbench
AppSupportURL=https://github.com/Nur-Shams/EmbWorkbench/issues
DefaultDirName={autopf}\EmbWorkbench
DefaultGroupName=EmbWorkbench
AllowNoIcons=yes
LicenseFile=..\..\LICENSE
OutputDir={#OutputDir}
OutputBaseFilename={#OutputBaseName}
SetupIconFile=..\..\resources\QtSM.ico
Compression=lzma2/ultra64
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
WizardStyle=modern

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\EmbWorkbench"; Filename: "{app}\EmbWorkbench.exe"
Name: "{group}\EmbWorkbench (Demo Mode)"; Filename: "{app}\EmbWorkbench.exe"; Parameters: "--demo"
Name: "{group}\{cm:UninstallProgram,EmbWorkbench}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\EmbWorkbench"; Filename: "{app}\EmbWorkbench.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\EmbWorkbench.exe"; Description: "{cm:LaunchProgram,EmbWorkbench}"; Flags: nowait postinstall skipifsilent
