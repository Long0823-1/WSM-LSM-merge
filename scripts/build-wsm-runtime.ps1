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
#   runtime\reims-ctl\prebuilt\...
#
# The build runs in MSYS2's CLANG64 shell. MSYS2 is installed with
# winget where missing. Capacity: MSYS2 + packages, Rust, the QEMU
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
$qemuExe = Join-Path $WsmRoot "runtime\reims-ctl\qemu\current\bin\qemu-system-x86_64.exe"
$ctlExe = Join-Path $WsmRoot "cache\cargo\bin\reims-ctl.exe"

# Capacity pre-check before moving any bytes.
$drive = [IO.Path]::GetPathRoot([IO.Path]::GetFullPath($WsmRoot))
$free = (Get-PSDrive -Name $drive.TrimEnd(':\')).Free
Say "WSM root: $WsmRoot (drive $drive free $([math]::Round($free/1GB,1)) GB; build peak ~20 GB + reserve)"
if ($free -lt 30GB) { throw "less than 30 GB free on $drive; refusing to build the WSM runtime" }
Say "reims-vgpu checkout: $ReimsCheckout"
Say "MSYS2: $Msys2Dir"

if ($DryRun) {
    if (-not (Test-Path $bash)) { Say "would install MSYS2: winget install --id MSYS2.MSYS2 -e" }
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

$env:MSYSTEM = "CLANG64"
$env:CHERE_INVOKING = "1"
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
