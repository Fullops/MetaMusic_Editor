; Instalador de Windows (Inno Setup 6) para MetaMusic Editor.
; Se compila desde la raíz del repo con:  ISCC.exe packaging\windows\MetaMusicEditor.iss
; Requiere que antes exista dist\stage\ (lo genera scripts/package_windows.sh).

#define MyAppName "MetaMusic Editor"
; La version se puede pasar con:  ISCC.exe /DMyAppVersion=1.2.3 script.iss
#ifndef MyAppVersion
  #define MyAppVersion "2.0.0"
#endif
#define MyAppPublisher "MetaMusic Editor"
#define MyAppExeName "MetaMusicEditor.exe"
#define MyAppId "{{B7E4A1C2-3D5F-4A68-9C0E-7F2B6D8A1E34}"

[Setup]
AppId={#MyAppId}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
VersionInfoVersion={#MyAppVersion}
DefaultDirName={autopf}\MetaMusicEditor
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
; Por defecto instalación por usuario (sin UAC). Si se ejecuta como administrador
; se puede elegir "para todos los usuarios".
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\..\dist
OutputBaseFilename=MetaMusicEditor-{#MyAppVersion}-windows-x64-setup
SetupIconFile=..\..\resources\icons\app.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
UninstallDisplayName={#MyAppName}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
; Misma licencia que licenses\GPL-3.0.txt, maquetada para la ventana del instalador.
LicenseFile=license-installer.rtf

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

[Code]
// Avisa si ya hay una versión instalada: actualizar, reinstalar o volver atrás.
const
  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{B7E4A1C2-3D5F-4A68-9C0E-7F2B6D8A1E34}_is1';

var
  ReadyCaption: String;

function InstalledVersion(): String;
begin
  Result := '';
  if not RegQueryStringValue(HKA, UninstallKey, 'DisplayVersion', Result) then
    if not RegQueryStringValue(HKCU, UninstallKey, 'DisplayVersion', Result) then
      RegQueryStringValue(HKLM, UninstallKey, 'DisplayVersion', Result);
end;

function InitializeSetup(): Boolean;
var
  Previous: String;
  OldPacked, NewPacked: Int64;
  Order: Integer;
begin
  Result := True;
  ReadyCaption := '';
  Previous := InstalledVersion();
  if (Previous = '') or not StrToVersion(Previous, OldPacked)
     or not StrToVersion('{#MyAppVersion}', NewPacked) then
    Exit;

  Order := ComparePackedVersion(NewPacked, OldPacked);
  if Order > 0 then
    ReadyCaption := 'Actualizar'
  else if Order = 0 then
    ReadyCaption := 'Reinstalar'
  else
    ReadyCaption := 'Instalar anterior';

  // Las instalaciones desatendidas no preguntan.
  if WizardSilent() then
    Exit;

  if Order > 0 then
    Result := MsgBox('Tienes instalada la versión ' + Previous + '.' + #13#10#13#10 +
      'Se actualizará a la versión {#MyAppVersion}. Tus ajustes y correcciones se conservan.',
      mbInformation, MB_OKCANCEL) = IDOK
  else if Order = 0 then
    Result := MsgBox('La versión {#MyAppVersion} ya está instalada.' + #13#10#13#10 +
      '¿Quieres reinstalarla?', mbConfirmation, MB_YESNO) = IDYES
  else
    Result := MsgBox('Tienes instalada la versión ' + Previous + ', más reciente que la {#MyAppVersion}.'
      + #13#10#13#10 + '¿Quieres volver a la versión anterior? Los ajustes guardados por la versión '
      + 'más reciente podrían no reconocerse.', mbError, MB_YESNO or MB_DEFBUTTON2) = IDYES;
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if (CurPageID = wpReady) and (ReadyCaption <> '') then
    WizardForm.NextButton.Caption := ReadyCaption;
end;
