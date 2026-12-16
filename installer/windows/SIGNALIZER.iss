; SIGNALIZER - Windows installer (Inno Setup 6)
;
; The user picks which parts to install:
;   - VST3 plugin  -> C:\Program Files\Common Files\VST3
;   - Standalone   -> C:\Program Files\SIGNALIZER
;
; Build the Release artefacts first:
;   cmake --build build --config Release --target SIGNALIZER_All
;
; Compile this script:
;   ISCC.exe installer\windows\SIGNALIZER.iss
; Optional overrides:
;   ISCC.exe /DAppVersion=1.0.0 /DBuildDir=C:\path\to\Release SIGNALIZER.iss

#define AppName "SIGNALIZER"
#define AppPublisher "SIGNALIZER"
#define AppExeName "SIGNALIZER.exe"
#define Vst3Name "SIGNALIZER.vst3"

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif

#ifndef BuildDir
  #define BuildDir "..\..\build\SIGNALIZER_artefacts\Release"
#endif

[Setup]
; Stable identity for upgrades and uninstall entries.
AppId={{0E5C6A1B-6F5A-4E1B-9E77-3C1A2B4D5E60}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
VersionInfoVersion={#AppVersion}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
OutputDir=..\..\dist
OutputBaseFilename={#AppName}-{#AppVersion}-win64
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
PrivilegesRequired=admin
UninstallDisplayName={#AppName} {#AppVersion}
UninstallDisplayIcon={app}\{#AppExeName}

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Components]
Name: "vst3";       Description: "VST3 plugin (64-bit) - for DAWs";   Types: full custom
Name: "standalone"; Description: "Standalone app - system audio analyser"; Types: full custom

[Files]
; VST3 bundle, copied with its Contents folder.
Source: "{#BuildDir}\VST3\{#Vst3Name}\*"; DestDir: "{commoncf64}\VST3\{#Vst3Name}"; \
    Flags: ignoreversion recursesubdirs createallsubdirs; Components: vst3

; Standalone application.
Source: "{#BuildDir}\Standalone\{#AppExeName}"; DestDir: "{app}"; \
    Flags: ignoreversion; Components: standalone

; User manuals of all 30 languages. The plugin and the app both look in this folder.
Source: "..\..\Manual\pdf\*.pdf"; DestDir: "{app}\Manuals"; \
    Flags: ignoreversion; Components: vst3 or standalone

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExeName}"; Components: standalone
Name: "{group}\Uninstall {#AppName}"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\{#AppExeName}"; Description: "Launch {#AppName}"; \
    Flags: nowait postinstall skipifsilent; Components: standalone

[Code]
{ The wizard must not finish with zero components selected. }
function NextButtonClick (CurPageID: Integer): Boolean;
begin
  Result := True;

  if (CurPageID = wpSelectComponents) and (WizardForm.ComponentsList.CheckedCount = 0) then
  begin
    MsgBox ('Select at least one component to install.', mbError, MB_OK);
    Result := False;
  end;
end;
