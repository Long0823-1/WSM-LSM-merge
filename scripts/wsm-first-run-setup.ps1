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
#      (an existing checkout is kept as-is) and builds/places it with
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
#      Desktop) is kept, a foreign WSM.lnk is never overwritten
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

function Say($m) { Write-Output "==> $m" }
function Add-Result($name, $status, $detail) {
    $script:Results += [pscustomobject]@{
        name = $name; status = $status; detail = [string]$detail
    }
    Write-Output ("    [{0}] {1}: {2}" -f $status, $name, $detail)
}
function Test-Admin {
    $id = [Security.Principal.WindowsIdentity]::GetCurrent()
    $p = New-Object Security.Principal.WindowsPrincipal($id)
    return $p.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}
function Refresh-Path {
    $machine = [Environment]::GetEnvironmentVariable("Path", "Machine")
    $user = [Environment]::GetEnvironmentVariable("Path", "User")
    $env:Path = (@($machine, $user) | Where-Object { $_ }) -join ";"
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
    Invoke-WebRequest -Uri $url -OutFile $dest -UseBasicParsing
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
Say "WSM install dir: $InstallDir"
Say "WSM data root:   $WsmRoot ($rootSource)"
if ($script:NoChange) { Say "check-only/dry-run: nothing will be changed" }

$transcriptStarted = $false
if (-not $script:NoChange) {
    New-Item -ItemType Directory -Force -Path $WsmRoot, (Join-Path $WsmRoot "logs") | Out-Null
    $stamp = Get-Date -Format "yyyyMMdd-HHmmss"
    try {
        Start-Transcript -Path (Join-Path $WsmRoot "logs\wsm-setup-$stamp.log") | Out-Null
        $transcriptStarted = $true
    } catch { }
    # Pin the data root so the exes do not fall back to treating the
    # install folder as the data root (see paths.hpp resolution order).
    if ($existingRoot -eq "" -or $ForceRoot) {
        New-Item -ItemType Directory -Force -Path $rootTxtDir | Out-Null
        if ($ForceRoot -and $existingRoot -ne "" -and $existingRoot -ne $WsmRoot) {
            Copy-Item $rootTxt "$rootTxt.bak-$stamp" -Force
        }
        [IO.File]::WriteAllText($rootTxt, $WsmRoot + "`r`n")
        Say "pinned data root in $rootTxt"
    }
}
Add-Result "data-root" $(if ($script:NoChange) { "reported" } else { "present" }) "$WsmRoot ($rootSource)"

# --- Dependencies ------------------------------------------------------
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
    if ($exe) { return "installed (file present)" }
    return $null
}
if ($SkipDependencies -or $SkipWebView2) {
    Add-Result "webview2" "skipped" "skipped by request; the Manager GUI needs the WebView2 Runtime"
} else {
    $v = Test-WebView2
    if ($v) {
        Add-Result "webview2" "present" "Microsoft Edge WebView2 Runtime $v"
    } elseif ($script:NoChange) {
        Add-Result "webview2" "missing" "would download the Evergreen bootstrapper from Microsoft and install it silently"
        if ($Strict) { $script:Failed = $true }
    } else {
        Say "installing Microsoft Edge WebView2 Runtime (Evergreen bootstrapper)"
        try {
            $boot = Join-Path $env:TEMP "MicrosoftEdgeWebview2Setup.exe"
            Get-Download "https://go.microsoft.com/fwlink/p/?LinkId=2124703" $boot
            $r = Invoke-WithTimeout $boot "/silent /install" 600000
            $v = Test-WebView2
            if ($v) {
                Add-Result "webview2" "installed" "Microsoft Edge WebView2 Runtime $v"
            } else {
                Add-Result "webview2" "failed" "bootstrapper exit $($r.ExitCode); install it from https://developer.microsoft.com/microsoft-edge/webview2/ and re-run WSM Setup"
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
    if ($v) {
        Add-Result "vc-redist" "present" "Visual C++ 2015-2022 x64 redistributable $v"
    } elseif ($script:NoChange) {
        Add-Result "vc-redist" "missing" "would download vc_redist.x64.exe from Microsoft (aka.ms) and install it quietly"
        if ($Strict) { $script:Failed = $true }
    } else {
        Say "installing Visual C++ 2015-2022 x64 redistributable"
        try {
            $exe = Join-Path $env:TEMP "vc_redist.x64.exe"
            Get-Download "https://aka.ms/vs/17/release/vc_redist.x64.exe" $exe
            $r = Invoke-WithTimeout $exe "/install /quiet /norestart" 600000
            if ($r.ExitCode -eq 3010) { $script:RebootRequired = $true }
            $v = Test-VcRedist
            if ($v) {
                Add-Result "vc-redist" "installed" "Visual C++ 2015-2022 x64 redistributable $v"
            } else {
                Add-Result "vc-redist" "failed" "installer exit $($r.ExitCode)"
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
} elseif (-not (Test-Admin)) {
    Add-Result "openssh-client" "action-required" "ssh.exe missing and setup is not elevated; add the OpenSSH Client optional feature, or re-run WSM Setup as administrator"
    $script:ActionRequired = $true
} else {
    Say "adding the OpenSSH client Windows capability (best effort)"
    try {
        $cap = Add-WindowsCapability -Online -Name "OpenSSH.Client~~~~0.0.1.0" -ErrorAction Stop
        Refresh-Path
        if (Get-Command ssh.exe -ErrorAction SilentlyContinue) {
            Add-Result "openssh-client" "installed" (Get-Command ssh.exe).Source
        } else {
            Add-Result "openssh-client" "action-required" "capability state $($cap.State); ssh.exe not on PATH yet (sign out/in or add the OpenSSH Client optional feature)"
            $script:ActionRequired = $true
        }
    } catch {
        Add-Result "openssh-client" "action-required" "could not add OpenSSH.Client ($($_.Exception.Message)); guest-session/apps-sync need ssh.exe, everything else works without it"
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
function Find-GgTool($names, $extraCandidates) {
    foreach ($n in $names) {
        $c = Get-Command $n -ErrorAction SilentlyContinue
        if ($c) { return $c.Source }
    }
    foreach ($cand in $extraCandidates) {
        if ($cand -and (Test-Path $cand)) { return $cand }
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
        @{ Name = "goldengate-python"; Exes = @("python.exe", "py.exe");
           Candidates = $ggPythonCandidates;
           WingetId = "Python.Python.3.12";
           Why = "runs the Golden Gate boot driver" },
        @{ Name = "goldengate-tesseract"; Exes = @("tesseract.exe");
           Candidates = $ggTesseractCandidates;
           WingetId = "UB-Mannheim.TesseractOCR";
           Why = "OCRs the Golden Gate Recovery screen" })) {
    $found = Find-GgTool $tool.Exes $tool.Candidates
    if ($found) {
        Add-Result $tool.Name "present" $found
    } elseif ($SkipDependencies) {
        Add-Result $tool.Name "skipped" "skipped by request (-SkipDependencies); Golden Gate assembly $($tool.Why) and needs it (winget install $($tool.WingetId))"
    } elseif ($script:NoChange) {
        Add-Result $tool.Name "missing" "would install with winget ($($tool.WingetId)); Golden Gate assembly $($tool.Why)"
    } elseif (-not (Get-Command winget.exe -ErrorAction SilentlyContinue)) {
        Add-Result $tool.Name "action-required" "not found and winget is unavailable; install $($tool.WingetId) yourself (Golden Gate assembly $($tool.Why)); Tahoe does not need it"
        $script:ActionRequired = $true
    } else {
        Say "installing $($tool.WingetId) with winget (Golden Gate assembly $($tool.Why))"
        winget install --id $tool.WingetId -e --accept-source-agreements `
            --accept-package-agreements --silent
        Refresh-Path
        $found = Find-GgTool $tool.Exes $tool.Candidates
        if ($found) {
            Add-Result $tool.Name "installed" $found
        } else {
            Add-Result $tool.Name "action-required" "winget install $($tool.WingetId) did not leave it findable; install it yourself (Golden Gate assembly $($tool.Why)); Tahoe does not need it"
            $script:ActionRequired = $true
        }
    }
}

# --- WHPX (Windows Hypervisor Platform) --------------------------------
if ($SkipWhpx) {
    Add-Result "whpx" "skipped" "skipped by request; QEMU acceleration needs the Windows Hypervisor Platform feature"
} else {
    $feature = $null
    try {
        $feature = Get-WindowsOptionalFeature -Online -FeatureName "HypervisorPlatform" -ErrorAction Stop
    } catch { }
    if ($feature -and $feature.State -eq "Enabled") {
        Add-Result "whpx" "present" "Windows Hypervisor Platform feature is enabled"
    } elseif ($script:NoChange) {
        $state = if ($feature) { $feature.State } else { "unknown (needs elevation to query)" }
        Add-Result "whpx" "missing" "feature state: $state; would enable HypervisorPlatform (reboot may be required)"
        if ($Strict) { $script:Failed = $true }
    } elseif (-not (Test-Admin)) {
        Add-Result "whpx" "action-required" "HypervisorPlatform is not enabled and setup is not elevated; enable 'Windows Hypervisor Platform' in Windows features, reboot, then re-run WSM Setup"
        $script:ActionRequired = $true
    } else {
        Say "enabling the Windows Hypervisor Platform feature (WHPX)"
        try {
            $r = Enable-WindowsOptionalFeature -Online -FeatureName "HypervisorPlatform" -All -NoRestart -ErrorAction Stop
            if ($r.RestartNeeded) { $script:RebootRequired = $true }
            Add-Result "whpx" $(if ($r.RestartNeeded) { "reboot-required" } else { "installed" }) `
                "HypervisorPlatform enabled; restart needed: $($r.RestartNeeded). Firmware virtualization (VT-x/AMD-V) must also be on; 'lsm doctor' reports the partition probe"
        } catch {
            Add-Result "whpx" "action-required" "could not enable HypervisorPlatform ($($_.Exception.Message)); enable 'Windows Hypervisor Platform' in Windows features and reboot"
            $script:ActionRequired = $true
        }
    }
}

# --- WSL2 ---------------------------------------------------------------
function Get-WslDistros {
    $wsl = Get-Command wsl.exe -ErrorAction SilentlyContinue
    if (-not $wsl) { return $null }
    $env:WSL_UTF8 = "1"
    $out = & wsl.exe --list --quiet 2>$null
    if ($LASTEXITCODE -ne 0) { return @() }
    $names = @()
    foreach ($line in $out) {
        $name = ($line -replace "`0", "").Trim()
        if ($name) { $names += $name }
    }
    return $names
}
if ($SkipWsl) {
    Add-Result "wsl2" "skipped" "optional and skipped: WSM host processing is Windows-native (agent-iso.ps1); WSL2 is only a legacy fallback / Linux-script convenience"
} else {
    $distros = Get-WslDistros
    if ($null -eq $distros) {
        if ($script:NoChange) {
            Add-Result "wsl2" "missing" "wsl.exe not found; would run 'wsl --install -d $WslDistro' (reboot likely required)"
            if ($Strict) { $script:Failed = $true }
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
        if ($Strict) { $script:Failed = $true }
    } elseif (-not (Test-Admin)) {
        Add-Result "wsl2" "action-required" "no WSL2 distribution and setup is not elevated; run 'wsl --install -d $WslDistro' as administrator, reboot if asked, launch $WslDistro once, then re-run WSM Setup"
        $script:ActionRequired = $true
    } else {
        Say "installing WSL2 with $WslDistro (this can require a reboot)"
        $env:WSL_UTF8 = "1"
        $out = & wsl.exe --install -d $WslDistro --no-launch 2>&1 | Out-String
        $code = $LASTEXITCODE
        if ($code -ne 0) {
            # Older wsl.exe has no --no-launch; retry the plain form.
            Say "wsl --install --no-launch failed (exit $code); retrying without --no-launch"
            $out = & wsl.exe --install -d $WslDistro 2>&1 | Out-String
            $code = $LASTEXITCODE
        }
        Write-Output $out
        $distrosAfter = Get-WslDistros
        if ($code -eq 3010 -or $out -match "restart|reboot") {
            $script:RebootRequired = $true
            Add-Result "wsl2" "reboot-required" "WSL2 install asked for a restart; setup will resume automatically after reboot and sign-in"
        } elseif ($distrosAfter -and $distrosAfter.Count -gt 0) {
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
function Test-RuntimePlaced {
    if (-not (Test-Path $qemuExe)) { return "qemu-system-x86_64.exe not placed at $qemuExe" }
    if (-not (Test-Path $ctlExe)) { return "reims-ctl.exe not placed at $ctlExe" }
    # Same set the daemon's fresh-install preflight requires
    # (missing_reims_runtime_assets): setup must not report the
    # runtime present/installed and then fail Stage 1 preflight.
    if (-not (Test-Path $installToml)) { return "runtime install record not placed at $installToml" }
    $accel = (& $qemuExe -accel help 2>$null) -join "`n"
    if ($accel -notmatch "(?m)^whpx$") { return "placed QEMU has no whpx accelerator" }
    $devices = (& cmd /c "`"$qemuExe`" -device help" 2>$null) -join "`n"
    if ($devices -notmatch "reims-graphics-pci") {
        return "placed QEMU has no reims-graphics-pci device (stock QEMU?)"
    }
    return $null
}
if ($SkipRuntime) {
    Add-Result "qemu-runtime" "skipped" "skipped by request; build later with scripts\build-wsm-runtime.ps1 or re-run WSM Setup"
} else {
    $problem = Test-RuntimePlaced
    if (-not $problem) {
        Add-Result "qemu-runtime" "present" "custom QEMU with whpx + reims-graphics-pci at $qemuExe"
    } elseif ($script:NoChange) {
        Add-Result "qemu-runtime" "missing" "$problem; would clone $ReimsRepo at $ReimsRef and build via scripts\build-wsm-runtime.ps1 (MSYS2 CLANG64; ~20 GB peak, 30 GB free required)"
        if ($Strict) { $script:Failed = $true }
    } else {
        Say "building the WSM runtime (reims-vgpu + custom QEMU): $problem"
        $checkout = Join-Path $WsmRoot "upstream\reims-vgpu"
        $buildScript = Join-Path $InstallDir "scripts\build-wsm-runtime.ps1"
        if (-not (Test-Path $buildScript)) {
            # Source-tree layout fallback.
            $buildScript = Join-Path $PSScriptRoot "build-wsm-runtime.ps1"
        }
        try {
            if (-not (Test-Path (Join-Path $checkout "scripts\install-ctl.sh"))) {
                if (-not (Get-Command git.exe -ErrorAction SilentlyContinue)) {
                    if (Get-Command winget.exe -ErrorAction SilentlyContinue) {
                        Say "installing Git with winget (Git.Git)"
                        winget install --id Git.Git -e --accept-source-agreements `
                            --accept-package-agreements --silent
                        Refresh-Path
                    }
                }
                if (-not (Get-Command git.exe -ErrorAction SilentlyContinue)) {
                    throw "git.exe is missing and could not be installed; install Git, then re-run WSM Setup"
                }
                New-Item -ItemType Directory -Force -Path (Split-Path $checkout) | Out-Null
                Say "cloning $ReimsRepo into $checkout"
                & git.exe clone $ReimsRepo $checkout
                if ($LASTEXITCODE -ne 0) { throw "git clone failed (exit $LASTEXITCODE)" }
                & git.exe -C $checkout checkout $ReimsRef
                if ($LASTEXITCODE -ne 0) { throw "git checkout $ReimsRef failed (exit $LASTEXITCODE)" }
            } else {
                $head = (& git.exe -C $checkout rev-parse HEAD 2>$null)
                if ($head -and $head.Trim() -ne $ReimsRef) {
                    Say "existing reims-vgpu checkout at $($head.Trim()) kept as-is (pinned reference is $ReimsRef; not overwriting an existing checkout)"
                }
            }
            & $buildScript -WsmRoot $WsmRoot -ReimsCheckout $checkout
            $problem = Test-RuntimePlaced
            if ($problem) { throw $problem }
            Add-Result "qemu-runtime" "installed" "custom QEMU with whpx + reims-graphics-pci at $qemuExe"
        } catch {
            Add-Result "qemu-runtime" "failed" "$($_.Exception.Message) -- re-run WSM Setup to retry; the clone/build resumes from $checkout"
            $script:Failed = $true
        }
    }
}

# Shared install-exe candidate list (parity item 235, audit B-D8):
# the desktop shortcut searched build-tree layouts the doctor probe
# did not, so a source-tree setup created the shortcut but skipped
# doctor as "lsm.exe not found". One list for every exe lookup.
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
            $resumeArgs = "-InstallDir `"$InstallDir`" -Resume"
            if ($SkipDependencies) { $resumeArgs += " -SkipDependencies" }
            if ($SkipWhpx) { $resumeArgs += " -SkipWhpx" }
            if ($SkipWsl) { $resumeArgs += " -SkipWsl" }
            if ($SkipRuntime) { $resumeArgs += " -SkipRuntime" }
            if ($SkipDesktopShortcut) { $resumeArgs += " -SkipDesktopShortcut" }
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
    $summary | ConvertTo-Json -Depth 4 |
        Set-Content -Path (Join-Path $WsmRoot "setup-status.json") -Encoding UTF8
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
