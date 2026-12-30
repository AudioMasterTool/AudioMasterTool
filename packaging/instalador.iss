; AudioMasterTool: instalador para Windows (Inno Setup 6).
;
; Lo genera packaging\crear-instalador.ps1 a partir del mismo paquete .zip que usan las actualizaciones, así que
; instala exactamente lo mismo. No hace falta tocar este archivo para cada versión: la versión y las carpetas
; llegan como /D al compilarlo.
;
; Se instala para el usuario (en %LOCALAPPDATA%\Programs\AudioMasterTool), sin pedir permisos de administrador:
; el programa se actualiza solo copiando los archivos nuevos en su carpeta, y en «Archivos de programa» no podría.

#ifndef AppVersion
  #error Falta /DAppVersion=x.y.z
#endif
#ifndef SourceDir
  #error Falta /DSourceDir=<carpeta con el contenido del paquete>
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif

#define AppName "AudioMasterTool"
#define AppExe "AudioMasterTool.exe"
; La dirección del repositorio la pasa crear-instalador.ps1 (sale de AMT_UPDATE_REPOSITORY en CMakeLists.txt)
#ifndef AppUrl
  #define AppUrl "https://github.com/AudioMasterTool/AudioMasterTool"
#endif

[Setup]
; Identificador fijo: con él, cada versión nueva se instala encima de la anterior. No cambiarlo nunca
; (el actualizador del programa, src/update/Updater.cpp, lo usa para poner la versión nueva en «Aplicaciones»).
AppId={{6C1E4A72-3B8D-4F5E-9A21-7D0C5B9E8F43}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=Carlos (ccorderodev)
AppPublisherURL={#AppUrl}
AppSupportURL={#AppUrl}/issues
AppUpdatesURL={#AppUrl}/releases
AppCopyright=Copyright (C) 2025-2026 Carlos (ccorderodev). Licencia AGPLv3.
VersionInfoVersion={#AppVersion}
VersionInfoProductName={#AppName}
VersionInfoProductVersion={#AppVersion}
VersionInfoCompany=AudioMasterTool
VersionInfoCopyright=Copyright (C) 2025-2026 Carlos (ccorderodev)
VersionInfoDescription=Instalador de {#AppName}

; Imagen de marca (packaging\icono\generar-icono.py): icono del instalador y del desinstalador, e imágenes del
; asistente (con versión a doble resolución para pantallas con escala)
SetupIconFile=icono\AudioMasterTool.ico
WizardImageFile=icono\asistente-grande.bmp,icono\asistente-grande@2x.bmp
WizardSmallImageFile=icono\asistente-pequeno.bmp,icono\asistente-pequeno@2x.bmp

; Para el usuario, sin administrador ({autopf} = %LOCALAPPDATA%\Programs con PrivilegesRequired=lowest)
PrivilegesRequired=lowest
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
DisableDirPage=auto
UsePreviousAppDir=yes

ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0

WizardStyle=modern
ShowLanguageDialog=auto
UninstallDisplayIcon={app}\{#AppExe}
UninstallDisplayName={#AppName}

; Si el programa está abierto, se cierra antes de copiar (y se vuelve a abrir al acabar si se quiere)
CloseApplications=yes
RestartApplications=no

OutputDir={#OutputDir}
OutputBaseFilename=AudioMasterTool-Setup
Compression=lzma2/max
SolidCompression=yes
LZMANumBlockThreads=4

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
es.ConnectClaude=Conectar con Claude Desktop (para componer canciones con IA)
en.ConnectClaude=Connect to Claude Desktop (to compose songs with AI)
es.SingingVoice=Descargar la voz que canta, CHiAKi (unos 450 MB). Al marcarla aceptas sus condiciones: chiaki.ch/en/character/chiaki
en.SingingVoice=Download the CHiAKi singing voice (about 450 MB). By ticking this you accept its terms: chiaki.ch/en/character/chiaki
es.ExtraTasks=Opciones:
en.ExtraTasks=Options:
es.DataTitle=Dónde guardar tus cosas
en.DataTitle=Where to keep your things
es.DataSubtitle=Instrumentos descargados, canciones, exportaciones, modelos de IA y voces.
en.DataSubtitle=Downloaded instruments, songs, exports, AI models and voices.
es.DataText=Pueden ocupar bastante: elige un disco con sitio. Se puede cambiar después en Ajustes. Al desinstalar el programa, esta carpeta no se borra.
en.DataText=They can take up a lot of space: choose a drive with room. You can change it later in Settings. Uninstalling the program does not delete this folder.
es.DataFolderName=AudioMasterTool Datos
en.DataFolderName=AudioMasterTool Data
es.DataInsideProgram=Esa carpeta está dentro de la del programa, que se borra al desinstalar. Elige otra.
en.DataInsideProgram=That folder is inside the program folder, which is deleted when you uninstall. Choose another one.
es.DataCannotCreate=No se puede crear esa carpeta. Elige otra.
en.DataCannotCreate=That folder cannot be created. Choose another one.
es.Manual=Manual de AudioMasterTool
en.Manual=AudioMasterTool manual

; La opción de Claude solo existe si el paquete trae el script, y solo se ofrece si Claude Desktop está instalado
#define HasClaudeScript FileExists(AddBackslash(SourceDir) + "conectar-con-claude.ps1")

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
#if HasClaudeScript
Name: "claude"; Description: "{cm:ConnectClaude}"; GroupDescription: "{cm:ExtraTasks}"; Flags: unchecked; Check: ClaudeDesktopInstalled
#endif
; La voz no va en el paquete (tiene sus propias condiciones): la baja y la comprueba el propio programa
Name: "voz"; Description: "{cm:SingingVoice}"; GroupDescription: "{cm:ExtraTasks}"; Flags: unchecked; Check: SingingVoiceMissing

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{group}\{cm:Manual}"; Filename: "{app}\Manual\Manual-AudioMasterTool.html"; Languages: es; Check: ManualIncluded('Manual-AudioMasterTool.html')
Name: "{group}\{cm:Manual}"; Filename: "{app}\Manual\Manual-AudioMasterTool-EN.html"; Languages: en; Check: ManualIncluded('Manual-AudioMasterTool-EN.html')
Name: "{group}\{cm:UninstallProgram,{#AppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Run]
#if HasClaudeScript
; En una ventana visible: el script avisa si Claude está abierto y espera a que se cierre; -Pausa deja leer el resultado
Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; \
  Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\conectar-con-claude.ps1"" -Pausa"; \
  WorkingDir: "{app}"; StatusMsg: "{cm:ConnectClaude}"; Tasks: claude; Flags: waituntilterminated
#endif
; En una ventana visible, para ver cómo va; si falla se queda abierta con el motivo (y se puede instalar luego desde el Estudio)
Filename: "{cmd}"; Parameters: "/C ""chcp 65001 >nul & ""{app}\AudioMasterToolCLI.exe"" install-voice --accept-terms || pause"""; \
  WorkingDir: "{app}"; StatusMsg: "{cm:SingingVoice}"; Tasks: voz; Flags: waituntilterminated
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; Lo que hayan añadido las actualizaciones automáticas (archivos de versiones posteriores a la instalada).
; Los ajustes, proyectos y bibliotecas están en otras carpetas y no se tocan.
Type: filesandordirs; Name: "{app}"

[Code]
var
  DataPage: TInputDirWizardPage;
  DataSuggested: String;     // lo último que se propuso: si el usuario no lo ha tocado, sigue a la carpeta del programa
  DataShown: Boolean;

// La elección va en un archivo de texto que leen el programa y la línea de órdenes (src/core/DataFolder.h)
function DataChoiceFile: String;
begin
  Result := ExpandConstant('{userappdata}\AudioMasterTool\carpeta-de-datos.txt');
end;

function DefaultDataDir: String;
begin
  Result := ExpandConstant('{userdocs}\AudioMasterTool');
end;

// En el disco de Documentos, en Documentos; si el programa se instala en otro, al lado de él (nunca dentro: se borra al desinstalar)
function SuggestedDataDir: String;
begin
  if CompareText(ExtractFileDrive(WizardDirValue), ExtractFileDrive(DefaultDataDir)) = 0 then
    Result := DefaultDataDir
  else
    Result := AddBackslash(ExtractFileDir(RemoveBackslashUnlessRoot(WizardDirValue))) + CustomMessage('DataFolderName');
end;

function IsInsideProgram(Dir: String): Boolean;
begin
  Result := Pos(Lowercase(AddBackslash(RemoveBackslashUnlessRoot(WizardDirValue))), Lowercase(AddBackslash(Dir))) = 1;
end;

procedure InitializeWizard;
begin
  DataPage := CreateInputDirPage(wpSelectDir, CustomMessage('DataTitle'), CustomMessage('DataSubtitle'),
                                 CustomMessage('DataText'), False, '');
  DataPage.Add('');
end;

// Solo la primera vez: quien ya usa el programa tiene sus cosas en su sitio, y lo cambia en Ajustes
function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := (PageID = DataPage.ID)
            and (FileExists(DataChoiceFile) or FileExists(ExpandConstant('{userappdata}\AudioMasterTool\AudioMasterTool.settings')));
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if CurPageID = DataPage.ID then
  begin
    if (DataPage.Values[0] = '') or (DataPage.Values[0] = DataSuggested) then
    begin
      DataSuggested := SuggestedDataDir;
      DataPage.Values[0] := DataSuggested;
    end;
    DataShown := True;
  end;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if CurPageID = DataPage.ID then
  begin
    if IsInsideProgram(DataPage.Values[0]) then
    begin
      MsgBox(CustomMessage('DataInsideProgram'), mbError, MB_OK);
      Result := False;
    end
    else if not ForceDirectories(DataPage.Values[0]) then
    begin
      MsgBox(CustomMessage('DataCannotCreate'), mbError, MB_OK);
      Result := False;
    end;
  end;
end;

// Antes de copiar nada, para que lo que se descarga al final (la voz) ya vaya a su sitio
procedure CurStepChanged(CurStep: TSetupStep);
var
  Lines: TArrayOfString;
begin
  if (CurStep = ssInstall) and DataShown and not WizardSilent
     and (CompareText(RemoveBackslashUnlessRoot(DataPage.Values[0]), DefaultDataDir) <> 0) then
  begin
    SetArrayLength(Lines, 1);
    Lines[0] := RemoveBackslashUnlessRoot(DataPage.Values[0]);
    if ForceDirectories(ExtractFileDir(DataChoiceFile)) then
      SaveStringsToUTF8File(DataChoiceFile, Lines, False);
  end;
end;

function ClaudeDesktopInstalled: Boolean;
begin
  Result := DirExists(ExpandConstant('{userappdata}\Claude'));
end;

function SingingVoiceMissing: Boolean;
begin
  Result := not FileExists(ExpandConstant('{userappdata}\AudioMasterTool\Voces\chiaki\voz.json'));
end;

function ManualIncluded(Name: String): Boolean;
begin
  Result := FileExists(ExpandConstant('{app}\Manual\') + Name);
end;
