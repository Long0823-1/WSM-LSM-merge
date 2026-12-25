# Builds the WSM Windows installer (Inno Setup) from a Release build.
#
#   cmake -S . -B build\windows -A x64
#   cmake --build build\windows --config Release --parallel
#   powershell -ExecutionPolicy Bypass -File scripts\build-wsm-installer.ps1
#
# Stages the payload (bin\*.exe, ui\, scripts\, share\lsm\ guest and
# provisioning assets, brand icon, licenses), writes a SHA-256 payload
# manifest, then compiles packaging\windows\wsm.iss with ISCC into
# WSM-Setup-<version>-x64.exe. The custom QEMU / reims-vgpu runtime is
# not bundled (build peak ~20 GB); the installer's first-run setup
# acquires and builds it -- see scripts\wsm-first-run-setup.ps1 and
# docs\WINDOWS.md.
#
# Inno Setup 6 is required to compile (ISCC.exe). With -InstallInno it
# is installed via winget (JRSoftware.InnoSetup) where missing; CI
# installs it with Chocolatey instead. -StageOnly stops after staging
# and manifest generation, without needing Inno Setup.
#
# ASCII only on purpose: Windows PowerShell 5.1 misreads BOM-less
# UTF-8 scripts.
param(
    [string]$BuildDir = "",
    [string]$StageDir = "",
    [string]$OutputDir = "",
    [string]$Version = "",
    [string]$IsccPath = "",
    [switch]$StageOnly,
    [switch]$InstallInno
)
$ErrorActionPreference = "Stop"
function Say($m) { Write-Output "==> $m" }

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


$repo = Split-Path $PSScriptRoot -Parent
if ($StageDir -eq "") { $StageDir = Join-Path $repo "build\windows-installer\stage" }
if ($OutputDir -eq "") { $OutputDir = Join-Path $repo "build\windows-installer\out" }
$StageDir = [IO.Path]::GetFullPath($StageDir)
$OutputDir = [IO.Path]::GetFullPath($OutputDir)
# Refuse to clean anything that does not look like a staging folder.
if ($StageDir.Length -lt 12 -or $StageDir -eq [IO.Path]::GetPathRoot($StageDir)) {
    throw "refusing to use StageDir '$StageDir'"
}

# Single source of truth: kLsmVersion in version.hpp (what
# `lsm --version` prints, and what the Linux packaging already reads).
# The installer used to take the CMake project version instead, which
# had drifted (installer 0.2.8 vs lsm 0.3.35). Refuse to build when
# the copies disagree instead of shipping a mismatched installer.
$versionHeader = [IO.File]::ReadAllText(
    (Join-Path $repo "src\lsm-runtime\include\lsm\version.hpp"))
if ($versionHeader -match 'kLsmVersion\s*=\s*"([0-9]+\.[0-9]+\.[0-9]+)"') {
    $sourceVersion = $Matches[1]
} else {
    throw "could not parse kLsmVersion from src\lsm-runtime\include\lsm\version.hpp"
}
$cmake = [IO.File]::ReadAllText((Join-Path $repo "CMakeLists.txt"))
if ($cmake -match "project\(\s*LSM\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)") {
    if ($Matches[1] -ne $sourceVersion) {
        throw "version mismatch: CMakeLists.txt says $($Matches[1]) but kLsmVersion says $sourceVersion; bump both together"
    }
} else {
    throw "could not parse the project version from CMakeLists.txt"
}
if ($Version -eq "") {
    $Version = $sourceVersion
} elseif ($Version -ne $sourceVersion) {
    throw "-Version $Version does not match kLsmVersion $sourceVersion; update version.hpp and CMakeLists.txt together instead of overriding"
}
Say "WSM version: $Version"

if ($BuildDir -eq "") {
    foreach ($candidate in "build\windows\bin\Release", "build\ci-windows\bin\Release",
                           "build\windows\bin", "build\ci-windows\bin") {
        $full = Join-Path $repo $candidate
        if (Test-Path (Join-Path $full "lsm.exe")) { $BuildDir = $full; break }
    }
    if ($BuildDir -eq "") {
        throw "no Release build found; build first (cmake -S . -B build\windows -A x64; cmake --build build\windows --config Release) or pass -BuildDir"
    }
}
$BuildDir = [IO.Path]::GetFullPath($BuildDir)
foreach ($exe in "lsm.exe", "lsmd.exe", "LsmManager.exe", "lsmlaunch.exe") {
    if (-not (Test-Path (Join-Path $BuildDir $exe))) {
        throw "missing $exe in $BuildDir; build the Release targets first"
    }
}
Say "binaries: $BuildDir"

# --- Stage the payload ---------------------------------------------------
# Layout contract (see src/lsm-core/include/lsm/paths.hpp and
# src/lsm-runtime/src/lsm_cli.cpp agent-iso lookup):
#   bin\*.exe            native targets (lsmd/LsmManager stay together)
#   ui\index.html        Manager UI (install-root detection anchor)
#   scripts\*.ps1        runtime build + first-run setup
#   share\lsm\           agent-iso.sh, goldengate-*.sh, macrecovery,
#                        guest/ and guest-agent/ assets (WindowMode /
#                        rootless guest agent included, never dropped)
#   assets\brand\lsm.ico WSM standard icon for installer/shortcuts
if (Test-Path $StageDir) { Remove-Item $StageDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $StageDir, $OutputDir | Out-Null

function Copy-Payload($source, $destRelative) {
    $dest = Join-Path $StageDir $destRelative
    New-Item -ItemType Directory -Force -Path (Split-Path $dest) | Out-Null
    Copy-Item $source $dest -Force
}
function Copy-PayloadDir($sourceDir, $destRelative, $filter = "*") {
    $dest = Join-Path $StageDir $destRelative
    New-Item -ItemType Directory -Force -Path $dest | Out-Null
    $items = Get-ChildItem (Join-Path $sourceDir $filter) -File -ErrorAction SilentlyContinue
    if (-not $items) { throw "no payload files matched $sourceDir\$filter" }
    foreach ($item in $items) { Copy-Item $item.FullName $dest -Force }
}
function Copy-PayloadTree($sourceDir, $destRelative) {
    $dest = Join-Path $StageDir $destRelative
    New-Item -ItemType Directory -Force -Path $dest | Out-Null
    Copy-Item (Join-Path $sourceDir "*") $dest -Recurse -Force
}

foreach ($exe in "lsm.exe", "lsmd.exe", "LsmManager.exe", "lsmlaunch.exe") {
    Copy-Payload (Join-Path $BuildDir $exe) "bin\$exe"
}
Copy-PayloadTree (Join-Path $repo "src\lsm-manager") "ui"
foreach ($script in "build-wsm-runtime.ps1", "build-lsm-runtime.ps1",
                    "wsm-first-run-setup.ps1", "provision-guest.ps1",
                    "agent-iso.ps1", "goldengate-install.ps1") {
    Copy-Payload (Join-Path $repo "scripts\$script") "scripts\$script"
}
Copy-Payload (Join-Path $repo "scripts\agent-iso.ps1") "share\lsm\agent-iso.ps1"
Copy-Payload (Join-Path $repo "scripts\goldengate-install.ps1") "share\lsm\goldengate-install.ps1"
Copy-PayloadDir (Join-Path $repo "packaging\linux") "share\lsm" "*.sh"
Copy-PayloadDir (Join-Path $repo "packaging\linux") "share\lsm" "*.py"
Copy-PayloadTree (Join-Path $repo "packaging\linux\patches") "share\lsm\patches"
Copy-PayloadTree (Join-Path $repo "third_party\macrecovery") "share\lsm\macrecovery"
Copy-PayloadDir (Join-Path $repo "src\lsm-guest\agent") "share\lsm\guest" "*.sh"
# Guest-side manual helpers (parity item 26): all three run inside the
# macOS guest only (PlistBuddy/codesign//opt/homebrew), so they stay sh;
# ship them with the other guest scripts so a Windows user has the same
# copy a Linux repo checkout provides. No host ps1 equivalent exists:
# Electron launch flags are applied by the in-guest preparer.
foreach ($f in "lsm-electron-launch.sh", "lsm-homebrew-arm64.sh",
               "lsm-vscode-cli-jitless.sh") {
    Copy-Payload (Join-Path $repo "scripts\$f") "share\lsm\guest\$f"
}
Copy-PayloadDir (Join-Path $repo "src\lsm-guest\provision") "share\lsm\guest" "*.sh"
foreach ($f in "lsm-arm64-fixer.sh", "lsm-arm64-preparer.py", "lsm-arm64-watcher.py",
               "lsm_arm64_common.py", "install-arm64-preparer.sh", "toolchain-manifest.json") {
    Copy-Payload (Join-Path $repo "src\lsm-guest\arm64\$f") "share\lsm\guest\$f"
}
foreach ($f in "lsm-guest-agent", "lsm-guest-agent-legacy") {
    Copy-Payload (Join-Path $repo "src\lsm-guest-agent\prebuilt\$f") "share\lsm\guest-agent\$f"
}
foreach ($f in "install-in-guest.sh", "install-in-guest-linux.sh",
               "com.lsm.guestagent.plist", "Info.plist", "lsm_guest_agent.m") {
    Copy-Payload (Join-Path $repo "src\lsm-guest-agent\$f") "share\lsm\guest-agent\$f"
}
foreach ($f in "lsm-session-policy.sh", "lsm-tcc-grant.sh") {
    Copy-Payload (Join-Path $repo "src\lsm-guest\agent\$f") "share\lsm\guest-agent\$f"
}
Copy-Payload (Join-Path $repo "src\lsm-guest\provision\lsm-offline-repair.sh") `
    "share\lsm\guest-agent\lsm-offline-repair.sh"
Copy-Payload (Join-Path $repo "src\lsm-manager\lsm.png") "share\lsm\guest-agent\lsm.png"
Copy-Payload (Join-Path $repo "src\lsm-guest\arm64\prebuilt\lsm-arm64-launcher") `
    "share\lsm\guest-agent\lsm-arm64-launcher"
foreach ($f in "lsm-arm64-fixer.sh", "lsm-arm64-preparer.py", "lsm-arm64-watcher.py",
               "lsm_arm64_common.py", "install-arm64-preparer.sh") {
    Copy-Payload (Join-Path $repo "src\lsm-guest\arm64\$f") "share\lsm\guest-agent\$f"
}
Copy-PayloadDir (Join-Path $repo "assets\brand") "assets\brand" "lsm.ico"
Copy-PayloadDir (Join-Path $repo "assets\brand") "assets\brand" "lsm-*.png"
foreach ($f in "LICENSE", "NOTICE", "THIRD_PARTY_NOTICES.md", "README.md") {
    Copy-Payload (Join-Path $repo $f) $f
}
Copy-Payload (Join-Path $repo "docs\WINDOWS.md") "docs\WINDOWS.md"
Copy-PayloadTree (Join-Path $repo "LICENSES") "LICENSES"
Copy-PayloadTree (Join-Path $repo "packaging\patches") "packaging\patches"

# Required anchors: fail staging rather than ship a broken installer.
foreach ($required in "bin\lsm.exe", "bin\lsmd.exe", "bin\LsmManager.exe",
                      "bin\lsmlaunch.exe", "ui\index.html", "ui\setup.html",
                      "scripts\build-wsm-runtime.ps1",
                      "scripts\wsm-first-run-setup.ps1",
                      "share\lsm\agent-iso.ps1",
                      "share\lsm\goldengate-install.ps1",
                      "share\lsm\goldengate-boot-install.py",
                      "share\lsm\agent-iso.sh",
                      "share\lsm\guest\lsm-electron-launch.sh",
                      "share\lsm\guest\lsm-homebrew-arm64.sh",
                      "share\lsm\guest\lsm-vscode-cli-jitless.sh",
                      "share\lsm\guest-agent\lsm-guest-agent",
                      "share\lsm\guest-agent\lsm-guest-agent-legacy",
                      "assets\brand\lsm.ico") {
    if (-not (Test-Path (Join-Path $StageDir $required))) {
        throw "staged payload is missing $required"
    }
}

$manifestLines = @("WSM $Version payload manifest (SHA-256)", "")
$files = Get-ChildItem $StageDir -Recurse -File | Sort-Object FullName
foreach ($file in $files) {
    $relative = $file.FullName.Substring($StageDir.Length).TrimStart("\")
    $hash = Get-Sha256Hex $file.FullName
    $manifestLines += "$hash  $($file.Length)  $relative"
}
[IO.File]::WriteAllLines((Join-Path $StageDir "payload-manifest.txt"), $manifestLines)
Say "staged $($files.Count) payload files into $StageDir"

if ($StageOnly) {
    Say "stage-only: skipping Inno Setup compilation"
    return
}

# --- Compile with Inno Setup ---------------------------------------------
function Find-Iscc {
    # winget installs Inno Setup per-user by default
    # (%LOCALAPPDATA%\Programs\Inno Setup 6), while the standalone
    # installer and Chocolatey use Program Files. Search every known
    # location, the uninstall registry, and PATH; assuming Program
    # Files after a winget install is what made -InstallInno throw on
    # machines where winget had in fact succeeded.
    $candidates = @(
        "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
        "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
        "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
        "${env:ProgramFiles(x86)}\Inno Setup 5\ISCC.exe",
        "$env:LOCALAPPDATA\Programs\Inno Setup 5\ISCC.exe")
    foreach ($candidate in $candidates) {
        if ($candidate -and (Test-Path $candidate)) { return $candidate }
    }
    foreach ($hive in "HKCU:", "HKLM:") {
        foreach ($key in "Inno Setup 6_is1", "Inno Setup 5_is1") {
            $props = Get-ItemProperty `
                "$hive\Software\Microsoft\Windows\CurrentVersion\Uninstall\$key" `
                -ErrorAction SilentlyContinue
            if ($props -and $props.InstallLocation) {
                $candidate = Join-Path $props.InstallLocation "ISCC.exe"
                if (Test-Path $candidate) { return $candidate }
            }
        }
    }
    $onPath = Get-Command ISCC.exe -ErrorAction SilentlyContinue
    if ($onPath) { return $onPath.Source }
    return ""
}
if ($IsccPath -eq "" -and $env:ISCC) { $IsccPath = $env:ISCC }
if ($IsccPath -eq "" -or -not (Test-Path $IsccPath)) { $IsccPath = Find-Iscc }
if (($IsccPath -eq "" -or -not (Test-Path $IsccPath)) -and $InstallInno) {
    if (-not (Get-Command winget.exe -ErrorAction SilentlyContinue)) {
        throw "Inno Setup is missing and winget is too: install Inno Setup 6 yourself, then run this again"
    }
    Say "installing Inno Setup with winget (JRSoftware.InnoSetup)"
    winget install --id JRSoftware.InnoSetup -e --accept-source-agreements `
        --accept-package-agreements --silent
    $wingetExit = $LASTEXITCODE
    # Rediscover instead of assuming a location: winget may have
    # installed per-user, or reported "already installed" (non-zero)
    # for a copy the first search somehow missed.
    $IsccPath = Find-Iscc
    if ($IsccPath -eq "" -or -not (Test-Path $IsccPath)) {
        throw "winget could not install Inno Setup (exit $wingetExit) and ISCC.exe was not found afterwards"
    }
}
if ($IsccPath -eq "" -or -not (Test-Path $IsccPath)) {
    throw "ISCC.exe (Inno Setup 6) not found: install Inno Setup 6, pass -IsccPath, or re-run with -InstallInno"
}
Say "Inno Setup compiler: $IsccPath"
$iss = Join-Path $repo "packaging\windows\wsm.iss"
& $IsccPath "/DStageDir=$StageDir" "/DAppVersion=$Version" "/DOutputDir=$OutputDir" $iss
if ($LASTEXITCODE -ne 0) { throw "ISCC failed (exit $LASTEXITCODE)" }
$installer = Join-Path $OutputDir "WSM-Setup-$Version-x64.exe"
if (-not (Test-Path $installer)) { throw "ISCC finished but $installer is missing" }
$hash = Get-Sha256Hex $installer
Say "installer: $installer ($([math]::Round((Get-Item $installer).Length / 1MB, 2)) MB, sha256 $hash)"
