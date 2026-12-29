# Builds the WSM (Windows Subsystem for macOS) runtime on Windows:
# the reims-vgpu GPU library, the custom QEMU carrying the
# reims-graphics-pci device, and reims-ctl, from the upstream
# checkout named by -ReimsCheckout (see THIRD_PARTY_NOTICES.md).
# Stock QEMU is not a substitute: it has no reims-graphics-pci
# device, so WSM on Windows always uses this custom build.
#
#   powershell -ExecutionPolicy Bypass -File scripts\build-wsm-runtime.ps1 `
#       -ReimsCheckout C:\work\reims-vgpu [-WsmRoot DIR] [-Msys2Dir DIR] [-DryRun]
#
# Layout produced under the WSM root (the "runtime\reims-ctl" part is
# the compatibility layout shared with existing installs; the default
# root %LOCALAPPDATA%\LSM is likewise kept for compatibility --
# -WsmRoot, %WSM_ROOT%, or compat %LSM_ROOT% selects another):
#   cache\cargo\bin\reims-ctl.exe
#   runtime\reims-ctl\qemu\current\bin\qemu-system-x86_64.exe
#   runtime\reims-ctl\install.toml
#   runtime\reims-ctl\prebuilt\...
# (No ambrosia\: that is ARM64 UEFI firmware, not produced here and
# not required for x86_64 guests on Windows.)
#
# The build runs in MSYS2's CLANG64 shell. MSYS2 is installed with
# winget where missing, and its pacman keyring is initialised
# (pacman-key --init + --populate msys2) where that has not happened
# yet: a fresh winget install has no keyring, so the first pacman
# run inside install-ctl.sh failed every package signature check
# (measured on a clean machine, 2026-12-28; parity item 219).
# Capacity: MSYS2 + packages, Rust, the QEMU
# build tree and the installed runtime peak at roughly 20 GB, so the
# script refuses to start with less than 30 GB free (reserve incl.).
#
# Parity item 237 (fresh-install audit C, setup/runtime): relative
# paths are absolutized and UNC paths refused; capacity is
# per-drive (data root 30 GB minus bytes a previous run already
# placed, plus 8 GB on the MSYS2 drive when MSYS2 is missing) and
# -DryRun only reports it; MSYS2 is discovered when -Msys2Dir is
# not given; a missing winget is an explicit preflight failure;
# winget/pacman-key/the build run with timeouts under a
# single-instance mutex; QEMU probes run directly with a timeout
# (no cmd /c); -ExpectedRef verifies the checkout HEAD and the
# placed runtime records its source reference in
# runtime\reims-ctl\wsm-runtime-pin.txt so setup can detect a
# stale-pin runtime and rebuild it.
param(
    [string]$WsmRoot = "",
    [string]$Msys2Dir = "",
    [string]$ReimsCheckout = "",
    [string]$ExpectedRef = "",
    [switch]$DryRun
)
$ErrorActionPreference = "Stop"
$env:GIT_TERMINAL_PROMPT = "0"

# Write-Host, not Write-Output (parity item 245): the capacity
# report inside Get-CapacityProblem is a Say line, and Write-Output
# there joined the function's return value, so $capacityProblem was
# the log line itself and the build refused with "capacity: drive
# C:\ free 103.5 GB, additional needed 29.6 GB ...; refusing to
# build" even with space to spare (G83, 2026-12-29). Same rule as
# build-wsm-installer.ps1; the host stream still reaches the
# console, the setup transcript and a redirected child stdout.
function Say($m) { Write-Host "==> $m" }

function Invoke-WithTimeout($file, $arguments, $timeoutMs) {
    $outFile = [IO.Path]::GetTempFileName()
    $errFile = [IO.Path]::GetTempFileName()
    try {
        $proc = Start-Process -FilePath $file -ArgumentList $arguments `
            -NoNewWindow -PassThru `
            -RedirectStandardOutput $outFile -RedirectStandardError $errFile
        $null = $proc.Handle
        if (-not $proc.WaitForExit($timeoutMs)) {
            try { $proc.Kill() } catch { }
            return @{ ExitCode = -1; Output = "timed out after $($timeoutMs / 1000)s" }
        }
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
function Invoke-ConsoleWithTimeout($file, $arguments, $timeoutMs) {
    # The child keeps this console (build progress stays visible);
    # only the direct child is killed on timeout.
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
    # Same discovery as wsm-first-run-setup.ps1 (parity item 237):
    # an existing MSYS2 is not always C:\msys64.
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

# Windows environment naming: WSM_* is primary and LSM_* the
# compatibility alias. Empty counts as unset.
function Env-First($wsmName, $lsmName) {
    $v = [Environment]::GetEnvironmentVariable($wsmName)
    if ($v) { return $v }
    $v = [Environment]::GetEnvironmentVariable($lsmName)
    if ($v) { return $v }
    return ""
}

# Resolve the data root exactly like the daemon/CLI
# (resolve_lsm_root, lsm/root_resolution.hpp; parity item 53):
# explicit parameter, then WSM_ROOT / LSM_ROOT, then the recorded
# storage root pinned in %LOCALAPPDATA%\LSM\root.txt, then an
# ancestor of this script holding the Manager UI (portable /
# build-tree layout), then %LOCALAPPDATA%\LSM. This script used
# to skip root.txt and the ancestor, so running it directly on a
# PC whose root was pinned elsewhere operated on the empty
# default root instead of the root the daemon serves.
function Resolve-WsmRoot($explicit) {
    if ($explicit) { return $explicit }
    $envRoot = Env-First "WSM_ROOT" "LSM_ROOT"
    if ($envRoot) { return $envRoot }
    if ($env:LOCALAPPDATA) {
        $rootTxt = Join-Path $env:LOCALAPPDATA "LSM\root.txt"
        if (Test-Path $rootTxt) {
            $recorded = (([IO.File]::ReadAllText($rootTxt) -split "`n")[0] -replace '[ \r]+$', '')
            if ($recorded) { return $recorded }
        }
    }
    $dir = $PSScriptRoot
    for ($up = 0; $up -lt 8 -and $dir; $up++) {
        if ((Test-Path (Join-Path $dir "ui\index.html")) -or
            (Test-Path (Join-Path $dir "src\lsm-manager\index.html"))) {
            return $dir
        }
        $parent = Split-Path $dir -Parent
        if (-not $parent -or $parent -eq $dir) { break }
        $dir = $parent
    }
    if ($env:LOCALAPPDATA) { return (Join-Path $env:LOCALAPPDATA "LSM") }
    return "C:\LSM"
}

$WsmRoot = ConvertTo-AbsolutePath (Resolve-WsmRoot $WsmRoot)
if ($ReimsCheckout -eq "") {
    $ReimsCheckout = Join-Path $WsmRoot "upstream\reims-vgpu"
}
$ReimsCheckout = ConvertTo-AbsolutePath $ReimsCheckout
if ($Msys2Dir -eq "") {
    $discovered = Find-Msys2Dir
    $Msys2Dir = if ($discovered) { $discovered } else { "C:\msys64" }
}
$Msys2Dir = ConvertTo-AbsolutePath $Msys2Dir
foreach ($pathToCheck in @($WsmRoot, $ReimsCheckout, $Msys2Dir)) {
    if (Test-UncPath $pathToCheck) {
        throw "UNC paths are not supported for the WSM runtime build ($pathToCheck); use a local drive path"
    }
}
# Single-instance mutex: two builds racing the same runtime tree
# corrupt each other. -DryRun is read-only and never blocks.
if (-not $DryRun) {
    $mutexName = "Local\WSMBuildRuntime-" +
        ($env:USERNAME -replace '[^A-Za-z0-9_.-]', '_')
    $script:BuildMutex = New-Object Threading.Mutex($false, $mutexName)
    $acquired = $false
    try { $acquired = $script:BuildMutex.WaitOne(0) }
    catch [Threading.AbandonedMutexException] { $acquired = $true }
    if (-not $acquired) {
        throw "another build-wsm-runtime.ps1 is already running for this user; wait for it to finish"
    }
}
$bash = Join-Path $Msys2Dir "usr\bin\bash.exe"
# pacman keyring state (parity item 219). A populated keyring's
# pubring.gpg holds the MSYS2 master/packager keys plus the local
# key (44,079 bytes measured after initialisation on a clean
# machine, 2026-12-28); --init alone leaves only the local key, a
# few KB, and a fresh winget install has no pubring at all. Below
# the threshold the keyring counts as uninitialised and is set up
# before install-ctl.sh runs pacman; at or above it, nothing is
# re-initialised.
$keyringPubring = Join-Path $Msys2Dir "etc\pacman.d\gnupg\pubring.gpg"
$keyringMinBytes = 16384
function Test-Msys2KeyringReady {
    if (-not (Test-Path $keyringPubring)) { return $false }
    return ((Get-Item $keyringPubring).Length -ge $keyringMinBytes)
}
$qemuExe = Join-Path $WsmRoot "runtime\reims-ctl\qemu\current\bin\qemu-system-x86_64.exe"
$ctlExe = Join-Path $WsmRoot "cache\cargo\bin\reims-ctl.exe"
$installToml = Join-Path $WsmRoot "runtime\reims-ctl\install.toml"

# Capacity pre-check before moving any bytes, per drive: 30 GB
# on the data-root drive minus what a previous run already
# placed (runtime/cache/checkout), plus 8 GB on the MSYS2 drive
# when MSYS2 still has to be installed; summed on a shared drive.
function Get-CapacityProblem {
    $needs = @{}
    $rootDrive = [IO.Path]::GetPathRoot($WsmRoot)
    $existing = (Get-DirBytes (Join-Path $WsmRoot "runtime")) +
        (Get-DirBytes (Join-Path $WsmRoot "cache")) +
        (Get-DirBytes $ReimsCheckout)
    $needs[$rootDrive] = [math]::Max([int64]0, [int64]30GB - $existing)
    if (-not (Test-Path $bash)) {
        $msysDrive = [IO.Path]::GetPathRoot($Msys2Dir)
        $prior = $needs[$msysDrive]
        if ($null -eq $prior) { $prior = [int64]0 }
        $needs[$msysDrive] = $prior + [int64]8GB
    }
    foreach ($drive in $needs.Keys) {
        $free = Get-FreeBytes $drive
        if ($null -eq $free) {
            return "could not determine free space on $drive"
        }
        Say "capacity: drive $drive free $([math]::Round($free/1GB,1)) GB, additional needed $([math]::Round($needs[$drive]/1GB,1)) GB (30 GB peak+reserve minus $([math]::Round($existing/1GB,1)) GB already placed, plus MSYS2 where missing)"
        if ($free -lt $needs[$drive]) {
            return "insufficient free space on $drive for the WSM runtime build"
        }
    }
    return $null
}
Say "WSM root: $WsmRoot"
Say "reims-vgpu checkout: $ReimsCheckout"
Say "MSYS2: $Msys2Dir"
$capacityProblem = Get-CapacityProblem
if ($capacityProblem -and -not $DryRun) {
    throw "$capacityProblem; refusing to build the WSM runtime"
}
# winget preflight, explicit before it is needed mid-build.
if (-not (Test-Path $bash) -and
    -not (Get-Command winget.exe -ErrorAction SilentlyContinue)) {
    if ($DryRun) {
        Say "MSYS2 is missing ($bash) and winget is unavailable: a real run would fail here; install MSYS2 yourself or install winget (App Installer), then run this again"
    } else {
        throw "MSYS2 is missing ($bash) and winget is unavailable: install MSYS2 yourself or install winget (App Installer), then run this again"
    }
}

if ($DryRun) {
    if ($capacityProblem) {
        Say "capacity: $capacityProblem (reported only in -DryRun; a real run would refuse)"
    } else {
        Say "capacity: enough free space on every drive involved"
    }
    if (-not (Test-Path $bash)) { Say "would install MSYS2: winget install --id MSYS2.MSYS2 -e" }
    if (Test-Msys2KeyringReady) {
        Say "MSYS2 pacman keyring already initialised ($keyringPubring); would not re-initialise it"
    } else {
        Say "would initialise the MSYS2 pacman keyring in the MSYS shell: pacman-key --init, then pacman-key --populate msys2 (pubring missing or under $keyringMinBytes bytes: $keyringPubring)"
    }
    if (-not (Test-Path (Join-Path $ReimsCheckout "scripts\install-ctl.sh"))) {
        Say "would need the upstream reims-vgpu checkout at $ReimsCheckout (not present)"
    }
    Say "would run scripts/install-ctl.sh --yes in MSYS2 CLANG64 with XDG_DATA_HOME=$WsmRoot\runtime, XDG_CACHE_HOME=$WsmRoot\cache, CARGO_INSTALL_ROOT=$WsmRoot\cache\cargo"
    Say "would then verify $qemuExe (whpx + reims-graphics-pci) and $ctlExe"
    return
}

if (-not (Test-Path (Join-Path $ReimsCheckout "scripts\install-ctl.sh"))) {
    throw "no reims-vgpu checkout at $ReimsCheckout (scripts\install-ctl.sh missing): clone the upstream named in THIRD_PARTY_NOTICES.md there, or pass -ReimsCheckout"
}
# Checkout HEAD / expected pin (parity item 237). The HEAD is
# recorded in the runtime pin marker after a verified build.
$checkoutHead = ""
$gitCmd = Get-Command git.exe -ErrorAction SilentlyContinue
if ($gitCmd -and (Test-Path (Join-Path $ReimsCheckout ".git"))) {
    $headResult = Invoke-WithTimeout $gitCmd.Source `
        "-C `"$ReimsCheckout`" rev-parse HEAD" 60000
    if ($headResult.ExitCode -eq 0) { $checkoutHead = $headResult.Output.Trim() }
}
if ($ExpectedRef -and $checkoutHead -and $checkoutHead -ine $ExpectedRef) {
    throw "reims-vgpu checkout is at $checkoutHead, expected pinned reference $ExpectedRef; fetch and check out the pin (WSM Setup does this), then run this again"
}
if ($ExpectedRef -and -not $checkoutHead) {
    Say "could not read the reims-vgpu checkout HEAD (git missing or no .git); building with -ExpectedRef $ExpectedRef unverified"
}
if (-not (Test-Path $bash)) {
    if (-not (Get-Command winget.exe -ErrorAction SilentlyContinue)) {
        throw "MSYS2 is missing ($bash) and winget is too: install MSYS2 yourself, then run this again"
    }
    Say "installing MSYS2 with winget (MSYS2.MSYS2)"
    $wingetExe = (Get-Command winget.exe).Source
    $wingetResult = Invoke-WithTimeout $wingetExe `
        "install --id MSYS2.MSYS2 -e --accept-source-agreements --accept-package-agreements --silent" `
        1800000
    if ($wingetResult.ExitCode -ne 0) {
        throw "winget could not install MSYS2 (exit $($wingetResult.ExitCode)): $($wingetResult.Output.Trim())"
    }
    if (-not (Test-Path $bash)) { throw "MSYS2 installed but $bash is missing; pass its folder with -Msys2Dir" }
}

New-Item -ItemType Directory -Force -Path `
    (Join-Path $WsmRoot "runtime"), (Join-Path $WsmRoot "cache\tmp") | Out-Null

# Initialise the pacman keyring before install-ctl.sh runs pacman
# (parity item 219). This covers both a just-installed MSYS2 and an
# existing one that was never initialised; an already-populated
# keyring is left alone. pacman-key is an MSYS-environment tool
# (the keyring under etc\pacman.d is shared by every MSYSTEM), so
# it runs in the MSYS shell, not CLANG64. The inner script goes
# through a file for the same PowerShell 5.1 quoting reason as the
# build script below.
$env:CHERE_INVOKING = "1"
if (Test-Msys2KeyringReady) {
    Say "MSYS2 pacman keyring already initialised; not re-initialising"
} else {
    Say "initialising the MSYS2 pacman keyring (pacman-key --init + --populate msys2)"
    $keyringInner = @'
set -e
pacman-key --init
pacman-key --populate msys2
'@
    $keyringInnerPath = Join-Path $WsmRoot "cache\tmp\build-wsm-runtime-keyring.sh"
    [IO.File]::WriteAllText($keyringInnerPath, $keyringInner.Replace("`r`n", "`n"))
    $env:MSYSTEM = "MSYS"
    $keyringCode = Invoke-ConsoleWithTimeout $bash "-l `"$keyringInnerPath`"" 900000
    if ($keyringCode -ne 0) {
        throw "MSYS2 pacman keyring initialisation failed (pacman-key exit $keyringCode; -1 means the 15 min timeout killed it); the runtime build cannot verify package signatures without it"
    }
    if (-not (Test-Msys2KeyringReady)) {
        throw "pacman-key ran but $keyringPubring is still missing or under $keyringMinBytes bytes; refusing to build with an uninitialised MSYS2 keyring"
    }
    Say "MSYS2 pacman keyring initialised ($keyringPubring, $((Get-Item $keyringPubring).Length) bytes)"
}

$env:MSYSTEM = "CLANG64"
$env:WSM_ROOT_WIN = $WsmRoot
$env:REIMS_CHECKOUT_WIN = $ReimsCheckout
# Paths cross into MSYS2 through cygpath; no drive letter is assumed.
# The inner script goes through a file, not bash -lc "$inner": Windows
# PowerShell 5.1 mangles the embedded double quotes when passing a native
# argument, and bash then dies with an EOF syntax error (measured on the
# G83, 2026-12-25).
$inner = @'
set -e
export XDG_DATA_HOME="$(cygpath -u "$WSM_ROOT_WIN")/runtime"
export XDG_CACHE_HOME="$(cygpath -u "$WSM_ROOT_WIN")/cache"
export CARGO_INSTALL_ROOT="$(cygpath -u "$WSM_ROOT_WIN")/cache/cargo"
export TMPDIR="$(cygpath -u "$WSM_ROOT_WIN")/cache/tmp"
cd "$(cygpath -u "$REIMS_CHECKOUT_WIN")"
scripts/install-ctl.sh --yes
'@
$innerPath = Join-Path $WsmRoot "cache\tmp\build-wsm-runtime-inner.sh"
New-Item -ItemType Directory -Force -Path (Split-Path $innerPath) | Out-Null
[IO.File]::WriteAllText($innerPath, $inner.Replace("`r`n", "`n"))
Say "building the WSM runtime (reims-vgpu + custom QEMU + reims-ctl) in MSYS2 CLANG64"
$buildCode = Invoke-ConsoleWithTimeout $bash "-l `"$innerPath`"" 14400000
if ($buildCode -ne 0) {
    throw "WSM runtime build failed (exit $buildCode; -1 means the 4 h timeout killed it)"
}

# Verify placement: a stock QEMU in this path is a failure, not a pass.
if (-not (Test-Path $qemuExe)) { throw "build finished but $qemuExe is missing" }
if (-not (Test-Path $ctlExe)) { throw "build finished but $ctlExe is missing" }
# install.toml is part of what the daemon's fresh-install preflight
# requires (missing_reims_runtime_assets); verify it here so setup
# cannot report success and then fail Stage 1 preflight.
if (-not (Test-Path $installToml)) { throw "build finished but $installToml is missing" }
$versionResult = Invoke-WithTimeout $qemuExe "--version" 30000
Say (($versionResult.Output -split "`r?`n")[0])
$accel = (Invoke-WithTimeout $qemuExe "-accel help" 30000).Output
# QEMU prints CRLF on Windows and .NET regex $ anchors before \n
# only, so ^whpx$ never matches "whpx\r" (parity item 251).
if ($accel -notmatch "(?m)^whpx\r?$") { throw "placed QEMU has no whpx accelerator" }
Say "accelerator whpx: present"
$devices = (Invoke-WithTimeout $qemuExe "-device help" 30000).Output
if ($devices -notmatch "reims-graphics-pci") {
    throw "placed QEMU has no reims-graphics-pci device (stock QEMU?): WSM on Windows requires the custom reims-vgpu QEMU"
}
Say "device reims-graphics-pci: present"
# Record the source reference this runtime was built from so
# setup can detect a stale-pin runtime and rebuild it.
$pinMarker = Join-Path $WsmRoot "runtime\reims-ctl\wsm-runtime-pin.txt"
$builtRef = if ($checkoutHead) { $checkoutHead } elseif ($ExpectedRef) { $ExpectedRef } else { "" }
if ($builtRef) {
    [IO.File]::WriteAllText($pinMarker, $builtRef + "`r`n")
    Say "runtime pin marker: $pinMarker ($builtRef)"
} else {
    Say "runtime pin marker not written (checkout HEAD unknown); WSM Setup will rebuild once to record the pinned reference"
}
Say "done: $qemuExe"
