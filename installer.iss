; Instalador oficial de La Pauta Studio para Windows (Inno Setup 6).
; Se compila desde GitHub Actions usando installer.iss en la raiz del repositorio.

#define MyAppName "La Pauta Studio"
#define MyAppVersion "0.1.0"
#define MyAppPublisher "La Pauta"
#define MyAppExe "La Pauta Studio.exe"
#define MyAppId "{{B7A3C1D2-5E4F-4A6B-9C8D-2F1E0A3B4C5D}"

[Setup]
AppId={#MyAppId}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\La Pauta Studio
DefaultGroupName={#MyAppName}
UninstallDisplayIcon={app}\{#MyAppExe}
#if FileExists("Assets\icon.ico")
SetupIconFile=Assets\icon.ico
#endif
OutputDir=installer_output
OutputBaseFilename=LaPautaStudio-Setup-{#MyAppVersion}
SetupLogging=yes
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "desktopicon"; Description: "Crear un acceso directo en el escritorio"; GroupDescription: "Accesos directos:"; Flags: unchecked

[Files]
; El nombre y la ruta deben coincidir con PRODUCT_NAME de juce_add_gui_app.
Source: "build\LaPautaStudio_artefacts\Release\{#MyAppExe}"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\La Pauta Studio"; Filename: "{app}\{#MyAppExe}"; WorkingDir: "{app}"
Name: "{group}\Desinstalar La Pauta Studio"; Filename: "{uninstallexe}"
Name: "{autodesktop}\La Pauta Studio"; Filename: "{app}\{#MyAppExe}"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExe}"; Description: "Abrir La Pauta Studio"; WorkingDir: "{app}"; Flags: nowait postinstall skipifsilent
