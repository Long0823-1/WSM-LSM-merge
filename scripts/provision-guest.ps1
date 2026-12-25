# WSM guest provisioner: uses the locally built reims-ctl to fetch
# macOS directly from Apple's servers (no Apple binaries are
# redistributed with WSM), and optionally deploys the guest agent
# into the running guest over SSH.
# Default root %LOCALAPPDATA%\LSM and the runtime\reims-ctl layout
# are compatibility names kept for existing installs; -WsmRoot,
# %WSM_ROOT%, or compat %LSM_ROOT% selects another root.
param(
    [string]$VmName = "lsm-default",
    [string]$MacOsVersion = "tahoe",
    [string]$WsmRoot = "",
    [switch]$DeployAgent,
    [string]$GuestUser = "user",
    [int]$SshPort = 2222
)
$ErrorActionPreference = 'Stop'

if ($WsmRoot -eq "") {
    if ($env:WSM_ROOT) { $WsmRoot = $env:WSM_ROOT }
    elseif ($env:LSM_ROOT) { $WsmRoot = $env:LSM_ROOT }  # compatibility alias
    else { $WsmRoot = Join-Path $env:LOCALAPPDATA "LSM" }  # compatibility default
}

if ($DeployAgent) {
    $agentSrc = Join-Path (Split-Path -Parent $PSScriptRoot) "src\lsm-guest-agent"
    Write-Host "==> Deploying guest agent to guest ($GuestUser@127.0.0.1:$SshPort)..."
    scp -P $SshPort -o StrictHostKeyChecking=no `
        (Join-Path $agentSrc "lsm_guest_agent.m") `
        (Join-Path $agentSrc "com.lsm.guestagent.plist") `
        (Join-Path $agentSrc "install-in-guest.sh") `
        "${GuestUser}@127.0.0.1:/tmp/"
    ssh -p $SshPort -o StrictHostKeyChecking=no "${GuestUser}@127.0.0.1" "chmod +x /tmp/install-in-guest.sh && /tmp/install-in-guest.sh"
    Write-Host "==> Guest agent deployed and running!"
    exit 0
}

$reimsCtl = Join-Path $WsmRoot "cache\cargo\bin\reims-ctl.exe"
if (-not (Test-Path $reimsCtl)) {
    $cmd = Get-Command reims-ctl -ErrorAction SilentlyContinue
    if ($cmd) { $reimsCtl = $cmd.Source }
    else { throw "reims-ctl not found under $WsmRoot. Run scripts\build-wsm-runtime.ps1 first." }
}

$env:XDG_DATA_HOME = Join-Path $WsmRoot "runtime"
$env:XDG_CACHE_HOME = Join-Path $WsmRoot "cache"
Write-Host "==> Provisioning macOS ($MacOsVersion) VM '$VmName' into $WsmRoot\runtime via reims-ctl..."
& $reimsCtl create $VmName --macos $MacOsVersion --start
