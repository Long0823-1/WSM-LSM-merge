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
param(
    [string]$WsmRoot = "",
    [string]$Msys2Dir = "C:\msys64",
    [string]$ReimsCheckout = "",
    [switch]$DryRun
)
$ErrorActionPreference = "Stop"

function Say($m) { Write-Output "==> $m" }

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

$WsmRoot = Resolve-WsmRoot $WsmRoot
if ($ReimsCheckout -eq "") {
    $ReimsCheckout = Join-Path $WsmRoot "upstream\reims-vgpu"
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

# Capacity pre-check before moving any bytes.
$drive = [IO.Path]::GetPathRoot([IO.Path]::GetFullPath($WsmRoot))
$free = (Get-PSDrive -Name $drive.TrimEnd(':\')).Free
Say "WSM root: $WsmRoot (drive $drive free $([math]::Round($free/1GB,1)) GB; build peak ~20 GB + reserve)"
if ($free -lt 30GB) { throw "less than 30 GB free on $drive; refusing to build the WSM runtime" }
Say "reims-vgpu checkout: $ReimsCheckout"
Say "MSYS2: $Msys2Dir"

if ($DryRun) {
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
if (-not (Test-Path $bash)) {
    if (-not (Get-Command winget.exe -ErrorAction SilentlyContinue)) {
        throw "MSYS2 is missing ($bash) and winget is too: install MSYS2 yourself, then run this again"
    }
    Say "installing MSYS2 with winget (MSYS2.MSYS2)"
    winget install --id MSYS2.MSYS2 -e `
        --accept-source-agreements --accept-package-agreements --silent
    if ($LASTEXITCODE -ne 0) { throw "winget could not install MSYS2 (exit $LASTEXITCODE)" }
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
    & $bash -l $keyringInnerPath
    if ($LASTEXITCODE -ne 0) {
        throw "MSYS2 pacman keyring initialisation failed (pacman-key exit $LASTEXITCODE); the runtime build cannot verify package signatures without it"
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
& $bash -l $innerPath
if ($LASTEXITCODE -ne 0) { throw "WSM runtime build failed (exit $LASTEXITCODE)" }

# Verify placement: a stock QEMU in this path is a failure, not a pass.
if (-not (Test-Path $qemuExe)) { throw "build finished but $qemuExe is missing" }
if (-not (Test-Path $ctlExe)) { throw "build finished but $ctlExe is missing" }
# install.toml is part of what the daemon's fresh-install preflight
# requires (missing_reims_runtime_assets); verify it here so setup
# cannot report success and then fail Stage 1 preflight.
if (-not (Test-Path $installToml)) { throw "build finished but $installToml is missing" }
Say (& $qemuExe --version | Select-Object -First 1)
$accel = (& $qemuExe -accel help) -join "`n"
if ($accel -notmatch "(?m)^whpx$") { throw "placed QEMU has no whpx accelerator" }
Say "accelerator whpx: present"
$devices = (& cmd /c "`"$qemuExe`" -device help") -join "`n"
if ($devices -notmatch "reims-graphics-pci") {
    throw "placed QEMU has no reims-graphics-pci device (stock QEMU?): WSM on Windows requires the custom reims-vgpu QEMU"
}
Say "device reims-graphics-pci: present"
Say "done: $qemuExe"
