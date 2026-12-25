# WSM guest provisioner: uses the locally built reims-ctl to fetch
# macOS directly from Apple's servers (no Apple binaries are
# redistributed with WSM), and optionally deploys the guest agent
# into the running guest over SSH.
# Default root %LOCALAPPDATA%\LSM and the runtime\reims-ctl layout
# are compatibility names kept for existing installs; -WsmRoot,
# %WSM_ROOT%, or compat %LSM_ROOT% selects another root.
#
# Parity item 51: this script used to hardcode the VM
# (lsm-default), the guest account ("user", which no install
# creates), and the SSH port (2222), and its -DeployAgent path
# looked for the agent sources in a source checkout layout
# (src\lsm-guest-agent) that the installed payload does not have
# (share\lsm\guest-agent), then reported success even when scp/ssh
# failed. It now resolves the VM, account, and port exactly like
# the daemon/CLI, finds the agent in the installed layout first,
# checks every native exit code, and applies the daemon's
# reims-ctl registry isolation decision. -Check prints the
# resolved values and changes nothing.
#
# ASCII only on purpose: Windows PowerShell 5.1 misreads BOM-less
# UTF-8 scripts.
param(
    [string]$VmName = "",
    [string]$MacOsVersion = "tahoe",
    [string]$WsmRoot = "",
    [switch]$DeployAgent,
    [string]$GuestUser = "",
    [int]$SshPort = 0,
    [switch]$Check
)
$ErrorActionPreference = 'Stop'

# Windows environment naming: WSM_* is primary and LSM_* the
# compatibility alias, like every other Windows setting. Empty
# counts as unset.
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
# Same name rules as the daemon/CLI resolve_vm_name()
# (valid_vm_name_windows in lsm/paths.hpp).
function Test-VmName($name) {
    if (-not $name -or $name.Length -gt 63) { return $false }
    if ($name.StartsWith("-") -or $name.StartsWith(".")) { return $false }
    if ($name.Contains("..")) { return $false }
    return ($name -match '^[A-Za-z0-9._-]+$')
}
# Same charset as valid_guest_username (lsm/guest_user.hpp): safe to
# interpolate into an ssh target.
function Test-GuestUser($name) {
    if (-not $name -or $name.Length -gt 64) { return $false }
    return ($name -match '^[A-Za-z0-9._-]+$')
}
function Get-KvValue($file, $key) {
    if (-not (Test-Path $file)) { return "" }
    foreach ($line in [IO.File]::ReadAllLines($file)) {
        if ($line.StartsWith("$key=")) {
            return $line.Substring($key.Length + 1).Trim()
        }
    }
    return ""
}

$WsmRoot = Resolve-WsmRoot $WsmRoot

# Resolve the VM exactly like the daemon/CLI (parity items 48/50):
# an explicit -VmName wins (invalid is an error, never a silent
# retarget), then WSM_VM_NAME / LSM_VM_NAME (invalid falls back to
# the compatibility default), then the persisted Manager selection
# (runtime\config\selected-vm, when it names an existing VM
# folder), then lsm-default.
if ($VmName -ne "") {
    if (-not (Test-VmName $VmName)) { throw "invalid VM name: $VmName" }
} else {
    $envVm = Env-First "WSM_VM_NAME" "LSM_VM_NAME"
    if ($envVm) {
        $VmName = if (Test-VmName $envVm) { $envVm } else { "lsm-default" }
    } else {
        $VmName = "lsm-default"
        $selectedFile = Join-Path $WsmRoot "runtime\config\selected-vm"
        if (Test-Path $selectedFile) {
            $selected = ([IO.File]::ReadAllText($selectedFile)).Trim()
            if ((Test-VmName $selected) -and
                (Test-Path (Join-Path $WsmRoot "runtime\reims-ctl\vms\$selected") -PathType Container)) {
                $VmName = $selected
            }
        }
    }
}

# Resolve the guest account like resolve_guest_user
# (lsm/guest_user.hpp): an explicit -GuestUser wins (invalid is an
# error), then the account recorded for this VM
# (runtime\config\guest-ssh-<vm>.conf; the legacy unscoped
# guest-ssh.conf only when its vm= names this VM), then a fresh
# install's recorded username, then the historical fixed Windows
# runtime account "lsm". The old hardcoded "user" is an account no
# install creates.
if ($GuestUser -ne "") {
    if (-not (Test-GuestUser $GuestUser)) {
        throw "invalid guest user: $GuestUser"
    }
} else {
    $GuestUser = "lsm"
    $configDir = Join-Path $WsmRoot "runtime\config"
    $recorded = ""
    $scoped = Join-Path $configDir "guest-ssh-$VmName.conf"
    $scopedVm = Get-KvValue $scoped "vm"
    if (-not $scopedVm -or $scopedVm -eq $VmName) {
        $recorded = Get-KvValue $scoped "user"
        if (-not (Test-GuestUser $recorded)) {
            $target = Get-KvValue $scoped "target"
            $at = $target.IndexOf("@")
            $recorded = if ($at -gt 0) { $target.Substring(0, $at) } else { "" }
        }
    }
    if (-not (Test-GuestUser $recorded)) {
        $legacy = Join-Path $configDir "guest-ssh.conf"
        if ((Get-KvValue $legacy "vm") -eq $VmName) {
            $recorded = Get-KvValue $legacy "user"
            if (-not (Test-GuestUser $recorded)) {
                $target = Get-KvValue $legacy "target"
                $at = $target.IndexOf("@")
                $recorded = if ($at -gt 0) { $target.Substring(0, $at) } else { "" }
            }
        }
    }
    if (-not (Test-GuestUser $recorded)) {
        $safeVm = $VmName -replace '[^A-Za-z0-9._-]', '_'
        $state = Join-Path $configDir "fresh-install-$safeVm.state"
        if ((Get-KvValue $state "origin") -eq "fresh") {
            $recorded = Get-KvValue $state "username"
        }
    }
    if (Test-GuestUser $recorded) { $GuestUser = $recorded }
}

# Resolve the SSH port like the CLI (parity item 46): an explicit
# -SshPort wins, then a valid WSM_SSH_PORT / LSM_SSH_PORT, then the
# served VM's vm.toml ssh_port (the forward moves when 2222 is
# taken), then 2222.
if ($SshPort -ne 0) {
    if ($SshPort -lt 1 -or $SshPort -gt 65535) {
        throw "invalid SSH port: $SshPort"
    }
} else {
    $SshPort = 2222
    $envPort = Env-First "WSM_SSH_PORT" "LSM_SSH_PORT"
    $parsed = 0
    if ($envPort -and [int]::TryParse($envPort, [ref]$parsed) -and
        $parsed -ge 1 -and $parsed -le 65535) {
        $SshPort = $parsed
    } else {
        $vmToml = Join-Path $WsmRoot "runtime\reims-ctl\vms\$VmName\vm.toml"
        if (Test-Path $vmToml) {
            foreach ($line in [IO.File]::ReadAllLines($vmToml)) {
                if ($line -match '^\s*ssh_port\s*=\s*(\d+)\s*$') {
                    $tomlPort = [int]$Matches[1]
                    if ($tomlPort -ge 1 -and $tomlPort -le 65535) {
                        $SshPort = $tomlPort
                    }
                    break
                }
            }
        }
    }
}

function Find-AgentDir {
    # Installed layout first (share\lsm\guest-agent beside the
    # scripts folder), then a source checkout
    # (src\lsm-guest-agent). The old script only knew the checkout
    # layout, so -DeployAgent from an installed copy always failed
    # to find its files.
    $installRoot = Split-Path -Parent $PSScriptRoot
    foreach ($candidate in (Join-Path $installRoot "share\lsm\guest-agent"),
                           (Join-Path $WsmRoot "share\lsm\guest-agent"),
                           (Join-Path $installRoot "src\lsm-guest-agent")) {
        if ((Test-Path (Join-Path $candidate "lsm_guest_agent.m")) -and
            (Test-Path (Join-Path $candidate "com.lsm.guestagent.plist")) -and
            (Test-Path (Join-Path $candidate "install-in-guest.sh"))) {
            return $candidate
        }
    }
    return ""
}

function Find-ReimsCtl {
    # Same overrides and locations as agent-iso.ps1 (parity item
    # 50): WSM_* primary, LSM_* alias, then the runtime layouts,
    # then PATH.
    foreach ($name in "WSM_RUNTIME_CTL", "LSM_RUNTIME_CTL",
                      "WSM_REIMS_CTL", "LSM_REIMS_CTL") {
        $v = [Environment]::GetEnvironmentVariable($name)
        if ($v -and (Test-Path $v)) { return $v }
    }
    foreach ($candidate in (Join-Path $WsmRoot "cache\cargo\bin\reims-ctl.exe"),
                           (Join-Path $WsmRoot "runtime\reims-ctl\bin\reims-ctl.exe"),
                           (Join-Path $WsmRoot "bin\reims-ctl.exe")) {
        if (Test-Path $candidate) { return $candidate }
    }
    $cmd = Get-Command reims-ctl -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    return ""
}

# The daemon's registry isolation decision (parity item 47,
# lsm/reims_registry.hpp): an explicit REIMS_CTL_CONFIG_DIR wins;
# an existing installation (any VM folder holding vm.toml) stays
# on reims-ctl's shared registry; a root with no VM yet (or one
# already isolated) uses runtime\config\reims-ctl under the root.
# This script used to set neither, so a VM it created could land
# in a registry the daemon never looks at.
function Get-RegistryDir {
    if ($env:REIMS_CTL_CONFIG_DIR) { return $env:REIMS_CTL_CONFIG_DIR }
    $isolated = Join-Path $WsmRoot "runtime\config\reims-ctl"
    if (Test-Path $isolated -PathType Container) { return $isolated }
    $vmsDir = Join-Path $WsmRoot "runtime\reims-ctl\vms"
    if (Test-Path $vmsDir -PathType Container) {
        foreach ($vmDir in Get-ChildItem $vmsDir -Directory) {
            if (Test-Path (Join-Path $vmDir.FullName "vm.toml")) {
                return ""
            }
        }
    }
    return $isolated
}

if ($Check) {
    $agentDir = Find-AgentDir
    $reimsCtl = Find-ReimsCtl
    $registry = Get-RegistryDir
    Write-Host "vm: $VmName"
    Write-Host "root: $WsmRoot"
    Write-Host "guest_user: $GuestUser"
    Write-Host "ssh_port: $SshPort"
    Write-Host "agent_dir: $(if ($agentDir) { $agentDir } else { '(missing)' })"
    Write-Host "reims_ctl: $(if ($reimsCtl) { $reimsCtl } else { '(missing)' })"
    Write-Host "registry: $(if ($registry) { $registry } else { '(shared)' })"
    exit 0
}

if ($DeployAgent) {
    $agentSrc = Find-AgentDir
    if (-not $agentSrc) {
        throw "guest-agent files not found (looked in share\lsm\guest-agent and src\lsm-guest-agent); reinstall WSM."
    }
    foreach ($tool in "scp", "ssh") {
        if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
            throw "$tool not found. Install the Windows OpenSSH client (Settings > Apps > Optional features) and retry."
        }
    }
    Write-Host "==> Deploying guest agent to guest ($GuestUser@127.0.0.1:$SshPort, VM '$VmName')..."
    & scp -P $SshPort -o StrictHostKeyChecking=no `
        (Join-Path $agentSrc "lsm_guest_agent.m") `
        (Join-Path $agentSrc "com.lsm.guestagent.plist") `
        (Join-Path $agentSrc "install-in-guest.sh") `
        "${GuestUser}@127.0.0.1:/tmp/"
    if ($LASTEXITCODE -ne 0) {
        throw "scp to the guest failed (exit $LASTEXITCODE); is VM '$VmName' running with Remote Login on?"
    }
    & ssh -p $SshPort -o StrictHostKeyChecking=no "${GuestUser}@127.0.0.1" "chmod +x /tmp/install-in-guest.sh && /tmp/install-in-guest.sh"
    if ($LASTEXITCODE -ne 0) {
        throw "in-guest agent install failed (exit $LASTEXITCODE)."
    }
    Write-Host "==> Guest agent deployed and running!"
    exit 0
}

if ($MacOsVersion -notmatch '^[A-Za-z0-9._-]+$') {
    throw "invalid macOS version: $MacOsVersion"
}
$reimsCtl = Find-ReimsCtl
if (-not $reimsCtl) {
    throw "reims-ctl not found under $WsmRoot. Run scripts\build-wsm-runtime.ps1 first."
}

$env:XDG_DATA_HOME = Join-Path $WsmRoot "runtime"
$env:XDG_CACHE_HOME = Join-Path $WsmRoot "cache"
$env:XDG_CONFIG_HOME = Join-Path $WsmRoot "xdg-config"
$registry = Get-RegistryDir
if ($registry) {
    New-Item -ItemType Directory -Force -Path $registry | Out-Null
    $env:REIMS_CTL_CONFIG_DIR = $registry
}
Write-Host "==> Provisioning macOS ($MacOsVersion) VM '$VmName' into $WsmRoot\runtime via reims-ctl..."
& $reimsCtl create $VmName --macos $MacOsVersion --start
if ($LASTEXITCODE -ne 0) {
    throw "reims-ctl create failed (exit $LASTEXITCODE)."
}
