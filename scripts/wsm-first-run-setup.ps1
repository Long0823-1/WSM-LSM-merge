# WSM first-run environment setup (Windows).
#
# Run by the WSM installer after the payload is copied, and re-runnable
# at any time from the Start menu ("WSM Setup") or by hand:
#
#   powershell -ExecutionPolicy Bypass -File scripts\wsm-first-run-setup.ps1
#
# What it does, in order, each step detected first and skipped when
# already satisfied (so re-runs and the post-reboot resume are cheap):
#   1. Pins the WSM data root (%LOCALAPPDATA%\LSM\root.txt, only when
#      absent -- an existing root.txt is never overwritten without
#      -ForceRoot, and a differing -WsmRoot or WSM_ROOT/LSM_ROOT
#      keeps the existing pin instead of building into a root the
#      pin does not name). The data root holds runtime\reims-ctl (custom QEMU,
#      VMs); it is separate from the install folder.
#   2. Dependencies: Microsoft Edge WebView2 Runtime (Manager GUI),
#      Visual C++ 2015-2022 x64 redistributable (native exes),
#      OpenSSH client (guest-session / apps-sync; best effort).
#   3. Windows Hypervisor Platform feature (WHPX acceleration).
#   4. Optional WSL2 with a Linux distribution. WSM itself does not
#      need WSL2: host-side processing is Windows-native PowerShell
#      (agent-iso.ps1 included). WSL2 remains only as a legacy
#      fallback for pre-native installs and for running the Linux
#      packaging scripts, so the installer leaves this step off by
#      default (-SkipWsl). Enabling it can require a reboot; when it does,
#      this script registers a one-time resume (HKCU RunOnce) and exits
#      with code 2. A fresh Ubuntu still needs one interactive first
#      launch to create its user account; that is reported, not faked.
#   5. The custom reims-vgpu QEMU runtime: clones the upstream
#      steelbrain/reims-vgpu at the pinned reference from
#      THIRD_PARTY_NOTICES.md into <data root>\upstream\reims-vgpu
#      (an interrupted/older checkout is fetched to the pin) and
#      builds/places it with
#      the existing scripts\build-wsm-runtime.ps1 (MSYS2 CLANG64,
#      installed via winget where missing). Stock QEMU is not a
#      substitute: it has no reims-graphics-pci device. The runtime is
#      deliberately not bundled in the installer (build peak ~20 GB);
#      this step is where it is acquired and built.
#   6. Desktop shortcut "WSM" to the Manager (parity item 226), so
#      a first install is findable without hunting through the
#      install folder. The installer creates it by default too
#      (desktopicon task, on by default); this step covers direct /
#      source-tree setup runs and respects -SkipDesktopShortcut
#      (the installer passes it when the task is unchecked). An
#      existing shortcut to the same Manager (user or common
#      Desktop) is kept as-is, a foreign WSM.lnk is never overwritten
#      (WSM (2).lnk numbering, like `lsm desktop-shortcut`).
#   7. Runs `lsm doctor` as a read-only readiness probe (non-fatal).
#
# -CheckOnly / -DryRun change nothing: they only report what is
# present, missing, or would be installed. Exit codes: 0 = done (or
# check-only report), 1 = a required step failed, 2 = reboot required
# to finish (resume registered), 3 = a manual action is required
# (for example the Ubuntu first launch). A summary is written to
# <data root>\setup-status.json and a transcript to
# <data root>\logs\ (not in check-only mode).
#
# Parity item 237 (fresh-install audit C, setup/runtime): WHPX
# state is distinguished unknown vs disabled without elevation
# (WinHvPlatform.dll / HypervisorPresent / doctor fallbacks) and
# only the Windows-feature operation self-elevates, so per-user
# state (root.txt pin, shortcut, RunOnce) always lands in the
# invoking user's profile; the Store python stub is rejected;
# interrupted clones and stale-pin runtimes are recovered/rebuilt;
# capacity is checked per drive before cloning (existing bytes
# subtracted on resume, UNC roots refused, dry-run reports only);
# the resume command serializes every parameter; MSYS2 is
# discovered and passed to the build; external tools run with
# timeouts under a single-instance mutex; relative paths are
# absolutized; WebView2/VC++ have minimum versions; -Strict fails
# on every missing/action-required item.
#
# ASCII only on purpose: Windows PowerShell 5.1 misreads BOM-less
# UTF-8 scripts.
param(
    [string]$InstallDir = "",
    [string]$WsmRoot = "",
    [switch]$ForceRoot,
    [switch]$SkipDependencies,
    [switch]$SkipWebView2,
    [switch]$SkipVcRedist,
    [switch]$SkipOpenSsh,
    [switch]$SkipWhpx,
    [switch]$SkipWsl,
    [switch]$SkipRuntime,
    [switch]$SkipDesktopShortcut,
    [string]$WslDistro = "Ubuntu",
    [string]$ReimsRepo = "https://github.com/steelbrain/reims-vgpu",
    # Pinned reference from THIRD_PARTY_NOTICES.md.
    [string]$ReimsRef = "3731afd9b13416a24f74ec27a90b3913aef2dcc0",
    [switch]$CheckOnly,
    [switch]$DryRun,
    [switch]$Strict,
    [switch]$Resume,
    [switch]$PauseAtEnd
)
$ErrorActionPreference = "Continue"
$script:NoChange = [bool]($CheckOnly -or $DryRun)
$script:Results = @()
$script:RebootRequired = $false
$script:ActionRequired = $false
$script:Failed = $false
$script:RootWritable = $true
# Never let git block on a credential prompt in an unattended run.
$env:GIT_TERMINAL_PROMPT = "0"

# Write-Host, not Write-Output (parity item 245): log lines must
# never join a function's return value -- in
# build-wsm-runtime.ps1 that made the capacity verdict itself the
# log line and refused every runtime build. No Say/Add-Result line
# sits in a value-returning function here today; keep it that way
# by construction. The host stream still reaches the console, the
# transcript and a redirected child stdout.
function Say($m) { Write-Host "==> $m" }
function Add-Result($name, $status, $detail) {
    $script:Results += [pscustomobject]@{
        name = $name; status = $status; detail = [string]$detail
    }
    Write-Host ("    [{0}] {1}: {2}" -f $status, $name, $detail)
    # -Strict covers every item, not just the ones that remembered
    # to check it: any missing/action-required/failed result fails
    # the run. Skipped-by-request and reboot-required do not (the
    # reboot exit code 2 keeps its meaning under -Strict).
    if ($Strict -and $status -in @("missing", "action-required", "failed")) {
        $script:Failed = $true
    }
}
function Test-Admin {
    $id = [Security.Principal.WindowsIdentity]::GetCurrent()
    $p = New-Object Security.Principal.WindowsPrincipal($id)
    return $p.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}
function Refresh-Path {
    # Merge, never overwrite: entries this process already had
    # (installer-added PATH, a caller's additions) survive, and
    # machine/user entries a just-finished installer registered
    # are appended when not already present.
    $seen = @{}
    $merged = @()
    foreach ($source in @($env:Path,
            [Environment]::GetEnvironmentVariable("Path", "Machine"),
            [Environment]::GetEnvironmentVariable("Path", "User"))) {
        foreach ($entry in ($source -split ";")) {
            $e = $entry.Trim()
            if ($e -and -not $seen.ContainsKey($e.ToLowerInvariant())) {
                $seen[$e.ToLowerInvariant()] = $true
                $merged += $e
            }
        }
    }
    $env:Path = $merged -join ";"
}
function Invoke-WithTimeout($file, $arguments, $timeoutMs) {
    $outFile = [IO.Path]::GetTempFileName()
    $errFile = [IO.Path]::GetTempFileName()
    try {
        $proc = Start-Process -FilePath $file -ArgumentList $arguments `
            -NoNewWindow -PassThru `
            -RedirectStandardOutput $outFile -RedirectStandardError $errFile
        # Cache the process handle now: without this, Start-Process
        # -PassThru leaves ExitCode null after the child exits
        # (observed blank in CI even after WaitForExit()).
        $null = $proc.Handle
        if (-not $proc.WaitForExit($timeoutMs)) {
            try { $proc.Kill() } catch { }
            return @{ ExitCode = -1; Output = "timed out after $($timeoutMs / 1000)s" }
        }
        # With redirected output the timed wait can return before the
        # exit code is readable (observed blank in CI); the untimed
        # wait flushes the async readers and settles ExitCode.
        $proc.WaitForExit()
        $text = ""
        if (Test-Path $outFile) { $text += [IO.File]::ReadAllText($outFile) }
        if (Test-Path $errFile) { $text += [IO.File]::ReadAllText($errFile) }
        return @{ ExitCode = $proc.ExitCode; Output = $text }
    } catch {
        return @{ ExitCode = -1; Output = $_.Exception.Message }
    } finally {
        Remove-Item $outFile, $errFile -Force -ErrorAction SilentlyContinue
    }
}
function Get-Download($url, $dest) {
    [Net.ServicePointManager]::SecurityProtocol =
        [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
    Invoke-WebRequest -Uri $url -OutFile $dest -UseBasicParsing -TimeoutSec 900
}

function Invoke-ConsoleWithTimeout($file, $arguments, $timeoutMs) {
    # Like Invoke-WithTimeout but the child keeps this console, so
    # a multi-hour build still shows progress. Only the direct
    # child is killed on timeout.
    try {
        $proc = Start-Process -FilePath $file -ArgumentList $arguments `
            -NoNewWindow -PassThru
        $null = $proc.Handle
        if (-not $proc.WaitForExit($timeoutMs)) {
            try { $proc.Kill() } catch { }
            return -1
        }
        $proc.WaitForExit()
        return $proc.ExitCode
    } catch { return -1 }
}
function ConvertTo-QuotedArg($value) {
    return '"' + ([string]$value -replace '"', '\"') + '"'
}
function Invoke-WingetInstall($id) {
    # Returns the winget exit code, or -1 on timeout / no winget.
    $winget = Get-Command winget.exe -ErrorAction SilentlyContinue
    if (-not $winget) { return -1 }
    $r = Invoke-WithTimeout $winget.Source `
        "install --id $id -e --accept-source-agreements --accept-package-agreements --silent" `
        1800000
    Refresh-Path
    return $r.ExitCode
}
function ConvertTo-AbsolutePath($path) {
    if (-not $path) { return $path }
    if ([IO.Path]::IsPathRooted($path)) {
        return [IO.Path]::GetFullPath($path)
    }
    return [IO.Path]::GetFullPath((Join-Path (Get-Location).Path $path))
}
function Test-UncPath($path) {
    return $path -match '^\\\\'
}
function Test-VersionAtLeast($have, $minimum) {
    # $have may carry a leading v and extra suffixes; compare the
    # leading dotted-numeric part as a [version].
    if (-not $have) { return $false }
    if ([string]$have -notmatch '(\d+(?:\.\d+){1,3})') { return $false }
    try {
        return ([version]$Matches[1]) -ge ([version]$minimum)
    } catch { return $false }
}
function Get-FreeBytes($path) {
    try {
        $root = [IO.Path]::GetPathRoot([IO.Path]::GetFullPath($path))
        return (New-Object IO.DriveInfo($root)).AvailableFreeSpace
    } catch { return $null }
}
function Get-DirBytes($path) {
    if (-not (Test-Path $path)) { return [int64]0 }
    try {
        $sum = (Get-ChildItem $path -Recurse -File -Force `
            -ErrorAction SilentlyContinue |
            Measure-Object -Property Length -Sum).Sum
        if ($null -eq $sum) { return [int64]0 }
        return [int64]$sum
    } catch { return [int64]0 }
}
function Find-Msys2Dir {
    # An existing MSYS2 is not always C:\msys64 (winget --location,
    # scoop, chocolatey, a second drive). Discover it so setup can
    # pass -Msys2Dir to the build instead of reinstalling.
    $candidates = @()
    if ($env:MSYS2_DIR) { $candidates += $env:MSYS2_DIR }
    foreach ($key in "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*",
                     "HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*",
                     "HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*") {
        foreach ($app in (Get-ItemProperty $key -ErrorAction SilentlyContinue)) {
            if ($app.DisplayName -like "MSYS2*" -and $app.InstallLocation) {
                $candidates += $app.InstallLocation
            }
        }
    }
    $candidates += @("C:\msys64", "D:\msys64", "C:\tools\msys64",
        "$env:ProgramFiles\msys64",
        "$env:LOCALAPPDATA\Programs\msys64",
        "$env:USERPROFILE\scoop\apps\msys2\current")
    foreach ($cand in $candidates) {
        if ($cand -and (Test-Path (Join-Path $cand "usr\bin\bash.exe"))) {
            return $cand
        }
    }
    return $null
}
# Shared install-exe candidate list (parity item 235, audit B-D8):
# one list for the desktop shortcut, the doctor probe, and the
# WHPX doctor fallback below.
function Find-InstallExe($name) {
    foreach ($cand in (Join-Path $InstallDir "bin\$name"),
                      (Join-Path $InstallDir $name),
                      (Join-Path $InstallDir "build\windows\bin\Release\$name"),
                      (Join-Path $InstallDir "build\ci-windows\bin\Release\$name"),
                      (Join-Path $InstallDir "build\bin\Release\$name"),
                      (Join-Path $InstallDir "build\windows\bin\$name")) {
        if (Test-Path $cand) { return $cand }
    }
    return $null
}
function Invoke-ElevatedWindowsOperation($kind, $name) {
    # Self-elevate ONLY the machine-wide Windows-feature operation
    # (parity item 237): the rest of setup keeps running as the
    # invoking user, so the root.txt pin, desktop shortcut and
    # RunOnce resume never land in a different administrator's
    # profile. The elevated child reports through a result file.
    $stamp = [Guid]::NewGuid().ToString("N")
    $childScript = Join-Path $env:TEMP "wsm-elevated-$stamp.ps1"
    $resultFile = Join-Path $env:TEMP "wsm-elevated-$stamp.txt"
    $quotedName = "'" + ($name -replace "'", "''") + "'"
    $quotedResult = "'" + ($resultFile -replace "'", "''") + "'"
    if ($kind -eq "capability") {
        $op = "`$r = Add-WindowsCapability -Online -Name $quotedName -ErrorAction Stop; `$restart = `$r.RestartNeeded"
    } else {
        # Query first inside the elevated child: an unknown state
        # may turn out to be already enabled.
        $op = "`$f = Get-WindowsOptionalFeature -Online -FeatureName $quotedName -ErrorAction Stop; if (`$f.State -eq 'Enabled') { `$restart = `$false } else { `$r = Enable-WindowsOptionalFeature -Online -FeatureName $quotedName -All -NoRestart -ErrorAction Stop; `$restart = `$r.RestartNeeded }"
    }
    $child = "try { $op; [IO.File]::WriteAllText($quotedResult, `"ok restart=`$restart`") } catch { [IO.File]::WriteAllText($quotedResult, `"error `$(`$_.Exception.Message)`") }"
    [IO.File]::WriteAllText($childScript, $child)
    try {
        $proc = Start-Process powershell.exe -Verb RunAs -Wait -PassThru `
            -ArgumentList "-ExecutionPolicy Bypass -File `"$childScript`""
        if (Test-Path $resultFile) {
            $text = [IO.File]::ReadAllText($resultFile)
            if ($text -match '^ok restart=(True|False)') {
                return @{ Ok = $true; RestartNeeded = ($Matches[1] -eq "True"); Detail = "" }
            }
            return @{ Ok = $false; RestartNeeded = $false; Detail = $text }
        }
        return @{ Ok = $false; RestartNeeded = $false;
                  Detail = "elevated helper exited $($proc.ExitCode) without reporting" }
    } catch {
        # UAC declined / no administrator available.
        return @{ Ok = $false; RestartNeeded = $false; Detail = $_.Exception.Message }
    } finally {
        Remove-Item $childScript, $resultFile -Force -ErrorAction SilentlyContinue
    }
}
function Test-WritableDir($dir) {
    try {
        New-Item -ItemType Directory -Force -Path $dir -ErrorAction Stop | Out-Null
        $probe = Join-Path $dir (".wsm-write-probe-" + [Guid]::NewGuid().ToString("N"))
        [IO.File]::WriteAllText($probe, "probe")
        Remove-Item $probe -Force -ErrorAction Stop
        return $true
    } catch { return $false }
}

# Single-instance mutex (parity item 237): two setups racing the
# clone/build/pin corrupt each other's state. Check-only runs are
# read-only and never block.
if (-not $script:NoChange) {
    $mutexName = "Local\WSMFirstRunSetup-" +
        ($env:USERNAME -replace '[^A-Za-z0-9_.-]', '_')
    $script:SetupMutex = New-Object Threading.Mutex($false, $mutexName)
    $acquired = $false
    try { $acquired = $script:SetupMutex.WaitOne(0) }
    catch [Threading.AbandonedMutexException] { $acquired = $true }
    if (-not $acquired) {
        Say "another WSM Setup is already running for this user; wait for it to finish, then re-run"
        exit 3
    }
}

# --- Resolve install dir and data root -------------------------------
if ($InstallDir -eq "") {
    # Installed layout: <install>\scripts\this script. Source layout:
    # <repo>\scripts\this script. Either way the parent is the tree root.
    $InstallDir = Split-Path $PSScriptRoot -Parent
}
# Compatibility folder; C:\LSM when LOCALAPPDATA is unset, matching
# the daemon/CLI fallback (lsm/root_resolution.hpp).
$rootTxtDir = if ($env:LOCALAPPDATA) {
    Join-Path $env:LOCALAPPDATA "LSM"
} else { "C:\LSM" }
$rootTxt = Join-Path $rootTxtDir "root.txt"
$existingRoot = ""
if (Test-Path $rootTxt) {
    # First line only, trailing CR/space stripped: the same parse
    # the daemon/CLI use (parse_recorded_root), not a whole-file
    # trim that would fold extra lines into the path.
    $existingRoot = (([IO.File]::ReadAllText($rootTxt) -split "`n")[0] `
        -replace '[ \r]+$', '')
}
# Parity item 54: setup pins root.txt and builds the runtime into
# the data root, so its choice must be the root later launches
# resolve to. A differing -WsmRoot already kept the existing pin
# unless -ForceRoot, but a differing WSM_ROOT/LSM_ROOT in this
# process silently won for the setup run only, building the
# runtime into the env root while root.txt still pinned the old
# root. Env is treated like -WsmRoot: a differing candidate keeps
# the pin unless -ForceRoot (then it wins and is re-pinned with a
# backup below). Comparison ignores case and trailing separators.
function Test-SameRoot($a, $b) {
    $na = $a.TrimEnd('\', '/'); $nb = $b.TrimEnd('\', '/')
    if ($na.Length -le 3) { $na = $a }
    if ($nb.Length -le 3) { $nb = $b }
    return $na -ieq $nb
}
$candidateRoot = ""; $candidateSource = ""
if ($WsmRoot -ne "") {
    $candidateRoot = $WsmRoot; $candidateSource = "-WsmRoot"
} elseif ($env:WSM_ROOT) {
    $candidateRoot = $env:WSM_ROOT; $candidateSource = "%WSM_ROOT%"
} elseif ($env:LSM_ROOT) {
    $candidateRoot = $env:LSM_ROOT
    $candidateSource = "%LSM_ROOT% (compatibility)"
}
$rootSource = ""
if ($candidateRoot -ne "") {
    if ($existingRoot -ne "" -and -not $ForceRoot -and
        -not (Test-SameRoot $candidateRoot $existingRoot)) {
        Say "root.txt already pins the data root to $existingRoot; keeping it (pass -ForceRoot to move it)"
        $WsmRoot = $existingRoot
        $rootSource = "root.txt (existing, kept)"
    } else {
        $WsmRoot = $candidateRoot; $rootSource = $candidateSource
    }
} elseif ($existingRoot -ne "") {
    $WsmRoot = $existingRoot; $rootSource = "root.txt (existing)"
} else {
    $WsmRoot = $rootTxtDir; $rootSource = "default"
}
# Relative paths are absolutized before anything is pinned or
# built (parity item 237): a relative pin would resolve against
# whatever directory a later launch happens to start in.
$InstallDir = ConvertTo-AbsolutePath $InstallDir
$WsmRoot = ConvertTo-AbsolutePath $WsmRoot
Say "WSM install dir: $InstallDir"
Say "WSM data root:   $WsmRoot ($rootSource)"
if ((Test-UncPath $WsmRoot) -or (Test-UncPath $InstallDir)) {
    # UNC roots break the build (MSYS2/cygpath, QEMU paths) and
    # capacity accounting; refuse up front instead of mid-build.
    Add-Result "data-root" "failed" "UNC paths are not supported for the WSM data root or install dir ($WsmRoot / $InstallDir); use a local drive path, then re-run WSM Setup"
    exit 1
}
if ($script:NoChange) { Say "check-only/dry-run: nothing will be changed" }

# Per-user context (parity item 237): root.txt, the desktop
# shortcut and the RunOnce resume are per-user. Running the whole
# setup as a different administrator pins them into that admin's
# profile, where the user who launches WSM never sees them; only
# the Windows-feature operations self-elevate (above). Refuse a
# data root inside another user's profile, and verify this user
# can actually write the pin folder and the data root before
# pinning anything.
$isAdmin = Test-Admin
Add-Result "user-context" "reported" "user $env:USERNAME (administrator: $isAdmin), LOCALAPPDATA $env:LOCALAPPDATA"
if ($WsmRoot -match '^[A-Za-z]:\\Users\\([^\\]+)\\' -and
    $Matches[1] -ine $env:USERNAME -and
    $Matches[1] -notin @("Public", "Default", "Default User")) {
    Add-Result "data-root" "failed" "data root $WsmRoot is inside $($Matches[1])'s profile but setup runs as $env:USERNAME; per-user state (root.txt pin, shortcut, resume) would land in the wrong profile. Re-run WSM Setup as the user who will use WSM (feature enabling self-elevates when needed)"
    $script:RootWritable = $false
    $script:Failed = $true
}
$transcriptStarted = $false
if (-not $script:NoChange) {
    $stamp = Get-Date -Format "yyyyMMdd-HHmmss"
    if ($script:RootWritable -and
        (-not (Test-WritableDir $rootTxtDir) -or -not (Test-WritableDir $WsmRoot))) {
        Add-Result "data-root" "failed" "user $env:USERNAME cannot write $rootTxtDir and/or $WsmRoot; not pinning. If setup was started as a different administrator, re-run it as the user who will use WSM"
        $script:RootWritable = $false
        $script:Failed = $true
    }
    if ($script:RootWritable) {
        New-Item -ItemType Directory -Force -Path $WsmRoot, (Join-Path $WsmRoot "logs") | Out-Null
        try {
            Start-Transcript -Path (Join-Path $WsmRoot "logs\wsm-setup-$stamp.log") | Out-Null
            $transcriptStarted = $true
        } catch { }
        # Pin the data root so the exes do not fall back to treating the
        # install folder as the data root (see paths.hpp resolution order).
        # A pin failure is a failed step, never a silent continue:
        # building into an unpinned root strands the runtime.
        if ($existingRoot -eq "" -or $ForceRoot) {
            try {
                New-Item -ItemType Directory -Force -Path $rootTxtDir -ErrorAction Stop | Out-Null
                if ($ForceRoot -and $existingRoot -ne "" -and $existingRoot -ne $WsmRoot) {
                    Copy-Item $rootTxt "$rootTxt.bak-$stamp" -Force -ErrorAction Stop
                }
                [IO.File]::WriteAllText($rootTxt, $WsmRoot + "`r`n")
                $readBack = (([IO.File]::ReadAllText($rootTxt) -split "`n")[0] -replace '[ \r]+$', '')
                if (-not (Test-SameRoot $readBack $WsmRoot)) {
                    throw "root.txt read-back is '$readBack', expected '$WsmRoot'"
                }
                Say "pinned data root in $rootTxt"
            } catch {
                Add-Result "data-root" "failed" "could not pin the data root in $rootTxt ($($_.Exception.Message)); not building into an unpinned root"
                $script:RootWritable = $false
                $script:Failed = $true
            }
        }
    }
}
if ($script:RootWritable) {
    Add-Result "data-root" $(if ($script:NoChange) { "reported" } else { "present" }) "$WsmRoot ($rootSource)"
}
# winget preflight (parity item 237): name its absence up front;
# the steps that need it (Git, MSYS2, Python, Tesseract) then
# report action-required individually instead of failing mid-build.
if (Get-Command winget.exe -ErrorAction SilentlyContinue) {
    Add-Result "winget" "present" (Get-Command winget.exe).Source
} else {
    Add-Result "winget" "reported" "winget is unavailable; anything setup would install with it (Git, MSYS2, Python, Tesseract) must be installed manually -- affected steps say so below"
}

# --- Dependencies ------------------------------------------------------
# Minimum versions (parity item 237): an ancient WebView2/VC++
# counts as missing and is upgraded, not reported present.
$script:WebView2MinVersion = "120.0.0.0"
$script:VcRedistMinVersion = "14.40.0.0"
function Test-WebView2 {
    $guid = "{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}"
    foreach ($hive in "HKLM:\SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients\$guid",
                      "HKLM:\SOFTWARE\Microsoft\EdgeUpdate\Clients\$guid",
                      "HKCU:\SOFTWARE\Microsoft\EdgeUpdate\Clients\$guid") {
        $pv = (Get-ItemProperty $hive -ErrorAction SilentlyContinue).pv
        if ($pv -and $pv -ne "0.0.0.0") { return $pv }
    }
    $exe = Get-ChildItem "${env:ProgramFiles(x86)}\Microsoft\EdgeWebView\Application\*\msedgewebview2.exe" `
        -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($exe) {
        $fv = $exe.VersionInfo.FileVersion
        if ($fv) { return $fv }
        return "installed (file present, version unknown)"
    }
    return $null
}
if ($SkipDependencies -or $SkipWebView2) {
    Add-Result "webview2" "skipped" "skipped by request; the Manager GUI needs the WebView2 Runtime"
} else {
    $v = Test-WebView2
    if ($v -and (Test-VersionAtLeast $v $script:WebView2MinVersion)) {
        Add-Result "webview2" "present" "Microsoft Edge WebView2 Runtime $v (minimum $script:WebView2MinVersion)"
    } elseif ($script:NoChange) {
        $found = if ($v) { "found $v, below minimum $script:WebView2MinVersion; " } else { "" }
        Add-Result "webview2" "missing" "${found}would download the Evergreen bootstrapper from Microsoft and install/upgrade it silently"
    } else {
        Say "installing Microsoft Edge WebView2 Runtime (Evergreen bootstrapper)"
        try {
            $boot = Join-Path $env:TEMP "MicrosoftEdgeWebview2Setup.exe"
            Get-Download "https://go.microsoft.com/fwlink/p/?LinkId=2124703" $boot
            $r = Invoke-WithTimeout $boot "/silent /install" 600000
            $v = Test-WebView2
            if ($v -and (Test-VersionAtLeast $v $script:WebView2MinVersion)) {
                Add-Result "webview2" "installed" "Microsoft Edge WebView2 Runtime $v (minimum $script:WebView2MinVersion)"
            } else {
                Add-Result "webview2" "failed" "bootstrapper exit $($r.ExitCode), runtime now '$v' (minimum $script:WebView2MinVersion); install it from https://developer.microsoft.com/microsoft-edge/webview2/ and re-run WSM Setup"
                $script:Failed = $true
            }
        } catch {
            Add-Result "webview2" "failed" $_.Exception.Message
            $script:Failed = $true
        }
    }
}

function Test-VcRedist {
    $key = "HKLM:\SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64"
    $p = Get-ItemProperty $key -ErrorAction SilentlyContinue
    if ($p -and $p.Installed -eq 1) { return $p.Version }
    return $null
}
if ($SkipDependencies -or $SkipVcRedist) {
    Add-Result "vc-redist" "skipped" "skipped by request; lsm/lsmd/LsmManager need the VC++ 2015-2022 x64 runtime"
} else {
    $v = Test-VcRedist
    if ($v -and (Test-VersionAtLeast $v $script:VcRedistMinVersion)) {
        Add-Result "vc-redist" "present" "Visual C++ 2015-2022 x64 redistributable $v (minimum $script:VcRedistMinVersion)"
    } elseif ($script:NoChange) {
        $found = if ($v) { "found $v, below minimum $script:VcRedistMinVersion; " } else { "" }
        Add-Result "vc-redist" "missing" "${found}would download vc_redist.x64.exe from Microsoft (aka.ms) and install/upgrade it quietly"
    } else {
        Say "installing Visual C++ 2015-2022 x64 redistributable"
        try {
            $exe = Join-Path $env:TEMP "vc_redist.x64.exe"
            Get-Download "https://aka.ms/vs/17/release/vc_redist.x64.exe" $exe
            $r = Invoke-WithTimeout $exe "/install /quiet /norestart" 600000
            if ($r.ExitCode -eq 3010) { $script:RebootRequired = $true }
            $v = Test-VcRedist
            if ($v -and (Test-VersionAtLeast $v $script:VcRedistMinVersion)) {
                Add-Result "vc-redist" "installed" "Visual C++ 2015-2022 x64 redistributable $v (minimum $script:VcRedistMinVersion)"
            } else {
                Add-Result "vc-redist" "failed" "installer exit $($r.ExitCode), runtime now '$v' (minimum $script:VcRedistMinVersion)"
                $script:Failed = $true
            }
        } catch {
            Add-Result "vc-redist" "failed" $_.Exception.Message
            $script:Failed = $true
        }
    }
}

if ($SkipDependencies -or $SkipOpenSsh) {
    Add-Result "openssh-client" "skipped" "skipped by request (needed for guest-session / apps-sync over SSH)"
} elseif (Get-Command ssh.exe -ErrorAction SilentlyContinue) {
    Add-Result "openssh-client" "present" (Get-Command ssh.exe).Source
} elseif ($script:NoChange) {
    Add-Result "openssh-client" "missing" "would add the OpenSSH.Client Windows capability (best effort)"
} else {
    Say "adding the OpenSSH client Windows capability (best effort)"
    if (Test-Admin) {
        try {
            $cap = Add-WindowsCapability -Online -Name "OpenSSH.Client~~~~0.0.1.0" -ErrorAction Stop
            $opOk = $true; $opDetail = "capability state $($cap.State)"
        } catch { $opOk = $false; $opDetail = $_.Exception.Message }
    } else {
        # Only the capability operation elevates; setup itself
        # stays as this user (parity item 237).
        Say "elevating only the OpenSSH capability operation (UAC prompt)"
        $elev = Invoke-ElevatedWindowsOperation "capability" "OpenSSH.Client~~~~0.0.1.0"
        $opOk = $elev.Ok; $opDetail = $elev.Detail
    }
    Refresh-Path
    if ($opOk -and (Get-Command ssh.exe -ErrorAction SilentlyContinue)) {
        Add-Result "openssh-client" "installed" (Get-Command ssh.exe).Source
    } elseif ($opOk) {
        Add-Result "openssh-client" "action-required" "$opDetail; ssh.exe not on PATH yet (sign out/in or add the OpenSSH Client optional feature)"
        $script:ActionRequired = $true
    } else {
        Add-Result "openssh-client" "action-required" "could not add OpenSSH.Client ($opDetail); add the OpenSSH Client optional feature yourself -- guest-session/apps-sync need ssh.exe, everything else works without it"
        $script:ActionRequired = $true
    }
}

# --- Golden Gate tools: python + tesseract (parity item 235, audit B-D6) --
# The Golden Gate assembly driver is Python and OCRs the Recovery
# screen with tesseract; setup never supplied either, so a clean PC
# only learned about them from goldengate-install.ps1's missing
# list. Install via winget when missing (MSYS2 copies are accepted
# by goldengate-install.ps1's candidate search); failure is
# action-required, not fatal -- Tahoe does not need them.
function Test-RealTool($path, $kind) {
    # The Microsoft Store python stub lives under WindowsApps and
    # Get-Command finds it on a clean PC, but running it only
    # opens the Store; it must never count as python (parity item
    # 237). Every candidate is verified by actually running
    # --version and matching the expected banner.
    if (-not $path -or -not (Test-Path $path)) { return $false }
    if ($path -match '\\WindowsApps\\') { return $false }
    $r = Invoke-WithTimeout $path "--version" 20000
    if ($kind -eq "python") { return ($r.Output -match 'Python 3\.') }
    return ($r.Output -match '(?i)tesseract')
}
function Find-GgTool($names, $extraCandidates, $kind) {
    foreach ($n in $names) {
        foreach ($c in @(Get-Command $n -All -ErrorAction SilentlyContinue)) {
            if (Test-RealTool $c.Source $kind) { return $c.Source }
        }
    }
    foreach ($cand in $extraCandidates) {
        if (Test-RealTool $cand $kind) { return $cand }
    }
    return $null
}
$ggPythonCandidates = @(
    "$env:LOCALAPPDATA\Programs\Python\Python312\python.exe",
    "C:\msys64\mingw64\bin\python.exe",
    "C:\msys64\ucrt64\bin\python.exe",
    "C:\msys64\clang64\bin\python.exe",
    "C:\msys64\usr\bin\python3.exe")
$ggTesseractCandidates = @(
    "$env:ProgramFiles\Tesseract-OCR\tesseract.exe",
    "${env:ProgramFiles(x86)}\Tesseract-OCR\tesseract.exe",
    "C:\msys64\mingw64\bin\tesseract.exe",
    "C:\msys64\ucrt64\bin\tesseract.exe",
    "C:\msys64\clang64\bin\tesseract.exe")
foreach ($tool in @(
        @{ Name = "goldengate-python"; Kind = "python"; Exes = @("python.exe", "py.exe");
           Candidates = $ggPythonCandidates;
           WingetId = "Python.Python.3.12";
           Why = "runs the Golden Gate boot driver" },
        @{ Name = "goldengate-tesseract"; Kind = "tesseract"; Exes = @("tesseract.exe");
           Candidates = $ggTesseractCandidates;
           WingetId = "UB-Mannheim.TesseractOCR";
           Why = "OCRs the Golden Gate Recovery screen" })) {
    $found = Find-GgTool $tool.Exes $tool.Candidates $tool.Kind
    if ($found) {
        Add-Result $tool.Name "present" "$found (verified by --version; Store stub under WindowsApps never counts)"
    } elseif ($SkipDependencies) {
        Add-Result $tool.Name "skipped" "skipped by request (-SkipDependencies); Golden Gate assembly $($tool.Why) and needs it (winget install $($tool.WingetId))"
    } elseif ($script:NoChange) {
        Add-Result $tool.Name "missing" "would install with winget ($($tool.WingetId)); Golden Gate assembly $($tool.Why)"
    } elseif (-not (Get-Command winget.exe -ErrorAction SilentlyContinue)) {
        Add-Result $tool.Name "action-required" "not found and winget is unavailable; install $($tool.WingetId) yourself (Golden Gate assembly $($tool.Why)); Tahoe does not need it"
        $script:ActionRequired = $true
    } else {
        Say "installing $($tool.WingetId) with winget (Golden Gate assembly $($tool.Why))"
        $wingetCode = Invoke-WingetInstall $tool.WingetId
        $found = Find-GgTool $tool.Exes $tool.Candidates $tool.Kind
        if ($found) {
            Add-Result $tool.Name "installed" $found
        } else {
            Add-Result $tool.Name "action-required" "winget install $($tool.WingetId) (exit $wingetCode) did not leave a verified $($tool.Kind) findable; install it yourself (Golden Gate assembly $($tool.Why)); Tahoe does not need it"
            $script:ActionRequired = $true
        }
    }
}

# --- WHPX (Windows Hypervisor Platform) --------------------------------
# Get-WindowsOptionalFeature needs elevation, so a non-elevated
# run used to conflate "query failed" with "feature disabled" and
# demand a full re-run as administrator (parity item 237). The
# state is now distinguished without elevation: the feature query
# when it works, else WinHvPlatform.dll presence (installed only
# with the feature), Win32_ComputerSystem.HypervisorPresent, and
# `lsm doctor`'s dll_present/hypervisor_present. Only enabling
# the feature self-elevates; setup itself stays as this user.
function Get-WhpxState {
    try {
        $feature = Get-WindowsOptionalFeature -Online `
            -FeatureName "HypervisorPlatform" -ErrorAction Stop
        if ($feature.State -eq "Enabled") {
            return @{ State = "enabled";
                      Detail = "Windows Hypervisor Platform feature is enabled" }
        }
        return @{ State = "disabled";
                  Detail = "HypervisorPlatform feature state: $($feature.State)" }
    } catch { $queryError = $_.Exception.Message }
    $dll = $null
    if ($env:SystemRoot) {
        $dll = Test-Path (Join-Path $env:SystemRoot "System32\WinHvPlatform.dll")
    }
    $hv = $null
    try {
        $hv = (Get-CimInstance Win32_ComputerSystem -ErrorAction Stop).HypervisorPresent
    } catch { }
    $lsmExeForWhpx = Find-InstallExe "lsm.exe"
    if ($lsmExeForWhpx) {
        $doctor = Invoke-WithTimeout $lsmExeForWhpx "doctor" 60000
        if ($doctor.Output -match '"dll_present":\s*(true|false)') {
            $dll = ($Matches[1] -eq "true")
        }
        if ($doctor.Output -match '"hypervisor_present":\s*(true|false)') {
            $hv = ($Matches[1] -eq "true")
        }
    }
    if ($dll -and $hv -eq $true) {
        return @{ State = "enabled";
                  Detail = "WinHvPlatform.dll present and HypervisorPresent=true (feature query needs elevation: $queryError)" }
    }
    if ($dll) {
        return @{ State = "enabled-not-presenting";
                  Detail = "WinHvPlatform.dll present (feature enabled) but HypervisorPresent is not true: firmware virtualization (VT-x/AMD-V) is off, or a reboot is still pending" }
    }
    if ($dll -eq $false) {
        return @{ State = "disabled";
                  Detail = "WinHvPlatform.dll absent, so the HypervisorPlatform feature is not enabled (feature query needs elevation: $queryError)" }
    }
    return @{ State = "unknown";
              Detail = "could not determine the HypervisorPlatform state without elevation ($queryError) and the dll/HypervisorPresent/doctor fallbacks were inconclusive" }
}
if ($SkipWhpx) {
    Add-Result "whpx" "skipped" "skipped by request; QEMU acceleration needs the Windows Hypervisor Platform feature"
} else {
    $whpx = Get-WhpxState
    if ($whpx.State -eq "enabled") {
        Add-Result "whpx" "present" $whpx.Detail
    } elseif ($whpx.State -eq "enabled-not-presenting") {
        Add-Result "whpx" "action-required" "$($whpx.Detail); enable virtualization in firmware / reboot, then re-run WSM Setup ('lsm doctor' reports the partition probe)"
        $script:ActionRequired = $true
    } elseif ($script:NoChange) {
        $verb = if ($whpx.State -eq "unknown") {
            "state unknown without elevation; would verify and enable HypervisorPlatform via an elevated helper (reboot may be required)"
        } else {
            "would enable HypervisorPlatform (reboot may be required)"
        }
        Add-Result "whpx" "missing" "$($whpx.Detail); $verb"
    } else {
        Say "enabling the Windows Hypervisor Platform feature (WHPX): $($whpx.Detail)"
        if (Test-Admin) {
            try {
                $r = Enable-WindowsOptionalFeature -Online -FeatureName "HypervisorPlatform" -All -NoRestart -ErrorAction Stop
                $opOk = $true; $restart = [bool]$r.RestartNeeded; $opDetail = ""
            } catch { $opOk = $false; $restart = $false; $opDetail = $_.Exception.Message }
        } else {
            Say "elevating only the HypervisorPlatform feature operation (UAC prompt); setup itself stays as $env:USERNAME"
            $elev = Invoke-ElevatedWindowsOperation "feature" "HypervisorPlatform"
            $opOk = $elev.Ok; $restart = $elev.RestartNeeded; $opDetail = $elev.Detail
        }
        if ($opOk) {
            if ($restart) { $script:RebootRequired = $true }
            Add-Result "whpx" $(if ($restart) { "reboot-required" } else { "installed" }) `
                "HypervisorPlatform enabled; restart needed: $restart. Firmware virtualization (VT-x/AMD-V) must also be on; 'lsm doctor' reports the partition probe"
        } else {
            Add-Result "whpx" "action-required" "could not enable HypervisorPlatform ($opDetail); enable 'Windows Hypervisor Platform' in Windows features, reboot, then re-run WSM Setup"
            $script:ActionRequired = $true
        }
    }
}

# --- WSL2 ---------------------------------------------------------------
function Get-WslDistros {
    $wsl = Get-Command wsl.exe -ErrorAction SilentlyContinue
    if (-not $wsl) { return $null }
    $env:WSL_UTF8 = "1"
    $r = Invoke-WithTimeout $wsl.Source "--list --quiet" 60000
    # The comma operator keeps the array intact: a bare
    # `return $names` unrolls a one-distro list to a string (so
    # .Count became its length and [0] its first character) and
    # an empty list to $null (parity item 237).
    if ($r.ExitCode -ne 0) { return ,@() }
    $names = @()
    foreach ($line in ($r.Output -split "`r?`n")) {
        $name = ($line -replace "`0", "").Trim()
        if ($name) { $names += $name }
    }
    return ,$names
}
if ($SkipWsl) {
    Add-Result "wsl2" "skipped" "optional and skipped: WSM host processing is Windows-native (agent-iso.ps1); WSL2 is only a legacy fallback / Linux-script convenience"
} else {
    $distros = Get-WslDistros
    if ($null -eq $distros) {
        if ($script:NoChange) {
            Add-Result "wsl2" "missing" "wsl.exe not found; would run 'wsl --install -d $WslDistro' (reboot likely required)"
        } else {
            Add-Result "wsl2" "action-required" "wsl.exe not found (Windows 10 2004+ / Windows 11 required); update Windows, then re-run WSM Setup"
            $script:ActionRequired = $true
        }
    } elseif ($distros.Count -gt 0) {
        $name = if ($distros -contains $WslDistro) { $WslDistro } else { $distros[0] }
        if ($script:NoChange) {
            Add-Result "wsl2" "present" "distributions: $($distros -join ', ') (first-launch initialization not probed in check-only mode)"
        } else {
            $r = Invoke-WithTimeout "wsl.exe" "-d $name --exec /bin/true" 120000
            if ($r.ExitCode -eq 0) {
                Add-Result "wsl2" "present" "distribution '$name' runs (all: $($distros -join ', '))"
            } else {
                Add-Result "wsl2" "action-required" "distribution '$name' exists but does not run yet; launch it once from the Start menu to finish first-run setup (create its user account), then re-run WSM Setup"
                $script:ActionRequired = $true
            }
        }
    } elseif ($script:NoChange) {
        Add-Result "wsl2" "missing" "no distribution installed; would run 'wsl --install -d $WslDistro --no-launch' (reboot may be required, then one interactive first launch)"
    } elseif (-not (Test-Admin)) {
        Add-Result "wsl2" "action-required" "no WSL2 distribution and setup is not elevated; run 'wsl --install -d $WslDistro' as administrator, reboot if asked, launch $WslDistro once, then re-run WSM Setup"
        $script:ActionRequired = $true
    } else {
        Say "installing WSL2 with $WslDistro via wsl.exe --install (this can require a reboot)"
        $env:WSL_UTF8 = "1"
        $wslExe = (Get-Command wsl.exe).Source
        $wr = Invoke-WithTimeout $wslExe "--install -d $WslDistro --no-launch" 1800000
        $out = $wr.Output; $code = $wr.ExitCode
        if ($code -ne 0) {
            # Older wsl.exe has no --no-launch; retry the plain form.
            Say "wsl --install --no-launch failed (exit $code); retrying without --no-launch"
            $wr = Invoke-WithTimeout $wslExe "--install -d $WslDistro" 1800000
            $out = $wr.Output; $code = $wr.ExitCode
        }
        Write-Output $out
        $distrosAfter = Get-WslDistros
        if ($code -eq 3010 -or $out -match "restart|reboot") {
            $script:RebootRequired = $true
            Add-Result "wsl2" "reboot-required" "WSL2 install asked for a restart; setup will resume automatically after reboot and sign-in"
        } elseif ($null -ne $distrosAfter -and $distrosAfter.Count -gt 0) {
            Add-Result "wsl2" "action-required" "$WslDistro installed; launch it once from the Start menu to create its user account, then re-run WSM Setup"
            $script:ActionRequired = $true
        } elseif ($code -eq 0) {
            $script:RebootRequired = $true
            Add-Result "wsl2" "reboot-required" "WSL2 features enabled but no distribution is visible yet; reboot, then setup resumes automatically"
        } else {
            Add-Result "wsl2" "failed" "wsl --install exit $code; run 'wsl --install -d $WslDistro' manually, reboot if asked, then re-run WSM Setup"
            $script:Failed = $true
        }
    }
}

# --- Custom QEMU / reims-vgpu runtime ------------------------------------
$qemuExe = Join-Path $WsmRoot "runtime\reims-ctl\qemu\current\bin\qemu-system-x86_64.exe"
$ctlExe = Join-Path $WsmRoot "cache\cargo\bin\reims-ctl.exe"
$installToml = Join-Path $WsmRoot "runtime\reims-ctl\install.toml"
$runtimePinMarker = Join-Path $WsmRoot "runtime\reims-ctl\wsm-runtime-pin.txt"
$checkout = Join-Path $WsmRoot "upstream\reims-vgpu"
function Test-RuntimePlaced {
    if (-not (Test-Path $qemuExe)) { return "qemu-system-x86_64.exe not placed at $qemuExe" }
    if (-not (Test-Path $ctlExe)) { return "reims-ctl.exe not placed at $ctlExe" }
    # Same set the daemon's fresh-install preflight requires
    # (missing_reims_runtime_assets): setup must not report the
    # runtime present/installed and then fail Stage 1 preflight.
    if (-not (Test-Path $installToml)) { return "runtime install record not placed at $installToml" }
    # Pin agreement (parity item 237): a runtime built from an
    # older reference is rebuilt, not kept forever. The marker is
    # written by build-wsm-runtime.ps1 (and re-stamped by setup
    # after a verified build); a commit recorded in install.toml
    # counts too. Neither present = unverifiable = rebuild once.
    $placedRef = ""
    if (Test-Path $runtimePinMarker) {
        $placedRef = ([IO.File]::ReadAllText($runtimePinMarker)).Trim()
    }
    if (-not $placedRef) {
        $toml = [IO.File]::ReadAllText($installToml)
        if ($toml -match '(?i)(?:commit|ref|revision)\s*=\s*"([0-9a-f]{40})"') {
            $placedRef = $Matches[1]
        }
    }
    if (-not $placedRef) {
        return "placed runtime records no source reference (no wsm-runtime-pin.txt marker, no commit in install.toml); rebuilding once to record the pinned reference $ReimsRef"
    }
    if ($placedRef -ine $ReimsRef) {
        return "placed runtime was built from $placedRef but the pinned reference is $ReimsRef; rebuilding"
    }
    # Probes run with a timeout and directly, never through
    # cmd /c (parity item 237): a wedged QEMU must not hang setup.
    $accel = (Invoke-WithTimeout $qemuExe "-accel help" 30000).Output
    # CRLF-tolerant anchor: QEMU prints CRLF and .NET $ anchors
    # before \n only, so ^whpx$ never matches "whpx\r" and a
    # placed runtime read as missing forever (parity item 251).
    if ($accel -notmatch "(?m)^whpx\r?$") { return "placed QEMU has no whpx accelerator" }
    $devices = (Invoke-WithTimeout $qemuExe "-device help" 30000).Output
    if ($devices -notmatch "reims-graphics-pci") {
        return "placed QEMU has no reims-graphics-pci device (stock QEMU?)"
    }
    return $null
}
function Get-BuildCapacityProblem($msys2Dir) {
    # Per-drive capacity, checked before cloning (parity item
    # 237): the ~20 GB build peak + reserve needs 30 GB on the
    # data-root drive, minus what a previous interrupted run
    # already placed there (resume does not re-demand the full
    # 30 GB); a missing MSYS2 adds 8 GB on its own drive, summed
    # when both share a drive. Returns $null when satisfied.
    $needs = @{}
    $rootDrive = [IO.Path]::GetPathRoot($WsmRoot)
    $existing = (Get-DirBytes (Join-Path $WsmRoot "runtime")) +
        (Get-DirBytes (Join-Path $WsmRoot "cache")) +
        (Get-DirBytes $checkout)
    $needs[$rootDrive] = [math]::Max([int64]0, [int64]30GB - $existing)
    if (-not (Test-Path (Join-Path $msys2Dir "usr\bin\bash.exe"))) {
        $msysDrive = [IO.Path]::GetPathRoot($msys2Dir)
        $prior = $needs[$msysDrive]
        if ($null -eq $prior) { $prior = [int64]0 }
        $needs[$msysDrive] = $prior + [int64]8GB
    }
    foreach ($drive in $needs.Keys) {
        $free = Get-FreeBytes $drive
        if ($null -eq $free) {
            return "could not determine free space on $drive"
        }
        if ($free -lt $needs[$drive]) {
            return ("insufficient free space on {0}: need {1:N1} GB more (30 GB build peak+reserve minus {2:N1} GB already placed, plus MSYS2 where missing), free {3:N1} GB" -f `
                $drive, ($needs[$drive] / 1GB), ($existing / 1GB), ($free / 1GB))
        }
    }
    return $null
}
if ($SkipRuntime) {
    Add-Result "qemu-runtime" "skipped" "skipped by request; build later with scripts\build-wsm-runtime.ps1 or re-run WSM Setup"
} else {
    $problem = Test-RuntimePlaced
    $msys2Dir = Find-Msys2Dir
    if (-not $msys2Dir) { $msys2Dir = "C:\msys64" }
    if (-not $problem) {
        Add-Result "qemu-runtime" "present" "custom QEMU with whpx + reims-graphics-pci at $qemuExe (built from pinned reference $ReimsRef)"
    } elseif ($script:NoChange) {
        # Dry-run/check-only reports capacity, never enforces it.
        $capacityProblem = Get-BuildCapacityProblem $msys2Dir
        if ($capacityProblem) {
            Add-Result "capacity" "missing" "$capacityProblem (reported only in check-only/dry-run)"
        } else {
            Add-Result "capacity" "present" "enough free space for the runtime build (per-drive, existing bytes subtracted; MSYS2 at $msys2Dir)"
        }
        Add-Result "qemu-runtime" "missing" "$problem; would clone $ReimsRepo at $ReimsRef (recovering an interrupted clone) and build via scripts\build-wsm-runtime.ps1 -Msys2Dir $msys2Dir (MSYS2 CLANG64; ~20 GB peak)"
    } else {
        Say "building the WSM runtime (reims-vgpu + custom QEMU): $problem"
        $buildScript = Join-Path $InstallDir "scripts\build-wsm-runtime.ps1"
        if (-not (Test-Path $buildScript)) {
            # Source-tree layout fallback.
            $buildScript = Join-Path $PSScriptRoot "build-wsm-runtime.ps1"
        }
        try {
            if (-not $script:RootWritable) {
                throw "data root is not writable by $env:USERNAME (see data-root above); not cloning or building"
            }
            # Capacity before any clone/build byte moves.
            $capacityProblem = Get-BuildCapacityProblem $msys2Dir
            if ($capacityProblem) {
                Add-Result "capacity" "failed" $capacityProblem
                throw $capacityProblem
            }
            Add-Result "capacity" "present" "enough free space for the runtime build (per-drive, existing bytes subtracted; MSYS2 at $msys2Dir)"
            # winget preflight, explicit before it is needed.
            $needGit = -not (Get-Command git.exe -ErrorAction SilentlyContinue)
            $needMsys2 = -not (Test-Path (Join-Path $msys2Dir "usr\bin\bash.exe"))
            if (($needGit -or $needMsys2) -and
                -not (Get-Command winget.exe -ErrorAction SilentlyContinue)) {
                $missingTools = @()
                if ($needGit) { $missingTools += "Git" }
                if ($needMsys2) { $missingTools += "MSYS2" }
                throw "winget is unavailable and $($missingTools -join ' and ') is missing; install $($missingTools -join ' and ') yourself, then re-run WSM Setup"
            }
            if ($needGit) {
                Say "installing Git with winget (Git.Git)"
                $gitWingetCode = Invoke-WingetInstall "Git.Git"
                if (-not (Get-Command git.exe -ErrorAction SilentlyContinue)) {
                    throw "git.exe is missing and winget could not install it (exit $gitWingetCode); install Git, then re-run WSM Setup"
                }
            }
            $gitExe = (Get-Command git.exe).Source
            function Invoke-Git($gitArgs, $timeoutMs) {
                $r = Invoke-WithTimeout $gitExe $gitArgs $timeoutMs
                if ($r.ExitCode -ne 0) {
                    throw "git $gitArgs failed (exit $($r.ExitCode)): $($r.Output.Trim())"
                }
                return $r.Output.Trim()
            }
            if (Test-Path (Join-Path $checkout ".git")) {
                # Interrupted/older checkout: fetch and move it to
                # the pin instead of keeping it as-is forever.
                $head = Invoke-Git "-C $(ConvertTo-QuotedArg $checkout) rev-parse HEAD" 60000
                if ($head -ine $ReimsRef) {
                    Say "existing reims-vgpu checkout at $head; fetching and checking out pinned reference $ReimsRef"
                    try {
                        Invoke-Git "-C $(ConvertTo-QuotedArg $checkout) fetch origin" 1800000 | Out-Null
                    } catch {
                        throw "could not fetch reims-vgpu to reach pinned reference $ReimsRef ($($_.Exception.Message)); check the network, then re-run WSM Setup"
                    }
                    Invoke-Git "-C $(ConvertTo-QuotedArg $checkout) checkout -f $ReimsRef" 600000 | Out-Null
                    $head = Invoke-Git "-C $(ConvertTo-QuotedArg $checkout) rev-parse HEAD" 60000
                    if ($head -ine $ReimsRef) {
                        throw "reims-vgpu checkout is at $head after checkout, expected pinned reference $ReimsRef"
                    }
                } else {
                    Say "existing reims-vgpu checkout already at pinned reference $ReimsRef"
                }
            } else {
                if (Test-Path $checkout) {
                    $leftover = @(Get-ChildItem $checkout -Force -ErrorAction SilentlyContinue)
                    if ($leftover.Count -gt 0) {
                        # Interrupted clone without .git: move the
                        # partial tree aside (never delete it) and
                        # clone fresh.
                        $aside = "$checkout.bak-$(Get-Date -Format 'yyyyMMdd-HHmmss')"
                        Say "moving interrupted clone without .git aside to $aside"
                        Move-Item $checkout $aside -ErrorAction Stop
                    }
                }
                New-Item -ItemType Directory -Force -Path (Split-Path $checkout) | Out-Null
                Say "cloning $ReimsRepo into $checkout"
                Invoke-Git "clone --no-checkout $(ConvertTo-QuotedArg $ReimsRepo) $(ConvertTo-QuotedArg $checkout)" 3600000 | Out-Null
                Invoke-Git "-C $(ConvertTo-QuotedArg $checkout) checkout -f $ReimsRef" 600000 | Out-Null
                $head = Invoke-Git "-C $(ConvertTo-QuotedArg $checkout) rev-parse HEAD" 60000
                if ($head -ine $ReimsRef) {
                    throw "reims-vgpu checkout is at $head after clone, expected pinned reference $ReimsRef"
                }
            }
            if (-not (Test-Path (Join-Path $checkout "scripts\install-ctl.sh"))) {
                throw "reims-vgpu checkout at $checkout has no scripts\install-ctl.sh at pinned reference $ReimsRef"
            }
            $buildArgs = "-ExecutionPolicy Bypass -File $(ConvertTo-QuotedArg $buildScript) -WsmRoot $(ConvertTo-QuotedArg $WsmRoot) -ReimsCheckout $(ConvertTo-QuotedArg $checkout) -Msys2Dir $(ConvertTo-QuotedArg $msys2Dir) -ExpectedRef $ReimsRef"
            $buildCode = Invoke-ConsoleWithTimeout "powershell.exe" $buildArgs 14400000
            if ($buildCode -ne 0) {
                throw "build-wsm-runtime.ps1 failed (exit $buildCode; -1 means the 4 h timeout killed it)"
            }
            $problem = Test-RuntimePlaced
            if ($problem) { throw $problem }
            # Re-stamp the pin marker from the verified build.
            [IO.File]::WriteAllText($runtimePinMarker, $ReimsRef + "`r`n")
            Add-Result "qemu-runtime" "installed" "custom QEMU with whpx + reims-graphics-pci at $qemuExe (built from pinned reference $ReimsRef)"
        } catch {
            Add-Result "qemu-runtime" "failed" "$($_.Exception.Message) -- re-run WSM Setup to retry; the clone/build resumes from $checkout"
            $script:Failed = $true
        }
    }
}

# --- Desktop shortcut (parity item 226) ----------------------------------
function Get-ShortcutTarget($lnk) {
    try {
        $shell = New-Object -ComObject WScript.Shell
        return $shell.CreateShortcut($lnk).TargetPath
    } catch { return "" }
}
if ($SkipDesktopShortcut) {
    Add-Result "desktop-shortcut" "skipped" "skipped by request (-SkipDesktopShortcut)"
} else {
    $managerExe = Find-InstallExe "LsmManager.exe"
    $userDesktop = [Environment]::GetFolderPath("Desktop")
    $commonDesktop = [Environment]::GetFolderPath("CommonDesktopDirectory")
    if (-not $managerExe) {
        Add-Result "desktop-shortcut" "skipped" "LsmManager.exe not found under $InstallDir"
    } elseif (-not $userDesktop) {
        Add-Result "desktop-shortcut" "action-required" "no Desktop folder resolved for this user"
        $script:ActionRequired = $true
    } else {
        # Candidate names in order; a name is taken when a shortcut
        # with it exists on either Desktop pointing elsewhere.
        $chosen = $null; $existing = $null
        for ($n = 1; $n -le 20 -and -not $chosen; $n++) {
            $name = if ($n -eq 1) { "WSM.lnk" } else { "WSM ($n).lnk" }
            $taken = $false
            foreach ($dir in @($userDesktop, $commonDesktop)) {
                if (-not $dir) { continue }
                $lnk = Join-Path $dir $name
                if (Test-Path $lnk) {
                    if ((Get-ShortcutTarget $lnk) -ieq $managerExe) {
                        $existing = $lnk
                    } else { $taken = $true }
                }
            }
            if ($existing) { break }
            if (-not $taken) { $chosen = Join-Path $userDesktop $name }
        }
        if ($existing) {
            Add-Result "desktop-shortcut" "present" "$existing -> $managerExe"
        } elseif (-not $chosen) {
            Add-Result "desktop-shortcut" "action-required" "WSM.lnk .. WSM (20).lnk all exist pointing elsewhere; not overwriting any"
            $script:ActionRequired = $true
        } elseif ($script:NoChange) {
            Add-Result "desktop-shortcut" "missing" "would create $chosen -> $managerExe"
        } else {
            try {
                $shell = New-Object -ComObject WScript.Shell
                $lnk = $shell.CreateShortcut($chosen)
                $lnk.TargetPath = $managerExe
                $lnk.WorkingDirectory = Split-Path $managerExe
                $icon = Join-Path $InstallDir "assets\brand\lsm.ico"
                if (Test-Path $icon) { $lnk.IconLocation = $icon }
                $lnk.Description = "WSM (Windows Subsystem for macOS) Manager"
                $lnk.Save()
                Add-Result "desktop-shortcut" "installed" "$chosen -> $managerExe"
            } catch {
                Add-Result "desktop-shortcut" "action-required" "could not create $chosen ($($_.Exception.Message))"
                $script:ActionRequired = $true
            }
        }
    }
}

# --- Doctor probe (read-only, non-fatal) ---------------------------------
$lsmExe = Find-InstallExe "lsm.exe"
if ($lsmExe) {
    $env:WSM_ROOT = $WsmRoot
    $r = Invoke-WithTimeout $lsmExe "doctor" 60000
    $lines = @($r.Output -split "`r?`n" | Where-Object { $_.Trim() } | Select-Object -First 12)
    $detail = $lines -join " | "
    if ($detail.Length -gt 600) { $detail = $detail.Substring(0, 600) + "..." }
    Add-Result "doctor" "reported" "lsm doctor exit $($r.ExitCode) (non-zero just means WHPX/Vulkan not both verified): $detail"
    if ($Strict -and $r.ExitCode -ne 0) {
        # -Strict covers the doctor item too (parity item 237).
        $script:Failed = $true
        Say "strict: lsm doctor did not pass (exit $($r.ExitCode))"
    }
} else {
    Add-Result "doctor" "skipped" "lsm.exe not found under $InstallDir"
}

# --- Resume registration, summary, exit code ------------------------------
$runOnceKey = "HKCU:\Software\Microsoft\Windows\CurrentVersion\RunOnce"
$countFile = Join-Path $WsmRoot "setup-resume-count.txt"
if (-not $script:NoChange) {
    if ($script:RebootRequired) {
        $count = 0
        if (Test-Path $countFile) {
            [int]::TryParse(([IO.File]::ReadAllText($countFile)).Trim(), [ref]$count) | Out-Null
        }
        if ($count -lt 2) {
            $self = Join-Path $InstallDir "scripts\wsm-first-run-setup.ps1"
            if (-not (Test-Path $self)) { $self = $PSCommandPath }
            # Serialize every parameter (parity item 237): the
            # resumed run must be the same run, not a defaulted
            # one (a custom distro/ref/skip set used to be lost).
            $resumeArgs = "-InstallDir $(ConvertTo-QuotedArg $InstallDir) -Resume"
            $resumeArgs += " -WsmRoot $(ConvertTo-QuotedArg $WsmRoot)"
            if ($ForceRoot) { $resumeArgs += " -ForceRoot" }
            if ($SkipDependencies) { $resumeArgs += " -SkipDependencies" }
            if ($SkipWebView2) { $resumeArgs += " -SkipWebView2" }
            if ($SkipVcRedist) { $resumeArgs += " -SkipVcRedist" }
            if ($SkipOpenSsh) { $resumeArgs += " -SkipOpenSsh" }
            if ($SkipWhpx) { $resumeArgs += " -SkipWhpx" }
            if ($SkipWsl) { $resumeArgs += " -SkipWsl" }
            if ($SkipRuntime) { $resumeArgs += " -SkipRuntime" }
            if ($SkipDesktopShortcut) { $resumeArgs += " -SkipDesktopShortcut" }
            $resumeArgs += " -WslDistro $(ConvertTo-QuotedArg $WslDistro)"
            $resumeArgs += " -ReimsRepo $(ConvertTo-QuotedArg $ReimsRepo)"
            $resumeArgs += " -ReimsRef $(ConvertTo-QuotedArg $ReimsRef)"
            if ($Strict) { $resumeArgs += " -Strict" }
            $cmd = "powershell.exe -ExecutionPolicy Bypass -File `"$self`" $resumeArgs -PauseAtEnd"
            Set-ItemProperty $runOnceKey -Name "WSMFirstRunSetup" -Value $cmd
            [IO.File]::WriteAllText($countFile, [string]($count + 1))
            Say "reboot required: WSM Setup will resume automatically after reboot and sign-in (attempt $($count + 1) of 2)"
        } else {
            Say "reboot still required after 2 resumes; not registering another resume. Reboot, then run WSM Setup from the Start menu."
        }
    } else {
        Remove-ItemProperty $runOnceKey -Name "WSMFirstRunSetup" -ErrorAction SilentlyContinue
        Remove-Item $countFile -Force -ErrorAction SilentlyContinue
    }
    $summary = [pscustomobject]@{
        timestamp = (Get-Date).ToString("o")
        installDir = $InstallDir
        wsmRoot = $WsmRoot
        rebootRequired = $script:RebootRequired
        actionRequired = $script:ActionRequired
        failed = $script:Failed
        results = $script:Results
    }
    try {
        $summary | ConvertTo-Json -Depth 4 |
            Set-Content -Path (Join-Path $WsmRoot "setup-status.json") -Encoding UTF8 -ErrorAction Stop
    } catch {
        Say "could not write setup-status.json under $WsmRoot ($($_.Exception.Message))"
    }
}

Say "WSM setup summary:"
foreach ($r in $script:Results) {
    Write-Output ("    {0,-16} {1}" -f $r.name, $r.status)
}
if ($script:Failed) {
    Say "some required steps failed; see above and $WsmRoot\logs\, then re-run WSM Setup"
} elseif ($script:RebootRequired) {
    Say "reboot to finish environment setup; WSM Setup resumes after sign-in"
} elseif ($script:ActionRequired) {
    Say "a manual action above is still required; then re-run WSM Setup"
} elseif (-not $script:NoChange) {
    Say "environment setup complete. Start WSM from the desktop shortcut or the Start menu."
}
if ($transcriptStarted) { try { Stop-Transcript | Out-Null } catch { } }
if ($PauseAtEnd -and -not $script:NoChange) {
    Read-Host "Press Enter to close" | Out-Null
}
if ($script:Failed) { exit 1 }
if ($script:RebootRequired -and -not $script:NoChange) { exit 2 }
if ($script:ActionRequired -and -not $script:NoChange) { exit 3 }
exit 0
