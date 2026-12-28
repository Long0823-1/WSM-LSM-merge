; WSM (Windows Subsystem for macOS) installer -- Inno Setup 6.
;
; Build it with scripts\build-wsm-installer.ps1, which stages the
; payload and passes StageDir / AppVersion / OutputDir:
;   ISCC /DStageDir=<stage> /DAppVersion=<x.y.z> /DOutputDir=<out> wsm.iss
;
; The payload is the native exes (lsm/lsmd/LsmManager/lsmlaunch), the
; Manager UI (ui\), the setup/runtime scripts (scripts\), and the
; share\lsm\ guest/provisioning assets -- including the guest agent
; that WindowMode (rootless macOS app windows, the LSM implementation
; standard) depends on. The custom QEMU / reims-vgpu runtime is not
; bundled (build peak ~20 GB); the first-run setup step below clones
; the pinned upstream and builds it with scripts\build-wsm-runtime.ps1,
; and also handles WebView2 / VC++ / OpenSSH, the WHPX feature, and
; WSL2 (which may require a reboot; setup then resumes automatically).
;
; Silent install (verification / deployment):
;   WSM-Setup-<version>-x64.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART ^
;       /DIR="C:\Program Files\WSM" /TASKS="desktopicon,addtopath"
;   The desktop shortcut task is on by default (parity item 226);
;   add /MERGETASKS="!desktopicon" to skip it, /MERGETASKS="!setupruntime"
;   etc. to skip individual setup steps, and /WSMROOT="D:\WSM-data"
;   to choose the data root.
; Silent uninstall: <install dir>\unins000.exe /VERYSILENT
; Uninstalling removes the program files, shortcuts, the PATH entry,
; and the %LOCALAPPDATA%\LSM\root.txt data-root pin the setup step
; wrote; it deliberately keeps the data root itself (VMs, runtime),
; WSL2, MSYS2, WebView2, and the VC++ redistributable. Reinstalling
; re-pins the root (pass /WSMROOT=<dir> for a non-default root).

#ifndef StageDir
  #error StageDir is not defined; build via scripts\build-wsm-installer.ps1
#endif
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef OutputDir
  #define OutputDir "out"
#endif

#define AppName "WSM"
#define AppPublisher "Long0823-1"
#define AppURL "https://github.com/Long0823-1/WSM-LSM-merge"

[Setup]
AppId={{C0C81BD8-8FF1-43CB-88A7-113034267D84}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}
AppUpdatesURL={#AppURL}
DefaultDirName={autopf}\WSM
DefaultGroupName=WSM
DisableProgramGroupPage=yes
LicenseFile={#StageDir}\LICENSE
OutputDir={#OutputDir}
OutputBaseFilename=WSM-Setup-{#AppVersion}-x64
SetupIconFile={#StageDir}\assets\brand\lsm.ico
UninstallDisplayIcon={app}\bin\LsmManager.exe
UninstallDisplayName={#AppName} (Windows Subsystem for macOS)
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
; WSL2 / winget / WHPX feature work needs elevation and Windows 10
; 2004+; the data root stays per-user under %LOCALAPPDATA%\LSM.
PrivilegesRequired=admin
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
MinVersion=10.0.19041
CloseApplications=yes
RestartApplications=no
ChangesEnvironment=yes
; Code signing (parity item 37): scripts\build-wsm-installer.ps1 passes
; /DSignUninstaller=1 plus /Swsm-sign=<signtool command> when a signing
; certificate is configured, and Inno Setup then signs the embedded
; uninstaller during compilation. The payload executables and the
; final installer are signed by the build script itself. Without the
; define this script compiles exactly as before (unsigned).
#ifdef SignUninstaller
SignTool=wsm-sign
SignedUninstaller=yes
#endif

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "japanese"; MessagesFile: "compiler:Languages\Japanese.isl"

[CustomMessages]
english.SetupDepsTask=Install dependencies (WebView2 Runtime, VC++ redistributable, OpenSSH client, Windows Hypervisor Platform)
english.SetupWslTask=Optional: set up WSL2 with Ubuntu (not required for WSM; only for the legacy WSL2 fallback and Linux packaging scripts. May require a reboot; setup resumes automatically)
english.SetupRuntimeTask=Build the QEMU / reims-vgpu runtime (downloads sources, MSYS2 build; ~20 GB peak, 30 GB free required)
english.AddToPathTask=Add the WSM command line tools to the system PATH
english.DesktopIconTask=Create a desktop shortcut
english.LaunchManager=Launch WSM Manager
english.SetupShortcut=WSM Setup (environment setup)
english.CliShortcut=WSM Command Prompt
english.UninstallShortcut=Uninstall WSM
english.SetupPageTitle=Environment setup
english.SetupPageText=After copying the program files, WSM Setup prepares the environment natively on Windows (PowerShell): WebView2 / VC++ / OpenSSH dependencies, the Windows Hypervisor Platform feature (WHPX), and the custom QEMU / reims-vgpu runtime build (MSYS2; about 20 GB peak disk use). WSL2 is optional and off by default: WSM does not need it (only the legacy fallback and Linux packaging scripts use it).%n%nThe hypervisor feature (and optional WSL2) can require a reboot. If one is needed, setup registers itself to resume automatically after you sign in again, and the Start menu entry 'WSM Setup' can re-run it at any time. A fresh Ubuntu also needs one launch from the Start menu to create its user account.%n%nmacOS itself is not bundled; it is downloaded from Apple during VM setup. Your VMs and settings live in the data root (%LOCALAPPDATA%\LSM by default), separate from the install folder, and survive uninstalling.
japanese.SetupDepsTask=依存関係を導入する (WebView2 Runtime、VC++ 再頒布可能パッケージ、OpenSSH クライアント、Windows ハイパーバイザー プラットフォーム)
japanese.SetupWslTask=任意: WSL2 と Ubuntu をセットアップする (WSM 本体には不要。旧 WSL2 フォールバックと Linux 用スクリプト用。再起動が必要な場合あり)
japanese.SetupRuntimeTask=QEMU / reims-vgpu ランタイムをビルドする (ソース取得と MSYS2 ビルド。ピーク約20GB、空き30GB以上が必要)
japanese.AddToPathTask=WSM のコマンドラインツールをシステム PATH に追加する
japanese.DesktopIconTask=デスクトップにショートカットを作成する
japanese.LaunchManager=WSM Manager を起動する
japanese.SetupShortcut=WSM セットアップ (環境構築)
japanese.CliShortcut=WSM コマンドプロンプト
japanese.UninstallShortcut=WSM のアンインストール
japanese.SetupPageTitle=環境構築について
japanese.SetupPageText=プログラムのコピー後、WSM セットアップが Windows ネイティブ (PowerShell) で環境を構築します: WebView2 / VC++ / OpenSSH の依存関係、Windows ハイパーバイザー プラットフォーム (WHPX)、そしてカスタム QEMU / reims-vgpu ランタイムのビルド (MSYS2、ディスク使用ピーク約20GB)。WSL2 は任意で既定オフです。WSM 本体には不要です (旧フォールバックと Linux 用スクリプトのみ)。%n%nハイパーバイザー機能 (と任意の WSL2) は再起動が必要な場合があります。その場合は再起動・サインイン後に自動で再開するよう登録されます。スタートメニューの「WSM セットアップ」からいつでも再実行できます。新規の Ubuntu は、ユーザーアカウント作成のため一度だけスタートメニューから起動が必要です。%n%nmacOS 本体は同梱されません。VM セットアップ時に Apple からダウンロードされます。VM と設定はインストールフォルダとは別のデータルート (既定 %LOCALAPPDATA%\LSM) に置かれ、アンインストール後も残ります。

[Tasks]
Name: "setupdeps"; Description: "{cm:SetupDepsTask}"
Name: "setupwsl"; Description: "{cm:SetupWslTask}"; Flags: unchecked
Name: "setupruntime"; Description: "{cm:SetupRuntimeTask}"
Name: "addtopath"; Description: "{cm:AddToPathTask}"
Name: "desktopicon"; Description: "{cm:DesktopIconTask}"

[Files]
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{group}\WSM"; Filename: "{app}\bin\LsmManager.exe"; WorkingDir: "{app}\bin"; IconFilename: "{app}\assets\brand\lsm.ico"; Comment: "WSM (Windows Subsystem for macOS) Manager"
Name: "{group}\{cm:SetupShortcut}"; Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; Parameters: "-ExecutionPolicy Bypass -File ""{app}\scripts\wsm-first-run-setup.ps1"" -InstallDir ""{app}"" -PauseAtEnd"; WorkingDir: "{app}"; IconFilename: "{app}\assets\brand\lsm.ico"
Name: "{group}\{cm:CliShortcut}"; Filename: "{sys}\cmd.exe"; Parameters: "/K """"{app}\bin\lsm.exe"" help"""; WorkingDir: "{app}\bin"; IconFilename: "{app}\assets\brand\lsm.ico"
Name: "{group}\{cm:UninstallShortcut}"; Filename: "{uninstallexe}"; IconFilename: "{app}\assets\brand\lsm.ico"
Name: "{autodesktop}\WSM"; Filename: "{app}\bin\LsmManager.exe"; WorkingDir: "{app}\bin"; IconFilename: "{app}\assets\brand\lsm.ico"; Tasks: desktopicon

[Registry]
Root: HKLM; Subkey: "SOFTWARE\WSM"; ValueType: string; ValueName: "InstallDir"; ValueData: "{app}"; Flags: uninsdeletekey
Root: HKLM; Subkey: "SOFTWARE\WSM"; ValueType: string; ValueName: "Version"; ValueData: "{#AppVersion}"; Flags: uninsdeletekey

[Run]
; Environment setup always runs (it also pins the data root and runs
; the doctor probe); the task checkboxes select which steps it does.
; Its exit code never fails the install: the summary/log land in the
; data root and the Start menu "WSM Setup" entry re-runs it.
Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; Parameters: "-ExecutionPolicy Bypass -File ""{app}\scripts\wsm-first-run-setup.ps1"" {code:GetSetupParams}"; WorkingDir: "{app}"; StatusMsg: "Setting up the WSM environment..."; Flags: waituntilterminated
Filename: "{app}\bin\LsmManager.exe"; Description: "{cm:LaunchManager}"; WorkingDir: "{app}\bin"; Flags: nowait postinstall skipifsilent unchecked

[Code]
function GetSetupParams(Param: String): String;
var
  I: Integer;
  P: String;
begin
  Result := '-InstallDir "' + ExpandConstant('{app}') + '"';
  if not WizardIsTaskSelected('setupdeps') then
    Result := Result + ' -SkipDependencies -SkipWhpx';
  if not WizardIsTaskSelected('setupwsl') then
    Result := Result + ' -SkipWsl';
  if not WizardIsTaskSelected('setupruntime') then
    Result := Result + ' -SkipRuntime';
  if not WizardIsTaskSelected('desktopicon') then
    Result := Result + ' -SkipDesktopShortcut';
  { Optional /WSMROOT=<dir> installer parameter (silent deployments). }
  for I := 1 to ParamCount do
  begin
    P := ParamStr(I);
    if CompareText(Copy(P, 1, 9), '/WSMROOT=') = 0 then
      Result := Result + ' -WsmRoot "' + Copy(P, 10, Length(P)) + '"';
  end;
  if not WizardSilent then
    Result := Result + ' -PauseAtEnd';
end;

procedure InitializeWizard;
var
  Page: TOutputMsgWizardPage;
begin
  Page := CreateOutputMsgPage(wpSelectTasks,
    ExpandConstant('{cm:SetupPageTitle}'), '',
    ExpandConstant('{cm:SetupPageText}'));
end;

{ --- System PATH (addtopath task) ---------------------------------- }
const
  EnvironmentKey = 'SYSTEM\CurrentControlSet\Control\Session Manager\Environment';

function EnvPathContains(const Dir: String): Boolean;
var
  Path: String;
begin
  Result := False;
  if RegQueryStringValue(HKEY_LOCAL_MACHINE, EnvironmentKey, 'Path', Path) then
    Result := Pos(';' + Uppercase(Dir) + ';',
                  ';' + Uppercase(Path) + ';') > 0;
end;

procedure EnvAddPath(const Dir: String);
var
  Path: String;
begin
  if EnvPathContains(Dir) then
    Exit;
  if not RegQueryStringValue(HKEY_LOCAL_MACHINE, EnvironmentKey, 'Path', Path) then
    Path := '';
  if (Path <> '') and (Copy(Path, Length(Path), 1) <> ';') then
    Path := Path + ';';
  Path := Path + Dir;
  RegWriteExpandStringValue(HKEY_LOCAL_MACHINE, EnvironmentKey, 'Path', Path);
end;

procedure EnvRemovePath(const Dir: String);
var
  Path, NewPath, Entry: String;
  P: Integer;
begin
  if not RegQueryStringValue(HKEY_LOCAL_MACHINE, EnvironmentKey, 'Path', Path) then
    Exit;
  NewPath := '';
  while Path <> '' do
  begin
    P := Pos(';', Path);
    if P = 0 then
    begin
      Entry := Path;
      Path := '';
    end
    else
    begin
      Entry := Copy(Path, 1, P - 1);
      Path := Copy(Path, P + 1, Length(Path));
    end;
    if (Entry <> '') and (CompareText(Entry, Dir) <> 0) then
    begin
      if NewPath <> '' then
        NewPath := NewPath + ';';
      NewPath := NewPath + Entry;
    end;
  end;
  RegWriteExpandStringValue(HKEY_LOCAL_MACHINE, EnvironmentKey, 'Path', NewPath);
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssPostInstall) and WizardIsTaskSelected('addtopath') then
    EnvAddPath(ExpandConstant('{app}\bin'));
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
  begin
    EnvRemovePath(ExpandConstant('{app}\bin'));
    { The first-run setup pins the data root in root.txt; leaving the
      pin behind made an uninstalled WSM still claim the root (and a
      later install silently reuse a stale pin). Remove the pin, keep
      the data root itself. }
    DeleteFile(ExpandConstant('{localappdata}\LSM\root.txt'));
  end;
  if (CurUninstallStep = usDone) and not UninstallSilent then
    MsgBox('WSM program files and the data-root pin ' +
      '(%LOCALAPPDATA%\LSM\root.txt) were removed. Your data root (VMs, the ' +
      'QEMU/reims-vgpu runtime, settings; %LOCALAPPDATA%\LSM by ' +
      'default), WSL2, MSYS2, WebView2, and the VC++ redistributable ' +
      'were kept. Delete the data root manually to remove them.',
      mbInformation, MB_OK);
end;
