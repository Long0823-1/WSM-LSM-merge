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
;       /DIR="C:\Program Files\WSM"
;   No /TASKS list: /TASKS replaces the whole default task selection,
;   so naming only some tasks silently deselects the environment
;   setup steps (setupdeps/setupruntime). Use /MERGETASKS to adjust
;   the defaults instead: /MERGETASKS="!desktopicon" skips the
;   desktop shortcut (on by default, parity item 226),
;   /MERGETASKS="!setupruntime" skips one setup step, and
;   /WSMROOT="D:\WSM-data" chooses the data root (absolute path
;   only, outside the install folder; if repeated, the last wins).
;   Add /RESTARTEXITCODE=3010 to surface a setup reboot requirement
;   to deployment tooling despite /NORESTART.
; Silent uninstall: <install dir>\unins000.exe /VERYSILENT
; Uninstalling removes the program files, shortcuts, the PATH entry,
; and -- from every user profile, the original (pre-elevation)
; user's included, not only the possibly different administrator
; account's -- the AppData\Local\LSM\root.txt data-root pin and
; any WSMFirstRunSetup RunOnce resume entry the
; setup step wrote; it deliberately keeps the data root itself
; (VMs, runtime), WSL2, MSYS2, WebView2, and the VC++
; redistributable. Reinstalling re-pins the root (pass
; /WSMROOT=<dir> for a non-default root).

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
; Environment setup is NOT a [Run] entry: it runs from [Code]
; (CurStepChanged/ssPostInstall, RunFirstRunSetup) via
; ExecAsOriginalUser so its exit code reaches the installer
; (failure is shown explicitly, a reboot requirement becomes
; NeedsRestart) and its per-user state (data-root pin, RunOnce
; resume, desktop shortcut, MSYS2/runtime under the data root)
; lands in the original user's profile even when elevation used a
; different administrator account. Premise: the setup script
; self-elevates for the steps that need it (WHPX/WSL2 features,
; machine-wide installers); the installer must not run the whole
; setup as the elevating administrator. The Manager likewise
; launches as the original user, never as that administrator.
Filename: "{app}\bin\LsmManager.exe"; Description: "{cm:LaunchManager}"; WorkingDir: "{app}\bin"; Flags: nowait postinstall skipifsilent unchecked runasoriginaluser

[Code]
var
  WsmRootParam: String;
  WsmRootParamFound: Boolean;
  WsmRootParsed: Boolean;
  SetupNeedsRestart: Boolean;

{ Quote one command-line argument. A trailing backslash is doubled
  so it cannot escape the closing quote (the classic
  /WSMROOT="D:\WSM-data\" breakage, in reverse). }
function QuoteParamValue(const Value: String): String;
begin
  Result := '"' + Value;
  if (Length(Value) > 0) and (Copy(Value, Length(Value), 1) = '\') then
    Result := Result + '\';
  Result := Result + '"';
end;

{ Normalize a Windows path for validation/comparison: forward
  slashes become backslashes, '.' and '..' segments are resolved,
  and trailing backslashes are dropped (a drive root keeps its
  single backslash: 'D:\'). Case is preserved; callers compare
  with Uppercase. }
function NormalizeWindowsPath(const Path: String): String;
var
  S, Prefix, Rest, Body, Segment: String;
  I, P: Integer;
begin
  S := Path;
  for I := 1 to Length(S) do
    if S[I] = '/' then
      S := Copy(S, 1, I - 1) + '\' + Copy(S, I + 1, Length(S));
  Prefix := '';
  Rest := S;
  if (Length(S) >= 2) and (Copy(S, 2, 1) = ':') then
  begin
    Prefix := Copy(S, 1, 2);
    Rest := Copy(S, 3, Length(S));
  end
  else if Copy(S, 1, 2) = '\\' then
  begin
    { UNC: the prefix is \\server\share, kept whole. }
    Rest := Copy(S, 3, Length(S));
    P := Pos('\', Rest);
    if P > 0 then
    begin
      Prefix := '\\' + Copy(Rest, 1, P - 1);
      Rest := Copy(Rest, P + 1, Length(Rest));
      P := Pos('\', Rest);
      if P > 0 then
      begin
        Prefix := Prefix + '\' + Copy(Rest, 1, P - 1);
        Rest := Copy(Rest, P + 1, Length(Rest));
      end
      else
      begin
        Prefix := Prefix + '\' + Rest;
        Rest := '';
      end;
    end
    else
    begin
      Prefix := S;
      Rest := '';
    end;
  end;
  Body := '';
  while Rest <> '' do
  begin
    P := Pos('\', Rest);
    if P = 0 then
    begin
      Segment := Rest;
      Rest := '';
    end
    else
    begin
      Segment := Copy(Rest, 1, P - 1);
      Rest := Copy(Rest, P + 1, Length(Rest));
    end;
    if (Segment = '') or (Segment = '.') then
      Continue;
    if Segment = '..' then
    begin
      { Pop the last body segment, never above the prefix. }
      P := Length(Body);
      while (P > 0) and (Body[P] <> '\') do
        P := P - 1;
      if P > 0 then
        Body := Copy(Body, 1, P - 1)
      else
        Body := '';
      Continue;
    end;
    if Body <> '' then
      Body := Body + '\';
    Body := Body + Segment;
  end;
  if Body = '' then
  begin
    if (Length(Prefix) = 2) and (Copy(Prefix, 2, 1) = ':') then
      Result := Prefix + '\'
    else
      Result := Prefix;
  end
  else
    Result := Prefix + '\' + Body;
end;

{ Absolute means drive-absolute (D:\...) or UNC (\\server\share...).
  Relative, drive-relative (D:foo) and root-relative (\foo) forms
  are rejected: the data root must not depend on the installer's
  working directory or current drive. }
function IsAbsoluteWindowsPath(const Value: String): Boolean;
var
  Rest: String;
  P: Integer;
begin
  Result := False;
  if Pos('"', Value) > 0 then
    Exit;
  if (Length(Value) >= 3) and (Copy(Value, 2, 1) = ':') and
     ((Copy(Value, 3, 1) = '\') or (Copy(Value, 3, 1) = '/')) and
     (((Value[1] >= 'A') and (Value[1] <= 'Z')) or
      ((Value[1] >= 'a') and (Value[1] <= 'z'))) then
  begin
    Result := True;
    Exit;
  end;
  if Copy(Value, 1, 2) = '\\' then
  begin
    Rest := Copy(Value, 3, Length(Value));
    P := Pos('\', Rest);
    { Need a non-empty server and a non-empty share. }
    if (P > 1) and (Length(Rest) > P) then
      Result := True;
  end;
end;

{ Optional /WSMROOT=<dir> installer parameter (silent deployments).
  If repeated, only the last occurrence is used. A trailing quote
  left by command-line parsing of /WSMROOT="D:\WSM-data\" (the
  backslash escaped the closing quote) is stripped: a quote is
  never a valid path character. }
procedure ParseWsmRootParam;
var
  I: Integer;
  P, Value: String;
begin
  if WsmRootParsed then
    Exit;
  WsmRootParsed := True;
  WsmRootParam := '';
  WsmRootParamFound := False;
  for I := 1 to ParamCount do
  begin
    P := ParamStr(I);
    if CompareText(Copy(P, 1, 9), '/WSMROOT=') = 0 then
    begin
      Value := Copy(P, 10, Length(P));
      while (Length(Value) > 0) and
            (Copy(Value, Length(Value), 1) = '"') do
        Value := Copy(Value, 1, Length(Value) - 1);
      WsmRootParam := Value;
      WsmRootParamFound := True;
    end;
  end;
end;

{ Validate /WSMROOT before any file is copied. The data root must
  not be the install folder or inside it: uninstalling removes the
  install folder, and the data root (VMs, runtime) must survive. }
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Root, AppDir: String;
begin
  Result := '';
  ParseWsmRootParam;
  if not WsmRootParamFound then
    Exit;
  if WsmRootParam = '' then
  begin
    Result := '/WSMROOT= was given an empty value. Pass an absolute ' +
      'data-root path, for example /WSMROOT="D:\WSM-data", or omit it.';
    Exit;
  end;
  if not IsAbsoluteWindowsPath(WsmRootParam) then
  begin
    Result := '/WSMROOT="' + WsmRootParam + '" is not an absolute ' +
      'path. Relative, drive-relative and root-relative data roots ' +
      'are refused; pass a full path, for example ' +
      '/WSMROOT="D:\WSM-data".';
    Exit;
  end;
  Root := Uppercase(NormalizeWindowsPath(WsmRootParam));
  AppDir := Uppercase(NormalizeWindowsPath(WizardDirValue));
  if (Root = AppDir) or
     (Copy(Root, 1, Length(AppDir) + 1) = AppDir + '\') or
     ((Copy(AppDir, Length(AppDir), 1) = '\') and
      (Copy(Root, 1, Length(AppDir)) = AppDir)) then
    Result := '/WSMROOT="' + WsmRootParam + '" is the install ' +
      'folder or inside it (' + WizardDirValue + '). The data root ' +
      'must live outside the install folder so it survives ' +
      'uninstalling; choose another folder.';
end;

function GetSetupParams: String;
begin
  ParseWsmRootParam;
  Result := '-InstallDir ' + QuoteParamValue(ExpandConstant('{app}'));
  if not WizardIsTaskSelected('setupdeps') then
    Result := Result + ' -SkipDependencies -SkipWhpx';
  if not WizardIsTaskSelected('setupwsl') then
    Result := Result + ' -SkipWsl';
  if not WizardIsTaskSelected('setupruntime') then
    Result := Result + ' -SkipRuntime';
  if not WizardIsTaskSelected('desktopicon') then
    Result := Result + ' -SkipDesktopShortcut';
  if WsmRootParamFound then
    Result := Result + ' -WsmRoot ' +
      QuoteParamValue(NormalizeWindowsPath(WsmRootParam));
  if not WizardSilent then
    Result := Result + ' -PauseAtEnd';
end;

{ Run first-run setup as the original user and reflect its result
  in the installer. Setup exit codes (wsm-first-run-setup.ps1):
  0 = done, 1 = a required step failed, 2 = reboot required to
  finish (resume registered), 3 = a manual action is required.
  Premise: steps that need elevation self-elevate inside the setup
  script; running the whole setup as the elevating administrator
  would put the data-root pin, RunOnce resume and runtime in that
  administrator's profile instead of the installing user's.
  A failure is shown explicitly (message box, suppressed only by
  /SUPPRESSMSGBOXES, and always in the setup log) but does not roll
  back the program files: the summary/log land in the data root and
  the Start menu "WSM Setup" entry re-runs setup. }
procedure RunFirstRunSetup;
var
  ResultCode: Integer;
  ShowCmd: Integer;
begin
  if WizardSilent then
    ShowCmd := SW_HIDE
  else
    ShowCmd := SW_SHOW;
  WizardForm.StatusLabel.Caption := 'Setting up the WSM environment...';
  Log('Running first-run setup as the original user: ' +
    GetSetupParams);
  if not ExecAsOriginalUser(
       ExpandConstant('{sys}\WindowsPowerShell\v1.0\powershell.exe'),
       '-ExecutionPolicy Bypass -File ' +
         QuoteParamValue(ExpandConstant(
           '{app}\scripts\wsm-first-run-setup.ps1')) +
         ' ' + GetSetupParams,
       ExpandConstant('{app}'), ShowCmd, ewWaitUntilTerminated,
       ResultCode) then
  begin
    Log('First-run setup could not be started.');
    MsgBox('WSM environment setup could not be started. The ' +
      'program files are installed; run "WSM Setup" from the Start ' +
      'menu to finish setting up the environment.',
      mbError, MB_OK);
    Exit;
  end;
  Log('First-run setup exit code: ' + IntToStr(ResultCode));
  if ResultCode = 2 then
  begin
    SetupNeedsRestart := True;
    Log('First-run setup requires a reboot to finish; it ' +
      'registered itself to resume after sign-in.');
  end
  else if ResultCode = 3 then
    MsgBox('WSM environment setup needs a manual action to finish ' +
      '(setup exit code 3). See the summary in the data root ' +
      '(setup-status.json), then run "WSM Setup" from the Start ' +
      'menu again.', mbInformation, MB_OK)
  else if ResultCode <> 0 then
    MsgBox('WSM environment setup failed (setup exit code ' +
      IntToStr(ResultCode) + '). The program files are installed; ' +
      'the summary and transcript are in the data root ' +
      '(setup-status.json and logs). Fix the reported problem, ' +
      'then run "WSM Setup" from the Start menu to retry.',
      mbError, MB_OK);
end;

function NeedsRestart(): Boolean;
begin
  Result := SetupNeedsRestart;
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
var
  BinDir: String;
begin
  if CurStep <> ssPostInstall then
    Exit;
  if WizardIsTaskSelected('addtopath') then
  begin
    BinDir := ExpandConstant('{app}\bin');
    if Pos(';', BinDir) > 0 then
    begin
      { A ';' in the install path can never be one PATH entry:
        adding it would inject a bogus second entry. Skip and say
        so instead of corrupting the system PATH. }
      Log('Skipping system PATH entry: the install path contains ' +
        'a semicolon: ' + BinDir);
      MsgBox('The install path contains a semicolon, so the WSM ' +
        'command line tools were not added to the system PATH ' +
        '(a semicolon cannot appear in a PATH entry): ' + BinDir,
        mbInformation, MB_OK);
    end
    else
      EnvAddPath(BinDir);
  end;
  RunFirstRunSetup;
end;

{ Remove the per-user state first-run setup wrote -- the data-root
  pin (AppData\Local\LSM\root.txt) and any pending WSMFirstRunSetup
  RunOnce resume -- from the original user's profile, not the
  elevating administrator's. The uninstaller runs elevated and
  Inno Setup offers no run-as-original-user in uninstall (the flag
  and ExecAsOriginalUser are Setup-only), and when elevation used
  a different administrator account the localappdata constant and
  HKCU here would name that administrator's profile/hive, leaving
  the installing user's pin and resume entry behind (the resume
  would even re-run setup after uninstall). So enumerate the user
  profiles (ProfileList) and clean each real user profile: delete
  the pin file directly, and delete the RunOnce value from the
  loaded hive (HKU\<SID>) or, for a user who is not signed in, by
  loading NTUSER.DAT with reg.exe. Missing pin/value is not an
  error. }
procedure RemovePerUserSetupState;
var
  Names: TArrayOfString;
  I, ResultCode: Integer;
  Sid, Profile, Pin: String;
begin
  if not RegGetSubkeyNames(HKEY_LOCAL_MACHINE,
       'SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList',
       Names) then
  begin
    Log('Could not enumerate user profiles; falling back to the ' +
      'current profile for the data-root pin cleanup.');
    DeleteFile(ExpandConstant('{localappdata}\LSM\root.txt'));
    Exit;
  end;
  for I := 0 to GetArrayLength(Names) - 1 do
  begin
    Sid := Names[I];
    { Real local/domain users only; skip system/service profiles. }
    if Copy(Sid, 1, 9) <> 'S-1-5-21-' then
      Continue;
    if not RegQueryStringValue(HKEY_LOCAL_MACHINE,
         'SOFTWARE\Microsoft\Windows NT\CurrentVersion\' +
         'ProfileList\' + Sid, 'ProfileImagePath', Profile) then
      Continue;
    { ProfileImagePath may start with %SystemDrive% (or
      %SystemRoot%); expand those two, the only variables it uses. }
    if Copy(Uppercase(Profile), 1, 13) = '%SYSTEMDRIVE%' then
      Profile := GetEnv('SystemDrive') +
        Copy(Profile, 14, Length(Profile))
    else if Copy(Uppercase(Profile), 1, 12) = '%SYSTEMROOT%' then
      Profile := GetEnv('SystemRoot') +
        Copy(Profile, 13, Length(Profile));
    Pin := Profile + '\AppData\Local\LSM\root.txt';
    if FileExists(Pin) then
    begin
      if DeleteFile(Pin) then
        Log('Removed data-root pin: ' + Pin)
      else
        Log('Could not remove data-root pin: ' + Pin);
    end;
    { RunOnce in the loaded hive first (signed-in user). }
    if Exec(ExpandConstant('{sys}\reg.exe'),
         'delete "HKU\' + Sid + '\Software\Microsoft\Windows\' +
         'CurrentVersion\RunOnce" /v WSMFirstRunSetup /f',
         ExpandConstant('{sys}'), SW_HIDE, ewWaitUntilTerminated,
         ResultCode) and (ResultCode = 0) then
    begin
      Log('Removed WSMFirstRunSetup RunOnce entry for ' + Sid);
      Continue;
    end;
    { Not signed in (or no such value): load the hive file. }
    if not FileExists(Profile + '\NTUSER.DAT') then
      Continue;
    if Exec(ExpandConstant('{sys}\reg.exe'),
         'load HKU\WSMUninstallHive ' +
         QuoteParamValue(Profile + '\NTUSER.DAT'),
         ExpandConstant('{sys}'), SW_HIDE, ewWaitUntilTerminated,
         ResultCode) and (ResultCode = 0) then
    begin
      if Exec(ExpandConstant('{sys}\reg.exe'),
           'delete "HKU\WSMUninstallHive\Software\Microsoft\' +
           'Windows\CurrentVersion\RunOnce" ' +
           '/v WSMFirstRunSetup /f',
           ExpandConstant('{sys}'), SW_HIDE, ewWaitUntilTerminated,
           ResultCode) and (ResultCode = 0) then
        Log('Removed WSMFirstRunSetup RunOnce entry for ' + Sid +
          ' (loaded hive)');
      Exec(ExpandConstant('{sys}\reg.exe'),
        'unload HKU\WSMUninstallHive', ExpandConstant('{sys}'),
        SW_HIDE, ewWaitUntilTerminated, ResultCode);
    end;
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  BinDir: String;
begin
  if CurUninstallStep = usUninstall then
  begin
    BinDir := ExpandConstant('{app}\bin');
    { Never added when the path contains ';' (see CurStepChanged);
      removing by ';'-split entries could not match it anyway. }
    if Pos(';', BinDir) = 0 then
      EnvRemovePath(BinDir);
    { The first-run setup pins the data root in root.txt; leaving the
      pin behind made an uninstalled WSM still claim the root (and a
      later install silently reuse a stale pin), and a pending
      RunOnce resume would re-run setup after uninstall. Remove
      both from every user profile (the original user's included),
      keep the data root itself. }
    RemovePerUserSetupState;
  end;
  if (CurUninstallStep = usDone) and not UninstallSilent then
    MsgBox('WSM program files, the data-root pin ' +
      '(%LOCALAPPDATA%\LSM\root.txt), and any pending setup resume ' +
      'entry were removed. Your data root (VMs, the ' +
      'QEMU/reims-vgpu runtime, settings; %LOCALAPPDATA%\LSM by ' +
      'default), WSL2, MSYS2, WebView2, and the VC++ redistributable ' +
      'were kept. Delete the data root manually to remove them.',
      mbInformation, MB_OK);
end;
