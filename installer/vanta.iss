[Setup]
AppId={{6B0B8B7A-3E55-4C41-9B7E-5A2C1D9F4E21}
AppName=VANTA STUDIO
AppVersion=0.2.0
SetupIconFile=..\assets\vanta.ico
DefaultDirName={autopf}\VANTA STUDIO
DefaultGroupName=VANTA STUDIO
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.19041
LicenseFile=..\LICENSE
OutputDir=..\out
OutputBaseFilename=VantaStudio-Setup
Compression=lzma2
SolidCompression=yes
UninstallDisplayIcon={app}\bin\64bit\VantaStudio.exe

[Files]
Source: "..\dist\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion
Source: "..\vc_redist.x64.exe"; DestDir: "{tmp}"; Flags: deleteafterinstall

[Icons]
Name: "{group}\VANTA STUDIO"; Filename: "{app}\bin\64bit\VantaStudio.exe"; WorkingDir: "{app}\bin\64bit"
Name: "{autodesktop}\VANTA STUDIO"; Filename: "{app}\bin\64bit\VantaStudio.exe"; WorkingDir: "{app}\bin\64bit"

[Run]
Filename: "{tmp}\vc_redist.x64.exe"; Parameters: "/install /quiet /norestart"; StatusMsg: "Laufzeitbibliotheken werden installiert..."
Filename: "{app}\bin\64bit\VantaStudio.exe"; Description: "VANTA STUDIO starten"; Flags: nowait postinstall skipifsilent runasoriginaluser
