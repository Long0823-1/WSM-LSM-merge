# WSM Golden Gate (macOS 27, experimental) additional-VM installer.
# Windows-native PowerShell port of packaging/linux/goldengate-install.sh
# (parity item 15): same inputs, progress lines and exit codes.
#   goldengate-install.ps1 -Vm NAME -Root ROOT [-Disk DISK]
#                          [-AccountPayload DIR] [-ResumeAccount]
#   goldengate-install.ps1 -Check -Root ROOT
# Exit codes: 0 installed / check ok, 3 inputs missing (nothing
# created), other = assembly failed. Existing VMs are never modified.
# The assembly boot driver (goldengate-boot-install.py) is Python and
# guest-side scripts stay sh; only this host entry is PowerShell.
param(
    [string]$Vm = "GoldenGate",
    [string]$Root = "",
    [string]$Disk = "",
    [string]$AccountPayload = "",
    [switch]$ResumeAccount,
    [switch]$Check
)
$ErrorActionPreference = "Continue"
# Windows environment naming (parity item 49): WSM_* is primary and
# LSM_* the compatibility alias, like every other Windows setting.
# These inputs used to be read under LSM_GG_* / LSM_ROOT only, so the
# Windows spelling (WSM_ROOT, WSM_GG_INSTALLER_IMG, ...) was silently
# ignored. Empty counts as unset.
function Env-First($wsmName, $lsmName) {
    $v = [Environment]::GetEnvironmentVariable($wsmName)
    if ($v) { return $v }
    $v = [Environment]::GetEnvironmentVariable($lsmName)
    if ($v) { return $v }
    return ""
}

# The bundled Python boot driver and kit checker are shared with
# Linux and read LSM_GG_* only (parity item 71): display, physical
# input, recovery storage, OCR language, timeouts, CPU/memory
# sizing, hao freshness inputs and the rest. Item 49 made this
# script honour WSM_GG_*, but the children it launches still saw
# only the LSM_* spelling, so WSM_GG_DISPLAY / WSM_GG_CPUS / ...
# set for a direct run were silently ignored by the driver (the
# daemon route masked it by setting both spellings of the sizing).
# Mirror every non-empty WSM_GG_* onto its LSM_GG_* name for the
# child processes, WSM_* winning like Env-First; an empty WSM_*
# counts as unset and leaves the alias alone.
foreach ($entry in @(Get-ChildItem Env:)) {
    if ($entry.Name -like "WSM_GG_*" -and $entry.Value) {
        [Environment]::SetEnvironmentVariable(
            "LSM_" + $entry.Name.Substring(4), $entry.Value)
    }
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
$Root = Resolve-WsmRoot $Root
if (-not $Disk) {
    $Disk = Join-Path $Root "runtime\reims-ctl\vms\$Vm\disk.qcow2"
}
$VmDir = Split-Path $Disk -Parent
$ggWorkDir = Env-First "WSM_GG_WORK_DIR" "LSM_GG_WORK_DIR"
$WorkDir = if ($ggWorkDir) { Join-Path $ggWorkDir $Vm }
           else { $VmDir }
$Work = Join-Path $WorkDir "work.qcow2"
$ScriptDir = Split-Path $MyInvocation.MyCommand.Path -Parent

function Progress-Line($stage, $activity) {
    Write-Output "LSM_PROGRESS2 stage=$stage bytes_done=0 bytes_total=0 input_locked=1 qemu_visible=0 activity=$activity"
}
function First-Existing($candidates) {
    foreach ($c in $candidates) {
        if ($c -and (Test-Path $c)) { return $c }
    }
    return ""
}

$Installer = First-Existing @(
    (Env-First "WSM_GG_INSTALLER_IMG" "LSM_GG_INSTALLER_IMG"),
    (Join-Path $Root "goldengate\installer.img"),
    (Join-Path $Root "goldengate\installer-fresh.img"))
$BootCmd = Env-First "WSM_GG_BOOT_CMD" "LSM_GG_BOOT_CMD"
$BootScript = Join-Path $Root "goldengate\boot-install.ps1"
$BundledDriver = First-Existing @(
    (Join-Path $ScriptDir "goldengate-boot-install.py"),
    (Join-Path $Root "share\lsm\goldengate-boot-install.py"),
    (Join-Path $ScriptDir "..\share\lsm\goldengate-boot-install.py"))
$KitCheck = First-Existing @(
    (Join-Path $ScriptDir "goldengate-kit-check.py"),
    (Join-Path $Root "share\lsm\goldengate-kit-check.py"),
    (Join-Path $ScriptDir "..\share\lsm\goldengate-kit-check.py"))
$Qemu = Join-Path $Root "runtime\reims-ctl\qemu\current\bin\qemu-system-x86_64.exe"
# Python/tesseract supply (parity item 235, audit B-D6): PATH
# first, then the standard install locations and the MSYS2
# environments the runtime build already installs -- a PC with
# MSYS2 python/tesseract but neither on PATH used to report both
# missing. wsm-first-run-setup.ps1 installs them via winget.
$Python = (Get-Command python.exe -ErrorAction SilentlyContinue).Source
if (-not $Python) { $Python = (Get-Command py.exe -ErrorAction SilentlyContinue).Source }
if (-not $Python) {
    $Python = First-Existing @(
        "$env:LOCALAPPDATA\Programs\Python\Python312\python.exe",
        "C:\msys64\mingw64\bin\python.exe",
        "C:\msys64\ucrt64\bin\python.exe",
        "C:\msys64\clang64\bin\python.exe",
        "C:\msys64\usr\bin\python3.exe")
}
$QemuImg = (Get-Command qemu-img.exe -ErrorAction SilentlyContinue).Source
if (-not $QemuImg) {
    $cand = Join-Path $Root "runtime\reims-ctl\qemu\current\bin\qemu-img.exe"
    if (Test-Path $cand) { $QemuImg = $cand }
}
$Tesseract = (Get-Command tesseract.exe -ErrorAction SilentlyContinue).Source
if (-not $Tesseract) {
    $Tesseract = First-Existing @(
        "$env:ProgramFiles\Tesseract-OCR\tesseract.exe",
        "${env:ProgramFiles(x86)}\Tesseract-OCR\tesseract.exe",
        "C:\msys64\mingw64\bin\tesseract.exe",
        "C:\msys64\ucrt64\bin\tesseract.exe",
        "C:\msys64\clang64\bin\tesseract.exe")
}

$missing = @()
if (-not $Installer) {
    $missing += "installer image (set WSM_GG_INSTALLER_IMG, or LSM_GG_INSTALLER_IMG, or place $Root\goldengate\installer.img). Prepare it in the ARM-Support repo (fetch-inputs.py, stage the hao-kit in a Tahoe guest, build-installer-kit.py --recovery-only, pack-installer-image.py --split-oversize)."
}
if (-not $BootCmd -and -not (Test-Path $BootScript) -and -not $BundledDriver) {
    $missing += "assembly boot driver (bundled goldengate-boot-install.py not found; reinstall WSM or set WSM_GG_BOOT_CMD, or LSM_GG_BOOT_CMD)."
}
if (-not $Python) { $missing += "python.exe (runs the bundled Golden Gate boot driver; searched PATH, %LOCALAPPDATA%\Programs\Python\Python312 and MSYS2 C:\msys64\{mingw64,ucrt64,clang64,usr}\bin; install with winget install Python.Python.3.12 or re-run WSM Setup)." }
if (-not (Test-Path $Qemu)) {
    $missing += "WSM runtime QEMU ($Qemu). Prepare: run WSM Setup (environment setup) from the Start menu."
}
if (-not $QemuImg) { $missing += "qemu-img.exe (in the WSM runtime or on PATH; winget install qemu.qemu)." }
if (-not $Tesseract) { $missing += "tesseract.exe (boot driver OCRs the Recovery screen; searched PATH, Program Files\Tesseract-OCR and MSYS2 C:\msys64\{mingw64,ucrt64,clang64}\bin; install with winget install UB-Mannheim.TesseractOCR or re-run WSM Setup)." }
if ($AccountPayload) {
    foreach ($f in @("settings", "password", "kcpassword", "authorized_keys", "lsm-offline-setup.sh")) {
        if (-not (Test-Path (Join-Path $AccountPayload $f))) {
            $missing += "account payload file $f (lsmd prepares it from the Manager/CLI account settings)"
        }
    }
}
if ($Installer -and -not $ResumeAccount -and -not $BootCmd -and
    -not (Test-Path $BootScript) -and
    (Env-First "WSM_GG_ALLOW_STALE_KIT" "LSM_GG_ALLOW_STALE_KIT") -ne "1") {
    if (-not $KitCheck) {
        $missing += "goldengate-kit-check.py (bundled kit freshness checker not found; reinstall WSM)."
    } elseif ($Python) {
        & $Python $KitCheck --installer $Installer > $null 2>&1
        if ($LASTEXITCODE -ne 0) {
            # Parity item 71: like goldengate-install.sh, a stale
            # kit is rebuilt automatically when a kit update
            # command is configured (never in -Check mode, which
            # creates and changes nothing), then rechecked; only
            # a still-stale kit is a missing input. This script
            # used to stop at the stale error even with the
            # command set.
            $kitUpdateCmd = Env-First "WSM_GG_KIT_UPDATE_CMD" `
                "LSM_GG_KIT_UPDATE_CMD"
            if ($kitUpdateCmd -and -not $Check) {
                Write-Output "Golden Gate installer kit is stale; running WSM_GG_KIT_UPDATE_CMD to rebuild it"
                Progress-Line "preflight" "Updating the Golden Gate installer kit"
                & powershell.exe -NoProfile -ExecutionPolicy Bypass `
                    -Command $kitUpdateCmd
                $kitUpdateRc = $LASTEXITCODE
                if ($kitUpdateRc -eq 0) {
                    & $Python $KitCheck --installer $Installer > $null 2>&1
                }
                if ($kitUpdateRc -eq 0 -and $LASTEXITCODE -eq 0) {
                    Write-Output "Golden Gate installer kit updated."
                } else {
                    $detail = (& $Python $KitCheck --installer $Installer 2>&1 |
                        Select-Object -First 2 | Out-String).Trim()
                    $missing += "Golden Gate installer kit is stale and WSM_GG_KIT_UPDATE_CMD did not produce a current image. $detail"
                }
            } else {
                $detail = (& $Python $KitCheck --installer $Installer 2>&1 | Out-String).Trim()
                $missing += "Golden Gate installer kit is stale. $detail"
            }
        }
    }
}
$ggRepo = Env-First "WSM_GG_REPO" "LSM_GG_REPO"
if ($ggRepo -and
    -not (Test-Path (Join-Path $ggRepo "scripts\recovery-install.sh"))) {
    $missing += "ARM-Support repo at WSM_GG_REPO/LSM_GG_REPO=$ggRepo has no scripts/recovery-install.sh; clone https://github.com/Long0823-1/Linux-Subsystem-for-macOS-ARM-Support there."
}

if ($Check) {
    Write-Output "Golden Gate installer check (root=$Root vm=$Vm)"
    Write-Output "  installer image: $(if ($Installer) { $Installer } else { 'MISSING' })"
    if ($BootCmd) { Write-Output "  boot driver: $BootCmd (override)" }
    elseif (Test-Path $BootScript) { Write-Output "  boot driver: $BootScript (override)" }
    else { Write-Output "  boot driver: $(if ($BundledDriver) { $BundledDriver } else { 'MISSING' }) (bundled)" }
    Write-Output "  qemu: $Qemu"
    Write-Output "  work disk: $Work"
    Write-Output "  account payload: $(if ($AccountPayload) { $AccountPayload } else { 'none (Setup Assistant account)' })"
    if ($missing.Count -gt 0) {
        Write-Output "Missing inputs:"
        foreach ($m in $missing) { Write-Output "  - $m" }
        exit 3
    }
    Write-Output "All inputs present."
    exit 0
}

Progress-Line "preflight" "Checking Golden Gate installer inputs"
if ($missing.Count -gt 0) {
    [Console]::Error.WriteLine("Golden Gate install cannot start; missing inputs:")
    foreach ($m in $missing) { [Console]::Error.WriteLine("  - $m") }
    [Console]::Error.WriteLine("No VM was created and existing VMs were not modified.")
    exit 3
}
if ($ResumeAccount) {
    if (-not (Test-Path $Disk) -or -not (Test-Path $Work) -or
        -not (Test-Path (Join-Path $VmDir "vm.toml"))) {
        [Console]::Error.WriteLine("Cannot resume account setup for ${Vm}: assembled disk/work/vm.toml missing in $VmDir")
        exit 1
    }
    if (-not $AccountPayload) {
        [Console]::Error.WriteLine("Cannot resume account setup for $Vm without -AccountPayload")
        exit 1
    }
    Progress-Line "preparing" "Resuming Golden Gate account setup for $Vm (assembly already done)"
} elseif (Test-Path $Disk) {
    [Console]::Error.WriteLine("Refusing to overwrite existing disk: $Disk")
    exit 1
} else {
    Progress-Line "preparing" "Preparing VM folder and disks for $Vm"
    New-Item -ItemType Directory -Force -Path $VmDir, $WorkDir | Out-Null
    & $QemuImg create -f qcow2 -o cluster_size=1M,lazy_refcounts=on $Disk 80G > $null
    if ($LASTEXITCODE -ne 0) { exit 1 }
    & $QemuImg create -f qcow2 -o cluster_size=1M,lazy_refcounts=on $Work 160G > $null
    if ($LASTEXITCODE -ne 0) { exit 1 }
}
New-Item -ItemType Directory -Force -Path $VmDir | Out-Null
$settingsFile = Join-Path $VmDir "lsm-settings.conf"
if (-not (Test-Path $settingsFile)) {
    [IO.File]::WriteAllText($settingsFile, "display_mode=desktop`nguest_performance=off`n")
} else {
    $lines = [IO.File]::ReadAllLines($settingsFile) |
        Where-Object { $_ -notmatch '^guest_performance=' }
    [IO.File]::WriteAllText($settingsFile,
        (($lines -join "`n") + "`nguest_performance=off`n"))
}
$tomlFile = Join-Path $VmDir "vm.toml"
if (-not (Test-Path $tomlFile)) {
    $sshPort = 2222
    $vmsDir = Join-Path $Root "runtime\reims-ctl\vms"
    if (Test-Path $vmsDir) {
        $used = Get-ChildItem $vmsDir -Directory -ErrorAction SilentlyContinue |
            ForEach-Object {
                $t = Join-Path $_.FullName "vm.toml"
                if (Test-Path $t) { [IO.File]::ReadAllText($t) }
            }
        while (($used -join "`n") -match "ssh_port = $sshPort") { $sshPort++ }
    }
    $ggCpus = Env-First "WSM_GG_CPUS" "LSM_GG_CPUS"
    $ggMemory = Env-First "WSM_GG_MEMORY_MIB" "LSM_GG_MEMORY_MIB"
    $cpus = if ($ggCpus) { $ggCpus } else { 8 }
    $memory = if ($ggMemory) { $ggMemory } else { 16384 }
    $toml = @"
name = "$Vm"
profile = "q35-x86_64"
cpus = $cpus
memory_mib = $memory
disk = "disk.qcow2"
disk_format = "qcow2"
stop_timeout_secs = 90
graphics = "reims-vgpu"

[display]
resolution = "1920x1080"
borderless = false
refresh_rate = 60.0

[gpu]

[audio]
enabled = true

[network]
enabled = true
ssh_port = $sshPort

[logs]
enabled = true
level = "info"

[q35]
opencore = "opencore.qcow2"
opencore_format = "qcow2"
firmware_code = "OVMF_CODE.fd"
firmware_vars = "OVMF_VARS.fd"
cpu_model = "Skylake-Client-noTSX-IBRS"
cpu_flags = "+ssse3,+sse4.2,+popcnt,+avx,+aes,+xsave,+xsaveopt,check"
disk_controller = "nvme"
disk_port = 3
"@
    [IO.File]::WriteAllText($tomlFile, $toml + "`n")
}

Progress-Line "assembly" "Assembling macOS Golden Gate (existing VMs keep running)"
$rc = 1
if ($BootCmd) {
    $cmd = $BootCmd.Replace("{vm}", $Vm).Replace("{root}", $Root).
        Replace("{disk}", $Disk).Replace("{installer}", $Installer).
        Replace("{work}", $Work).Replace("{account_payload}", $AccountPayload)
    $env:WSM_GG_ACCOUNT_PAYLOAD = $AccountPayload
    $env:LSM_GG_ACCOUNT_PAYLOAD = $AccountPayload
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -Command $cmd
    $rc = $LASTEXITCODE
} elseif (Test-Path $BootScript) {
    $driverArgs = @("-Vm", $Vm, "-Root", $Root, "-Disk", $Disk,
                    "-Installer", $Installer, "-Work", $Work)
    if ($AccountPayload) { $driverArgs += @("-AccountPayload", $AccountPayload) }
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $BootScript @driverArgs
    $rc = $LASTEXITCODE
} else {
    $driverArgs = @($BundledDriver, "--vm", $Vm, "--root", $Root,
                    "--disk", $Disk, "--installer", $Installer, "--work", $Work)
    if ($AccountPayload) { $driverArgs += @("--account-payload", $AccountPayload) }
    if ($ResumeAccount) { $driverArgs += "--account-only" }
    & $Python @driverArgs
    $rc = $LASTEXITCODE
}
if ($rc -ne 0) {
    [Console]::Error.WriteLine("Golden Gate assembly driver exited with code $rc; partial VM folder kept at $VmDir for diagnosis.")
    exit $rc
}
Progress-Line "verifying" "Verifying installed Golden Gate disk"
& $QemuImg check $Disk > $null
if ($LASTEXITCODE -ne 0) {
    [Console]::Error.WriteLine("installed disk failed qemu-img check: $Disk")
    exit 1
}
Progress-Line "finalize" "Extracting OpenCore from target ESP"
if ($BundledDriver) {
    & $Python $BundledDriver --finalize --root $Root --disk $Disk `
        --installer $Installer --work $Work
    if ($LASTEXITCODE -ne 0) {
        [Console]::Error.WriteLine("opencore.qcow2 extraction failed; VM folder kept at $VmDir")
        exit 1
    }
} else {
    [Console]::Error.WriteLine("warning: bundled driver missing, opencore.qcow2 not extracted")
}
$registry = Join-Path $Root "xdg-config\reims-ctl\vms.toml"
New-Item -ItemType Directory -Force -Path (Split-Path $registry -Parent) | Out-Null
$regText = if (Test-Path $registry) { [IO.File]::ReadAllText($registry) } else { "" }
if ($regText -notmatch "name = `"$Vm`"") {
    if (Test-Path $registry) { Copy-Item $registry "$registry.bak-goldengate" -Force }
    [IO.File]::AppendAllText($registry, "`n[[vm]]`nname = `"$Vm`"`ndir = `"$VmDir`"`n")
    Write-Output "Registered $Vm in $registry"
}
if ((Env-First "WSM_GG_KEEP_WORK" "LSM_GG_KEEP_WORK") -ne "1" -and $Work -ne $Disk) {
    Remove-Item $Work -Force -ErrorAction SilentlyContinue
}
Progress-Line "done" "macOS Golden Gate installed as $Vm"
Write-Output "Golden Gate VM '$Vm' installed: $Disk"
exit 0
