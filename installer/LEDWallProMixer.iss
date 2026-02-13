; ═══════════════════════════════════════════════════════════════════════════════
;  LEDWall Pro Mixer — InnoSetup Installer Script
;  
;  Build with: iscc.exe installer/LEDWallProMixer.iss
;  
;  Prerequisites:
;    1. Build the project in Release mode (cmake --build build_release)
;    2. Run this script with InnoSetup 6.x compiler
;    3. VC++ Redistributable (vc_redist.x64.exe) in installer/redist/
;
;  Output: installer/Output/LEDWallProMixer-Setup-1.0.0.exe
; ═══════════════════════════════════════════════════════════════════════════════

#define MyAppName "LEDWall Pro Mixer"
#define MyAppVersion "3.0.0"
#define MyAppPublisher "LEDWall Pro"
#define MyAppURL "https://ledwallpro.com"
#define MyAppExeName "LEDWallProMixer.exe"

; Build output directory (Release build)
#define BuildDir "..\build_release"

[Setup]
; Unique application ID (generated GUID — do NOT change between versions)
AppId={{B7E3F2A1-4D8C-4F5E-9A1B-3C7D8E2F6A4B}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
AllowNoIcons=yes
; Output installer to installer/Output/
OutputDir=Output
OutputBaseFilename=LEDWallProMixer-Setup-{#MyAppVersion}
; Application icon
SetupIconFile=..\resources\icons\Logo r piuma.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
; Compression
Compression=lzma2/ultra64
SolidCompression=yes
; Require 64-bit Windows
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; Minimum Windows version (Windows 10)
MinVersion=10.0
; Installer privileges
PrivilegesRequired=admin
; Branding
WizardStyle=modern
; Disk space
DiskSpanning=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "italian"; MessagesFile: "compiler:Languages\Italian.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "quicklaunchicon"; Description: "{cm:CreateQuickLaunchIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked; OnlyBelowVersion: 6.1; Check: not IsAdminInstallMode

[Files]
; ── Main executable ──────────────────────────────────────────────
Source: "{#BuildDir}\{#MyAppExeName}"; DestDir: "{app}"; Flags: ignoreversion

; ── Qt DLLs and plugins (deployed by windeployqt) ───────────────
Source: "{#BuildDir}\Qt6Core.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\Qt6Gui.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\Qt6Widgets.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\Qt6OpenGL.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\Qt6OpenGLWidgets.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\Qt6Network.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\Qt6Svg.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\opengl32sw.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#BuildDir}\d3dcompiler_47.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist

; ── Qt plugins ───────────────────────────────────────────────────
Source: "{#BuildDir}\platforms\*"; DestDir: "{app}\platforms"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#BuildDir}\styles\*"; DestDir: "{app}\styles"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "{#BuildDir}\imageformats\*"; DestDir: "{app}\imageformats"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "{#BuildDir}\iconengines\*"; DestDir: "{app}\iconengines"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "{#BuildDir}\tls\*"; DestDir: "{app}\tls"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "{#BuildDir}\networkinformation\*"; DestDir: "{app}\networkinformation"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "{#BuildDir}\generic\*"; DestDir: "{app}\generic"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist

; ── FFmpeg DLLs ──────────────────────────────────────────────────
Source: "{#BuildDir}\avcodec-*.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#BuildDir}\avdevice-*.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#BuildDir}\avfilter-*.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#BuildDir}\avformat-*.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#BuildDir}\avutil-*.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#BuildDir}\swresample-*.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#BuildDir}\swscale-*.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist

; ── Config files ─────────────────────────────────────────────────
Source: "{#BuildDir}\config\*"; DestDir: "{app}\config"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
; Fallback: copy from source if not in build dir
Source: "..\config\default.json"; DestDir: "{app}\config"; Flags: ignoreversion skipifsourcedoesntexist

; ── Resources ────────────────────────────────────────────────────
Source: "..\resources\icons\Logo r piuma.ico"; DestDir: "{app}\resources\icons"; Flags: ignoreversion
Source: "..\resources\icons\Logo r piuma.png"; DestDir: "{app}\resources\icons"; Flags: ignoreversion skipifsourcedoesntexist

; ── VC++ Redistributable ─────────────────────────────────────────
; Downloaded from: https://aka.ms/vs/17/release/vc_redist.x64.exe
Source: "redist\vc_redist.x64.exe"; DestDir: "{tmp}"; Flags: deleteafterinstall skipifsourcedoesntexist

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
; Install VC++ Redistributable silently (if included)
Filename: "{tmp}\vc_redist.x64.exe"; Parameters: "/install /quiet /norestart"; \
    StatusMsg: "Installing Visual C++ Redistributable..."; \
    Flags: waituntilterminated skipifdoesntexist; \
    Check: VCRedistNeedsInstall

; Launch application after install
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; \
    Flags: nowait postinstall skipifsilent

[UninstallDelete]
; Clean up config directory on uninstall (user may have modified config)
Type: dirifempty; Name: "{app}\config"
Type: dirifempty; Name: "{app}\resources\icons"
Type: dirifempty; Name: "{app}\resources"
Type: dirifempty; Name: "{app}"

[Code]
// Check if VC++ Redistributable is already installed
function VCRedistNeedsInstall: Boolean;
var
  Version: String;
begin
  // Check for VS 2015-2022 VC++ Redist (x64)
  // Registry key exists if any version of the redist is installed
  Result := True;
  if RegQueryStringValue(HKLM, 'SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64',
                         'Version', Version) then
  begin
    // v14.x is installed. Check minimum version (14.38 = VS 2022 17.8)
    // We accept any v14.x since we build with v14.3x
    Result := False;
    Log('VC++ Redistributable already installed: ' + Version);
  end;
end;
