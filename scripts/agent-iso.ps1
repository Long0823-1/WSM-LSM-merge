# WSM guest-agent ISO for imported macOS disks (Windows native).
#   agent-iso.ps1 build|mount|unmount|status [-Root DIR] [-Vm NAME] [-Share DIR]
#
# This is the Windows-native (PowerShell) replacement for the Linux
# packaging/linux/agent-iso.sh host script: no WSL2, no POSIX shell on
# the Windows host. The ISO is built with IMAPI2FS, which ships with
# Windows. The payload inside the ISO still contains guest-side shell
# scripts (install-in-guest-linux.sh, install.command, ...): those run
# inside macOS, where sh is correct, and stay sh.
#
# The ISO carries the prebuilt lsm-guest-agent, LaunchAgent, session
# policy and an installer. macOS never auto-runs ISO content:
# installation runs either over SSH (lsm guest-agent install, once the
# guest is booted and Remote Login is on) or by double-clicking
# install.command in Finder (one explicit action). Building/mounting
# the ISO is automatic; running the installer inside macOS is not, and
# this script says so.
#
# Safety properties (same as the Linux script):
#  - build writes a unique temporary ISO in the target directory and
#    publishes it with a rename; a failed build never clobbers or
#    truncates the previous ISO and leaves no temporaries behind.
#  - a sidecar manifest records the SHA-256 of every input; mount and
#    status detect a stale ISO (inputs changed since the build) and
#    mount rebuilds instead of silently reusing it.
#  - mount/unmount are idempotent: repeating them is a no-op success.
#
# ASCII only on purpose: Windows PowerShell 5.1 misreads BOM-less
# UTF-8 scripts. Generated guest files are written as UTF-8 without
# BOM with LF line endings, as macOS expects.
param(
    [Parameter(Position = 0)]
    [ValidateSet("build", "mount", "unmount", "status")]
    [string]$Action = "status",
    [string]$Root = "",
    [string]$Vm = "",
    [string]$Share = ""
)
$ErrorActionPreference = "Stop"

# Windows environment naming (parity items 49-50): WSM_* is primary
# and LSM_* the compatibility alias, like every other Windows
# setting. Empty counts as unset.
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

$Root = Resolve-WsmRoot $Root
# Resolve the VM exactly like the daemon/CLI (parity item 50): an
# explicit -Vm wins (invalid is an error, never a silent retarget),
# then WSM_VM_NAME / LSM_VM_NAME (invalid falls back to the
# compatibility default, as resolve_vm_name does), then the
# persisted Manager selection (runtime\config\selected-vm, when it
# names an existing VM folder), then lsm-default. This script used
# to ignore selected-vm, so running it directly after selecting
# another VM mounted/ejected/reported lsm-default instead.
if ($Vm -ne "") {
    if (-not (Test-VmName $Vm)) { throw "invalid VM name: $Vm" }
} else {
    $envVm = Env-First "WSM_VM_NAME" "LSM_VM_NAME"
    if ($envVm) {
        $Vm = if (Test-VmName $envVm) { $envVm } else { "lsm-default" }
    } else {
        $Vm = "lsm-default"
        $selectedFile = Join-Path $Root "runtime\config\selected-vm"
        if (Test-Path $selectedFile) {
            $selected = ([IO.File]::ReadAllText($selectedFile)).Trim()
            if ((Test-VmName $selected) -and
                (Test-Path (Join-Path $Root "runtime\reims-ctl\vms\$selected") -PathType Container)) {
                $Vm = $selected
            }
        }
    }
}
$Iso = Join-Path $Root "agent\lsm-guest-agent.iso"
$Manifest = "$Iso.manifest"
if ($Share -eq "") {
    $envShare = Env-First "WSM_AGENT_SHARE" "LSM_AGENT_SHARE"
    if ($envShare) {
        $Share = $envShare
    } elseif (Test-Path (Join-Path $PSScriptRoot "guest-agent\lsm-guest-agent")) {
        # Installed layout: <install>\share\lsm\agent-iso.ps1 beside
        # guest-agent\ and guest\.
        $Share = $PSScriptRoot
    } elseif (Test-Path (Join-Path (Split-Path $PSScriptRoot -Parent) "share\lsm\guest-agent\lsm-guest-agent")) {
        # Installed layout: <install>\scripts\agent-iso.ps1.
        $Share = Join-Path (Split-Path $PSScriptRoot -Parent) "share\lsm"
    } else {
        $Share = $PSScriptRoot
    }
}

# reims-ctl locates VMs under XDG_DATA_HOME and its registry under
# XDG_CONFIG_HOME; WSM keeps both inside the data root. Set them
# explicitly so a stale daemon environment cannot point elsewhere.
$env:XDG_DATA_HOME = Join-Path $Root "runtime"
$env:XDG_CACHE_HOME = Join-Path $Root "cache"
$env:XDG_CONFIG_HOME = Join-Path $Root "xdg-config"

function Get-Sha256Hex($path) {
    # .NET directly, not Get-FileHash: cmdlet autoload depends on
    # PSModulePath, which a parent pwsh process can poison for
    # Windows PowerShell 5.1 children (observed in CI).
    $sha = [Security.Cryptography.SHA256]::Create()
    $stream = [IO.File]::OpenRead($path)
    try {
        return ([BitConverter]::ToString($sha.ComputeHash($stream)) -replace "-", "").ToLower()
    } finally {
        $stream.Dispose()
        $sha.Dispose()
    }
}

function Find-ReimsCtl {
    # WSM_* primary, LSM_* alias (parity item 50); these overrides
    # used to be read under the LSM_* spelling only.
    foreach ($name in "WSM_RUNTIME_CTL", "LSM_RUNTIME_CTL",
                      "WSM_REIMS_CTL", "LSM_REIMS_CTL") {
        $v = [Environment]::GetEnvironmentVariable($name)
        if ($v -and (Test-Path $v)) { return $v }
    }
    foreach ($candidate in (Join-Path $Root "cache\cargo\bin\reims-ctl.exe"),
                           (Join-Path $Root "runtime\reims-ctl\bin\reims-ctl.exe"),
                           (Join-Path $Root "bin\reims-ctl.exe")) {
        if (Test-Path $candidate) { return $candidate }
    }
    $cmd = Get-Command reims-ctl.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    return ""
}
$Reims = Find-ReimsCtl

# Register this VM folder if the registry is missing it (for example
# after importing/copying a VM folder by hand). Forward slashes keep
# the TOML basic string valid without escaping; Windows path APIs and
# reims-ctl accept them.
function Register-Vm {
    $vmDir = Join-Path $Root "runtime\reims-ctl\vms\$Vm"
    if (-not (Test-Path (Join-Path $vmDir "vm.toml"))) { return }
    $registry = Join-Path $env:XDG_CONFIG_HOME "reims-ctl\vms.toml"
    New-Item -ItemType Directory -Force -Path (Split-Path $registry) | Out-Null
    if (-not (Test-Path $registry)) { New-Item -ItemType File -Path $registry | Out-Null }
    $dirToml = $vmDir -replace "\\", "/"
    $existing = [IO.File]::ReadAllText($registry)
    if ($existing.Contains('"' + $dirToml + '"')) { return }
    $entry = "[[vm]]`nname = `"$Vm`"`ndir = `"$dirToml`"`n"
    [IO.File]::AppendAllText($registry, $entry)
}
Register-Vm

function Require-Reims {
    if ($Reims -and (Test-Path $Reims)) { return $true }
    [Console]::Error.WriteLine("WSM runtime component is missing in $Root. Re-run WSM Setup, or import the VM from its WSM root so the runtime assets are carried over, then try again.")
    return $false
}

# Input files whose content ends up on the ISO (relative to $Share).
$Inputs = @(
    "guest-agent\lsm-guest-agent",
    "guest-agent\lsm-guest-agent-legacy",
    "guest-agent\com.lsm.guestagent.plist",
    "guest-agent\lsm-session-policy.sh",
    "guest-agent\install-in-guest-linux.sh",
    "guest-agent\lsm_guest_agent.m",
    "guest-agent\lsm-tcc-grant.sh",
    "guest-agent\lsm-offline-repair.sh",
    "guest\lsm-arm64-fixer.sh",
    "guest\lsm-arm64-preparer.py",
    "guest\lsm-arm64-watcher.py",
    "guest\lsm_arm64_common.py",
    "guest\install-arm64-preparer.sh",
    "guest-agent\lsm-arm64-launcher",
    "guest-agent\hao-embed-toolchain.tar.gz",
    "guest-agent\Info.plist",
    "guest-agent\lsm.png",
    "VERSION"
)

# Manifest of the current inputs; missing optional files are recorded
# as absent so their later appearance also marks the ISO stale. The
# generated installer texts are part of the ISO too, so this script's
# own hash is included (an ISO built by the Linux .sh therefore reads
# as stale here and is rebuilt, which is the safe direction).
function Get-CurrentManifest {
    $lines = @()
    foreach ($f in $Inputs) {
        $full = Join-Path $Share $f
        $rel = $f -replace "\\", "/"
        if (Test-Path $full) {
            $hash = Get-Sha256Hex $full
            $lines += "$hash  $rel"
        } else {
            $lines += "absent  $rel"
        }
    }
    $selfHash = Get-Sha256Hex $PSCommandPath
    $lines += "$selfHash  agent-iso.ps1"
    return ($lines -join "`n") + "`n"
}

# fresh | stale | not-built
function Get-IsoState {
    if (-not (Test-Path $Iso)) { return "not-built" }
    if (-not (Test-Path $Manifest)) { return "stale" }
    $saved = [IO.File]::ReadAllText($Manifest) -replace "`r`n", "`n"
    if ((Get-CurrentManifest) -eq $saved) { return "fresh" }
    return "stale"
}

function Write-GuestText($path, $text) {
    # Guest-side files: UTF-8, LF endings, no BOM.
    [IO.File]::WriteAllText($path, ($text -replace "`r`n", "`n"),
        (New-Object Text.UTF8Encoding($false)))
}

function Build-Iso {
    if (-not (Test-Path (Join-Path $Share "guest-agent\lsm-guest-agent"))) {
        [Console]::Error.WriteLine("prebuilt lsm-guest-agent not found in $Share\guest-agent")
        exit 1
    }
    foreach ($f in "com.lsm.guestagent.plist", "lsm-session-policy.sh",
                   "lsm-tcc-grant.sh", "install-in-guest-linux.sh") {
        if (-not (Test-Path (Join-Path $Share "guest-agent\$f"))) {
            [Console]::Error.WriteLine("guest-agent file not found: $Share\guest-agent\$f")
            exit 1
        }
    }
    $agentDir = Join-Path $Root "agent"
    New-Item -ItemType Directory -Force -Path $agentDir | Out-Null
    $stage = Join-Path $env:TEMP ("wsm-agent-iso-" + [Guid]::NewGuid().ToString("N"))
    $tmpIso = Join-Path $agentDir (".lsm-guest-agent.iso.tmp." + [Guid]::NewGuid().ToString("N"))
    $tmpManifest = "$tmpIso.manifest"
    try {
        $payloadDir = Join-Path $stage "LSM Guest Agent"
        New-Item -ItemType Directory -Force -Path $payloadDir | Out-Null
        foreach ($f in $Inputs) {
            if ($f -eq "VERSION") { continue }
            $full = Join-Path $Share $f
            if (Test-Path $full) {
                Copy-Item $full (Join-Path $payloadDir (Split-Path $f -Leaf)) -Force
            }
        }
        $version = "dev"
        $versionFile = Join-Path $Share "VERSION"
        if (Test-Path $versionFile) { $version = ([IO.File]::ReadAllText($versionFile)).Trim() }
        $built = (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ")
        Write-GuestText (Join-Path $payloadDir "VERSION.txt") `
            "Windows Subsystem for macOS guest agent`nversion: $version`nbuilt: $built`n"
        Write-GuestText (Join-Path $stage "install.command") @'
#!/bin/sh
# WSM guest agent installer (imported macOS). Idempotent: safe to re-run.
set -eu
DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
sh "$DIR/LSM Guest Agent/install-in-guest-linux.sh"
echo "Enabling auto-login / sleep suppression (sudo prompt may follow)..."
sh "$HOME/.local/share/lsm/lsm-session-policy.sh" enable || true
echo "Done. The installer above reports screen_recording_grant=granted or"
echo "needs_user. The grant covers Screen Recording, Accessibility and"
echo "PostEvent (mouse/keyboard input) for the same agent identity"
echo "(com.lsm.guestagent) that fresh installs use. If needs_user, either"
echo "run 'lsm guest-agent install' on the Windows host (SSH; grants"
echo "automatically via one temporary csr-active-config=0x02 boot,"
echo "restored afterwards) or allow lsm-guest-agent in System Settings >"
echo "Privacy & Security > Screen & System Audio Recording and Accessibility."
echo "Then use Refresh apps in the WSM Manager to fetch the installed"
echo "app list and icons."
'@
        Write-GuestText (Join-Path $stage "README.txt") @'
Windows Subsystem for macOS - guest agent for imported macOS.
Double-click install.command, or let WSM install over SSH
(lsm guest-agent install, after enabling Remote Login in macOS).
macOS does not auto-run ISO content, so one of those two actions is needed.
The installer grants Screen Recording, Accessibility and PostEvent for
lsm-guest-agent (com.lsm.guestagent), enables auto-login and sleep
suppression, and matches the agent version fresh installs receive.
'@
        # Build into the temporary file, never directly over $Iso.
        # IMAPI2FS ships with Windows; ISO9660+Joliet is what macOS
        # mounts for the LSM_AGENT volume. Note: Joliet carries no
        # Unix execute bit, so if install.command does not launch by
        # double-click, run it from Terminal with: sh install.command
        # (the SSH route is unaffected). Recorded as unverified in
        # docs/WINDOWS.md until tested on real hardware.
        if (-not ("WsmIsoWriter" -as [type])) {
            Add-Type -TypeDefinition @'
using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
public static class WsmIsoWriter {
    public static void Write(object stream, string path) {
        var istream = (IStream)stream;
        using (var fs = File.Create(path)) {
            byte[] buffer = new byte[65536];
            IntPtr readPtr = Marshal.AllocHGlobal(4);
            try {
                while (true) {
                    istream.Read(buffer, buffer.Length, readPtr);
                    int read = Marshal.ReadInt32(readPtr);
                    if (read <= 0) break;
                    fs.Write(buffer, 0, read);
                }
            } finally {
                Marshal.FreeHGlobal(readPtr);
            }
        }
    }
}
'@
        }
        $fsi = New-Object -ComObject IMAPI2FS.MsftFileSystemImage
        $fsi.FileSystemsToCreate = 3  # ISO9660 + Joliet
        $fsi.VolumeName = "LSM_AGENT"
        $fsi.Root.AddTree($stage, $false)
        $result = $fsi.CreateResultImage()
        [WsmIsoWriter]::Write($result.ImageStream, $tmpIso)
        if (-not (Test-Path $tmpIso) -or (Get-Item $tmpIso).Length -eq 0) {
            [Console]::Error.WriteLine("ISO build produced an empty file")
            exit 1
        }
        [IO.File]::WriteAllText($tmpManifest, (Get-CurrentManifest))
        # Publish: readers see the old or the new ISO, never a partial
        # one. Manifest second: a crash between the two leaves the ISO
        # marked stale, which forces a rebuild rather than stale reuse.
        Move-Item $tmpIso $Iso -Force
        Move-Item $tmpManifest $Manifest -Force
        Write-Output "built $Iso"
    } finally {
        Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
        Remove-Item $tmpIso, $tmpManifest -Force -ErrorAction SilentlyContinue
    }
}

# mounted | not-mounted | unknown (reims-ctl unavailable / VM not found)
function Get-MountState {
    if (-not $Reims -or -not (Test-Path $Reims)) { return "unknown" }
    try { $show = & $Reims show $Vm 2>$null | Out-String }
    catch { return "unknown" }
    if ($LASTEXITCODE -ne 0) { return "unknown" }
    if ($show -match "lsm-guest-agent\.iso") { return "mounted" }
    return "not-mounted"
}

# reims-ctl insert replaces vm.toml installer= with the ISO path,
# displacing whatever installer image was configured before. Remember
# it on mount and put it back on unmount.
$SavedInstallerFile = Join-Path $Root "agent\installer-before-agent-iso.$Vm"
function Get-CurrentInstaller {
    $toml = Join-Path $Root "runtime\reims-ctl\vms\$Vm\vm.toml"
    if (-not (Test-Path $toml)) { return "" }
    foreach ($line in [IO.File]::ReadAllLines($toml)) {
        if ($line -match '^\s*installer\s*=\s*"(.*)"\s*$') {
            return ($Matches[1] -replace "\\\\", "\")
        }
    }
    return ""
}
function Remember-Installer {
    if (Test-Path $SavedInstallerFile) { return }
    $cur = Get-CurrentInstaller
    if ($cur -eq "" -or $cur -match "lsm-guest-agent\.iso") { return }
    New-Item -ItemType Directory -Force -Path (Split-Path $SavedInstallerFile) | Out-Null
    [IO.File]::WriteAllText($SavedInstallerFile, $cur + "`n")
    Write-Output "remembered previous installer for restore on unmount: $cur"
}
function Restore-Installer {
    if (-not (Test-Path $SavedInstallerFile)) { return $true }
    $saved = ([IO.File]::ReadAllText($SavedInstallerFile)).Trim()
    if ($saved -eq "" -or $saved -eq $Iso) {
        Remove-Item $SavedInstallerFile -Force
        return $true
    }
    & $Reims insert $Vm $saved
    if ($LASTEXITCODE -eq 0) {
        Remove-Item $SavedInstallerFile -Force
        # Write-Host (parity item 245): Restore-Installer's
        # $true/$false verdict is captured by its callers, so a
        # Write-Output here joined the return value and the line
        # was swallowed instead of shown.
        Write-Host "restored previous installer on ${Vm}: $saved (applies at next VM start)"
        return $true
    }
    [Console]::Error.WriteLine("failed to restore previous installer $saved on $Vm; kept $SavedInstallerFile for retry")
    return $false
}

function Mount-Iso {
    if (-not (Require-Reims)) { exit 1 }
    $state = Get-IsoState
    if ($state -ne "fresh") {
        Write-Output "agent ISO is $state; rebuilding before mount"
        Build-Iso
    }
    if ((Get-MountState) -eq "mounted") {
        Write-Output "agent ISO already mounted on $Vm (applies at next VM start)"
        return
    }
    Remember-Installer
    & $Reims insert $Vm $Iso
    if ($LASTEXITCODE -ne 0) {
        if ((Get-MountState) -eq "mounted") {
            Write-Output "agent ISO already mounted on $Vm (applies at next VM start)"
            return
        }
        [Console]::Error.WriteLine("failed to mount agent ISO on $Vm")
        exit 1
    }
    Write-Output "mounted $Iso on $Vm (applies at next VM start)"
    Write-Output "macOS does not auto-run the ISO. After the guest boots, either run"
    Write-Output "'lsm guest-agent install' (SSH; needs Remote Login + WSM_GUEST_SSH_TARGET)"
    Write-Output "or double-click install.command on the LSM_AGENT volume in Finder."
}

function Unmount-Iso {
    if (-not (Require-Reims)) { exit 1 }
    if ((Get-MountState) -eq "not-mounted") {
        Write-Output "agent ISO already ejected from $Vm"
        if (-not (Restore-Installer)) { exit 1 }
        return
    }
    & $Reims eject $Vm
    if ($LASTEXITCODE -ne 0) {
        if ((Get-MountState) -eq "not-mounted") {
            Write-Output "agent ISO already ejected from $Vm"
            if (-not (Restore-Installer)) { exit 1 }
            return
        }
        [Console]::Error.WriteLine("failed to eject agent ISO from $Vm")
        exit 1
    }
    Write-Output "ejected agent ISO from $Vm"
    if (-not (Restore-Installer)) { exit 1 }
}

function Status-Iso {
    $state = Get-IsoState
    Write-Output "iso: $Iso"
    Write-Output "state: $state"
    if ($state -eq "stale") {
        Write-Output "note: inputs changed since this ISO was built; 'mount' rebuilds it"
    }
    Write-Output "vm: $Vm"
    Write-Output "mounted: $(Get-MountState) (mount applies at next VM start)"
    if (Test-Path $SavedInstallerFile) {
        $saved = ([IO.File]::ReadAllText($SavedInstallerFile)).Trim()
        Write-Output "previous installer (restored on unmount): $saved"
    }
    Write-Output "auto-run in macOS: no (macOS never auto-runs ISO content)"
    Write-Output "install routes: 'lsm guest-agent install' over SSH (Remote Login +"
    Write-Output "  WSM_GUEST_SSH_TARGET), or double-click install.command on LSM_AGENT"
}

switch ($Action) {
    "build" { Build-Iso }
    "mount" { Mount-Iso }
    "unmount" { Unmount-Iso }
    "status" { Status-Iso }
}
