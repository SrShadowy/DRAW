; Instalador do DRAW para Windows (Inno Setup 7). Empacota a pasta portátil já pronta e validada; quem
; chama é build_windows.ps1 e build_windows_cross.sh:
;   ISCC /DSourceDir=<pasta portátil> /DOutputDir=<saída> /DOutputName=<nome sem .exe> draw_setup.iss
;
; Instala só para o usuário (%LOCALAPPDATA%\Programs\DRAW): não pede administrador, e o DRAW consegue
; gravar o draw.theme ao lado do executável, como na versão portátil.

#ifndef SourceDir
  #error Informe a pasta portátil: /DSourceDir=...
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif
#ifndef OutputName
  #define OutputName "DRAW-Windows-x64-Setup"
#endif

; A versão vem do próprio DRAW.exe (e ele, do project() no CMakeLists.txt da raiz).
#define AppVersion GetStringFileInfo(AddBackslash(SourceDir) + "DRAW.exe", "ProductVersion")
#if AppVersion == ""
  #error DRAW.exe sem versão ou fora da pasta informada
#endif

[Setup]
; Nunca mudar o AppId: é por ele que uma versão nova instala por cima da anterior.
AppId={{6E0B7A52-3C1D-4F0E-9A57-D2A9B1C84E36}
AppName=DRAW
AppVersion={#AppVersion}
AppVerName=DRAW {#AppVersion}
AppPublisher=SrShadowy
AppPublisherURL=https://github.com/SrShadowy/DRAW
AppSupportURL=https://github.com/SrShadowy/DRAW/issues
AppUpdatesURL=https://github.com/SrShadowy/DRAW/releases/latest
VersionInfoVersion={#AppVersion}
PrivilegesRequired=lowest
DefaultDirName={autopf}\DRAW
DisableProgramGroupPage=yes
; O Qt 6 pede Windows 10 1809.
MinVersion=10.0.17763
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
ChangesAssociations=yes
; O idioma do Windows já responde: não pergunta.
ShowLanguageDialog=no
; O instalador nunca fecha o DRAW sozinho (pode haver desenho sem salvar): o [Code] pede para a pessoa.
CloseApplications=no
WizardStyle=modern
SetupIconFile=draw.ico
UninstallDisplayIcon={app}\DRAW.exe
UninstallDisplayName=DRAW
Compression=lzma2/max
SolidCompression=yes
OutputDir={#OutputDir}
OutputBaseFilename={#OutputName}

[Languages]
; O instalador segue o idioma do Windows; sem tradução para ele, vale o primeiro da lista.
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "ptbr"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[CustomMessages]
en.OpenDrawFiles=Open .draw files with DRAW
ptbr.OpenDrawFiles=Abrir arquivos .draw com o DRAW
en.DrawFileType=DRAW drawing
ptbr.DrawFileType=Desenho do DRAW
en.DrawIsOpen=DRAW is open. Save your drawing, close DRAW and click Retry.
ptbr.DrawIsOpen=O DRAW está aberto. Salve o desenho, feche o DRAW e clique em Repetir.

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "drawfiles"; Description: "{cm:OpenDrawFiles}"

[Files]
; ignoreversion: as DLLs do Qt de uma build podem ter número menor que as já instaladas, e as duas
; versões misturadas não abrem. O draw.theme é da pessoa: nem vai no pacote, nem é apagado ao desinstalar.
Source: "{#SourceDir}\*"; DestDir: "{app}"; Excludes: "draw.theme,draw.theme.*,smoke_*.txt"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\..\..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\DRAW"; Filename: "{app}\DRAW.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\DRAW"; Filename: "{app}\DRAW.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Registry]
Root: HKA; Subkey: "Software\Classes\.draw"; ValueType: string; ValueName: ""; ValueData: "DRAW.Document"; Flags: uninsdeletevalue uninsdeletekeyifempty; Tasks: drawfiles
Root: HKA; Subkey: "Software\Classes\.draw\OpenWithProgids"; ValueType: string; ValueName: "DRAW.Document"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty; Tasks: drawfiles
Root: HKA; Subkey: "Software\Classes\DRAW.Document"; ValueType: string; ValueName: ""; ValueData: "{cm:DrawFileType}"; Flags: uninsdeletekey; Tasks: drawfiles
Root: HKA; Subkey: "Software\Classes\DRAW.Document\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\DRAW.exe,0"; Tasks: drawfiles
Root: HKA; Subkey: "Software\Classes\DRAW.Document\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\DRAW.exe"" ""%1"""; Tasks: drawfiles

[Run]
Filename: "{app}\DRAW.exe"; Description: "{cm:LaunchProgram,DRAW}"; Flags: nowait postinstall skipifsilent

[Code]
// O Windows não deixa abrir para escrita o executável de um programa em uso.
function DrawIsOpen(): Boolean;
var
  Stream: TFileStream;
begin
  Result := False;
  if not FileExists(ExpandConstant('{app}\DRAW.exe')) then
    Exit;
  try
    Stream := TFileStream.Create(ExpandConstant('{app}\DRAW.exe'), fmOpenReadWrite or fmShareDenyNone);
    Stream.Free;
  except
    Result := True;
  end;
end;

// Falso se a pessoa desistiu (no modo silencioso, sem ninguém para responder, desiste sozinho).
function WaitUntilDrawIsClosed(): Boolean;
begin
  Result := True;
  while Result and DrawIsOpen() do
    Result := SuppressibleMsgBox(CustomMessage('DrawIsOpen'), mbError, MB_RETRYCANCEL, IDCANCEL) = IDRETRY;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if not WaitUntilDrawIsClosed() then
    Result := CustomMessage('DrawIsOpen');
end;

function InitializeUninstall(): Boolean;
begin
  Result := WaitUntilDrawIsClosed();
end;
