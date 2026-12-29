; Instalador de Windows (Inno Setup 6) para Modificador de Metadatos.
; Se compila desde la raíz del repo con:  ISCC.exe packaging\windows\ModificadorDeMetadatos.iss
; Requiere que antes exista dist\stage\ (lo genera scripts/package_windows.sh).

#define MyAppName "Modificador de Metadatos"
; La version se puede pasar con:  ISCC.exe /DMyAppVersion=1.2.3 script.iss
#ifndef MyAppVersion
  #define MyAppVersion "1.2.0"
#endif
#define MyAppPublisher "Modificador de Metadatos"
#define MyAppExeName "ModificadorDeMetadatos.exe"
#define MyAppId "{{8E2C3D1A-6F4B-4C7E-9A5D-2B7F0C1D3E4F}"

[Setup]
AppId={#MyAppId}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
VersionInfoVersion={#MyAppVersion}
DefaultDirName={autopf}\ModificadorDeMetadatos
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
; Por defecto instalación por usuario (sin UAC). Si se ejecuta como administrador
; se puede elegir "para todos los usuarios".
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\..\dist
OutputBaseFilename=ModificadorDeMetadatos-{#MyAppVersion}-windows-x64-setup
SetupIconFile=..\..\resources\icons\app.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
UninstallDisplayName={#MyAppName}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
LicenseFile=..\..\licenses\GPL-3.0.txt

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "desktopicon"; Description: "Crear un acceso directo en el escritorio"; GroupDescription: "Acciones adicionales:"; Flags: unchecked

[Files]
; dist\stage contiene el ejecutable, Qt, TagLib, MeCab, el diccionario ipadic y las licencias.
; No lleva portable.flag: la versión instalada guarda los ajustes en %LOCALAPPDATA%.
Source: "..\..\dist\stage\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Desinstalar {#MyAppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Iniciar {#MyAppName}"; Flags: nowait postinstall skipifsilent
