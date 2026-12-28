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
# Code signing (parity items 37-39) is optional but explicit. With
# -SignCertThumbprint <thumbprint> (or WSM_SIGN_CERT_THUMBPRINT) the
# staged payload executables/libraries and the final installer (and,
# via Inno Setup's SignedUninstaller, the uninstaller) are Authenticode
# signed with signtool.exe from the Windows SDK and then verified; a
# missing signtool/certificate or a failed signature fails the build
# loudly instead of shipping unsigned. -SignPfxPath <file.pfx> (or
# WSM_SIGN_PFX_PATH) imports the PFX into the CurrentUser store for the
# duration of the build; its password is read only from the
# WSM_SIGN_PFX_PASSWORD environment variable, never from an argument,
# and is never logged. -SignTimestampUrl (WSM_SIGN_TIMESTAMP_URL) adds
# an RFC 3161 timestamp. With no certificate configured the build is
# UNSIGNED and says so in a warning: never publish such a build as a
# release. -RequireValidSignature additionally demands a trusted-chain
# "Valid" status (a public release certificate); CI signs with a
# self-signed certificate, whose chain is untrusted by design, so CI
# verifies signer identity instead. See docs\WINDOWS.md.
#
# ASCII only on purpose: Windows PowerShell 5.1 misreads BOM-less
# UTF-8 scripts.
param(
    [string]$BuildDir = "",
    [string]$StageDir = "",
    [string]$OutputDir = "",
    [string]$Version = "",
    [string]$IsccPath = "",
    [string]$SignCertThumbprint = "",
    [string]$SignPfxPath = "",
    [string]$SignTimestampUrl = "",
    [string]$SignToolPath = "",
    [switch]$RequireValidSignature,
    [switch]$StageOnly,
    [switch]$InstallInno
)
$ErrorActionPreference = "Stop"
# Write-Host, not Write-Output: Say lines inside
# Resolve-SigningCertificate were swallowed by the caller's Out-Null
# (and would otherwise pollute function return values), so the PFX
# import report never reached the build log.
function Say($m) { Write-Host "==> $m" }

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


# Defined before the signing-configuration validation below: the trap
# fires for throws anywhere in this scope (including the early
# validation throws, parity item 39), so the cleanup function it calls
# must already exist or it masks the real error message.
$script:ImportedSignCertThumbprints = @()
$script:SignCertInMachineStore = $false
# A PFX imported for this build must not linger in the user store when
# a later step throws.
function Remove-ImportedSigningCert {
    foreach ($thumbprint in @($script:ImportedSignCertThumbprints)) {
        if ($thumbprint) {
            Remove-Item "Cert:\CurrentUser\My\$thumbprint" `
                -Force -ErrorAction SilentlyContinue
        }
    }
    $script:ImportedSignCertThumbprints = @()
}
trap {
    Remove-ImportedSigningCert
    break
}

# --- Code signing configuration (parity items 37-39) -------------------------
# Resolved before staging so a bad certificate fails fast, and so even
# -StageOnly states plainly whether the payload will be signed.
if ($SignCertThumbprint -eq "" -and $env:WSM_SIGN_CERT_THUMBPRINT) {
    $SignCertThumbprint = $env:WSM_SIGN_CERT_THUMBPRINT
}
if ($SignPfxPath -eq "" -and $env:WSM_SIGN_PFX_PATH) {
    $SignPfxPath = $env:WSM_SIGN_PFX_PATH
}
if ($SignTimestampUrl -eq "" -and $env:WSM_SIGN_TIMESTAMP_URL) {
    $SignTimestampUrl = $env:WSM_SIGN_TIMESTAMP_URL
}
if ($SignToolPath -eq "" -and $env:WSM_SIGNTOOL) {
    $SignToolPath = $env:WSM_SIGNTOOL
}
$SignCertThumbprint = ($SignCertThumbprint -replace "\s", "").ToUpper()
if ($SignCertThumbprint -ne "" -and $SignPfxPath -ne "") {
    throw "pass only one of -SignCertThumbprint and -SignPfxPath"
}
if ($SignCertThumbprint -ne "" -and $SignCertThumbprint -notmatch "^[0-9A-F]{40}$") {
    throw "signing certificate thumbprint must be 40 hex characters: '$SignCertThumbprint'"
}
$script:SigningEnabled = ($SignCertThumbprint -ne "" -or $SignPfxPath -ne "")
if ($RequireValidSignature -and -not $script:SigningEnabled) {
    throw "-RequireValidSignature needs -SignCertThumbprint or -SignPfxPath"
}
if ($SignTimestampUrl -ne "") {
    # Validated before any staging or PFX import (parity item 39): the
    # URL is interpolated unquoted into Inno Setup's SignTool command
    # for the embedded uninstaller, so whitespace/quotes/shell
    # metacharacters would break that command (or worse), and a
    # timestamp URL without a certificate is a misconfiguration that
    # must not be silently ignored on an unsigned build.
    if (-not $script:SigningEnabled) {
        throw "-SignTimestampUrl needs -SignCertThumbprint or -SignPfxPath; refusing to ignore it on an unsigned build"
    }
    if ($SignTimestampUrl -match '[\s"''`;$&|<>^%]') {
        throw "invalid -SignTimestampUrl '$SignTimestampUrl': must be a plain http(s) URL with no whitespace, quotes or shell metacharacters"
    }
    $timestampUri = $null
    try { $timestampUri = [Uri]$SignTimestampUrl } catch { }
    if (-not $timestampUri -or -not $timestampUri.IsAbsoluteUri -or
        $timestampUri.Scheme -notin "http", "https" -or
        -not $timestampUri.Host -or $timestampUri.UserInfo -or
        $timestampUri.Fragment) {
        throw "invalid -SignTimestampUrl '$SignTimestampUrl': must be an absolute http(s) URL (RFC 3161 timestamp authority)"
    }
}
if (-not $script:SigningEnabled) {
    Write-Warning "UNSIGNED BUILD: no signing certificate configured (-SignCertThumbprint / WSM_SIGN_CERT_THUMBPRINT or -SignPfxPath / WSM_SIGN_PFX_PATH). The payload and installer will NOT be code-signed; do not publish this build as a release (SmartScreen will warn users)."
} elseif ($SignTimestampUrl -eq "") {
    Write-Warning "signing without a timestamp URL (-SignTimestampUrl / WSM_SIGN_TIMESTAMP_URL): signature validity ends when the certificate expires. Set one for release builds."
}

function Find-SignTool {
    # signtool.exe ships with the Windows SDK, not with Visual Studio's
    # compiler tree: search an explicit path, PATH, then every Windows
    # Kits 10 SDK version (newest first), like Find-Iscc searches the
    # known Inno Setup locations instead of assuming one.
    if ($SignToolPath -ne "" -and (Test-Path $SignToolPath)) {
        return [IO.Path]::GetFullPath($SignToolPath)
    }
    if ($SignToolPath -ne "") {
        throw "-SignToolPath '$SignToolPath' does not exist"
    }
    $onPath = Get-Command signtool.exe -ErrorAction SilentlyContinue
    if ($onPath) { return $onPath.Source }
    foreach ($kitsRoot in "${env:ProgramFiles(x86)}\Windows Kits\10\bin",
                          "$env:ProgramFiles\Windows Kits\10\bin") {
        if (-not $kitsRoot -or -not (Test-Path $kitsRoot)) { continue }
        $versions = Get-ChildItem $kitsRoot -Directory -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -match "^10\." } |
            Sort-Object { [version]$_.Name } -Descending
        foreach ($versionDir in $versions) {
            $candidate = Join-Path $versionDir.FullName "x64\signtool.exe"
            if (Test-Path $candidate) { return $candidate }
        }
        $candidate = Join-Path $kitsRoot "x64\signtool.exe"
        if (Test-Path $candidate) { return $candidate }
    }
    return ""
}

function Resolve-SigningCertificate {
    # Returns the certificate to sign with and records which store it
    # lives in (signtool needs /sm for the machine store). Fails loudly
    # on a missing certificate, a certificate without a private key, an
    # expired/not-yet-valid certificate, or one whose EKU excludes code
    # signing -- never falls back to an unsigned build.
    if ($SignPfxPath -ne "") {
        if (-not (Test-Path $SignPfxPath)) {
            throw "signing PFX not found: $SignPfxPath"
        }
        if (-not $env:WSM_SIGN_PFX_PASSWORD) {
            throw "WSM_SIGN_PFX_PASSWORD is not set; the PFX password is read from that environment variable only (never pass it as an argument)"
        }
        $password = ConvertTo-SecureString $env:WSM_SIGN_PFX_PASSWORD `
            -AsPlainText -Force
        # Imported non-exportable into CurrentUser\My so signing goes
        # through the thumbprint like a store certificate; the password
        # never reaches a signtool command line. No -Exportable flag is
        # passed, so the imported private key cannot be exported again.
        # Only certificates this import actually added are removed
        # afterwards (Remove-ImportedSigningCert / the trap above): if
        # the same certificate already lives in the store, the build
        # must not delete the user's pre-existing copy on cleanup.
        $storeBefore = @(Get-ChildItem Cert:\CurrentUser\My `
            -ErrorAction SilentlyContinue |
            ForEach-Object { $_.Thumbprint.ToUpper() })
        try {
            $imported = @(Import-PfxCertificate -FilePath $SignPfxPath `
                -CertStoreLocation Cert:\CurrentUser\My -Password $password)
        } catch {
            # A failed import (wrong password, corrupt file) can still
            # have added chain certificates before throwing; remove
            # exactly those, then fail loudly without the password.
            foreach ($now in @(Get-ChildItem Cert:\CurrentUser\My `
                    -ErrorAction SilentlyContinue)) {
                if ($storeBefore -notcontains $now.Thumbprint.ToUpper()) {
                    Remove-Item "Cert:\CurrentUser\My\$($now.Thumbprint)" `
                        -Force -ErrorAction SilentlyContinue
                }
            }
            throw "failed to import signing PFX $SignPfxPath (wrong WSM_SIGN_PFX_PASSWORD or corrupt PFX file); refusing to build unsigned"
        }
        $script:ImportedSignCertThumbprints = @(
            $imported | ForEach-Object { $_.Thumbprint.ToUpper() } |
            Where-Object { $storeBefore -notcontains $_ })
        $leaf = $imported | Where-Object { $_.HasPrivateKey } |
            Select-Object -First 1
        if (-not $leaf) {
            throw "signing PFX $SignPfxPath contains no certificate with a private key"
        }
        $script:SignCertThumbprint = $leaf.Thumbprint.ToUpper()
        Say "imported signing certificate from PFX (thumbprint $($script:SignCertThumbprint)); certificates added by this import are removed from the user store after the build"
    }
    foreach ($store in "Cert:\CurrentUser\My", "Cert:\LocalMachine\My") {
        $cert = Get-ChildItem $store -ErrorAction SilentlyContinue |
            Where-Object { $_.Thumbprint -eq $script:SignCertThumbprint } |
            Select-Object -First 1
        if ($cert) {
            $script:SignCertInMachineStore = ($store -eq "Cert:\LocalMachine\My")
            break
        }
    }
    if (-not $cert) {
        throw "signing certificate $($script:SignCertThumbprint) not found in Cert:\CurrentUser\My or Cert:\LocalMachine\My; install it (with its private key) or fix -SignCertThumbprint"
    }
    if (-not $cert.HasPrivateKey) {
        throw "signing certificate $($cert.Thumbprint) ($($cert.Subject)) has no private key in the store; signing is impossible"
    }
    $now = Get-Date
    if ($now -lt $cert.NotBefore -or $now -gt $cert.NotAfter) {
        throw "signing certificate $($cert.Thumbprint) ($($cert.Subject)) is not valid now (valid $($cert.NotBefore) to $($cert.NotAfter))"
    }
    $eku = @($cert.EnhancedKeyUsageList | ForEach-Object {
        if ($_.ObjectId) { $_.ObjectId }
        elseif ($_.Value) { $_.Value }
        else { [string]$_ }
    })
    $ekuText = $eku -join ", "
    if ($eku.Count -gt 0 -and $eku -notcontains "1.3.6.1.5.5.7.3.3" -and
        $ekuText -notmatch "1\.3\.6\.1\.5\.5\.7\.3\.3" -and
        $ekuText -notmatch "Code Signing") {
        throw "signing certificate $($cert.Thumbprint) ($($cert.Subject)) does not allow code signing (EKU: $ekuText)"
    }
    Say "signing certificate: $($cert.Subject) (thumbprint $($cert.Thumbprint), expires $($cert.NotAfter))"
    return $cert
}

function Assert-AuthenticodeSigned($path) {
    $sig = Get-AuthenticodeSignature $path
    if (-not $sig.SignerCertificate) {
        throw "code signing verification failed: $path has no Authenticode signature"
    }
    if ($sig.SignerCertificate.Thumbprint -ne $script:SignCertThumbprint) {
        throw "code signing verification failed: $path is signed by $($sig.SignerCertificate.Thumbprint), expected $($script:SignCertThumbprint)"
    }
    $status = [string]$sig.Status
    if ($status -in "NotSigned", "HashMismatch", "NotSupportedFileFormat", "Incompatible") {
        throw "code signing verification failed: $path signature status is $status ($($sig.StatusMessage))"
    }
    if ($RequireValidSignature -and $status -ne "Valid") {
        throw "code signing verification failed: $path signature status is $status, not Valid ($($sig.StatusMessage)); -RequireValidSignature demands a trusted chain"
    }
    if ($status -ne "Valid") {
        # Expected for a self-signed certificate (CI): the signature is
        # present and is ours, but no trusted chain backs it. A public
        # release certificate must report Valid here.
        Say "signed (chain status $status, untrusted on this machine): $path"
    } else {
        Say "signed and verified (Valid): $path"
    }
}

function Invoke-CodeSigning($files, $label) {
    if (-not $files -or @($files).Count -eq 0) {
        throw "no files to sign for $label"
    }
    $signArgs = @("sign", "/fd", "sha256", "/sha1", $script:SignCertThumbprint,
                  "/d", "WSM (Windows Subsystem for macOS)",
                  "/du", "https://github.com/Long0823-1/WSM-LSM-merge")
    if ($script:SignCertInMachineStore) { $signArgs += "/sm" }
    if ($SignTimestampUrl -ne "") {
        $signArgs += @("/tr", $SignTimestampUrl, "/td", "sha256")
    }
    $signArgs += "/v"
    $signArgs += @($files)
    Say "signing $($files.Count) $label file(s) with signtool"
    & $script:SignToolExe @signArgs
    if ($LASTEXITCODE -ne 0) {
        throw "signtool failed signing $label (exit $LASTEXITCODE); refusing to continue with unsigned files"
    }
    foreach ($file in $files) { Assert-AuthenticodeSigned $file }
}

$script:SignToolExe = ""
if ($script:SigningEnabled) {
    $script:SignToolExe = Find-SignTool
    if ($script:SignToolExe -eq "") {
        throw "signtool.exe not found (PATH or Windows Kits 10 SDK): install the Windows SDK signing tools or pass -SignToolPath; refusing to build unsigned when signing was requested"
    }
    Say "signtool: $($script:SignToolExe)"
    $script:SignCertThumbprint = $SignCertThumbprint
    Resolve-SigningCertificate | Out-Null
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

# VERSION file (parity item 235, audit B-D9): Linux packaging
# writes share/lsm/VERSION (agent-iso.sh reads it for VERSION.txt);
# the Windows payload shipped without it, so the agent ISO and any
# version probe on an installed root found nothing. Stage it at
# the install root and in share\lsm, from the same $Version the
# installer is named with.
[IO.File]::WriteAllText((Join-Path $StageDir "VERSION"), "$Version`n")
New-Item -ItemType Directory -Force -Path (Join-Path $StageDir "share\lsm") | Out-Null
[IO.File]::WriteAllText((Join-Path $StageDir "share\lsm\VERSION"), "$Version`n")

# hao-embed toolchain (parity item 235, audit B-D7): the 68 MB
# tarball is not in the git repo, so it cannot be a required
# anchor -- but staging used to ignore it entirely even when the
# operator had placed it. Stage it from the repo prebuilt folder
# or WSM_HAO_TOOLCHAIN_TARBALL when present, with the manifest and
# the fetch script, and say explicitly when it is absent (ARM apps
# then report the missing toolchain instead of failing obscurely).
$haoTarball = ""
if ($env:WSM_HAO_TOOLCHAIN_TARBALL -and
    (Test-Path $env:WSM_HAO_TOOLCHAIN_TARBALL)) {
    $haoTarball = $env:WSM_HAO_TOOLCHAIN_TARBALL
} elseif (Test-Path (Join-Path $repo "src\lsm-guest\arm64\prebuilt\hao-embed-toolchain.tar.gz")) {
    $haoTarball = Join-Path $repo "src\lsm-guest\arm64\prebuilt\hao-embed-toolchain.tar.gz"
}
if ($haoTarball) {
    Copy-Payload $haoTarball "share\lsm\guest-agent\hao-embed-toolchain.tar.gz"
    Say "hao-embed toolchain staged from $haoTarball"
} else {
    Write-Warning "hao-embed toolchain NOT staged: no hao-embed-toolchain.tar.gz in src\lsm-guest\arm64\prebuilt and WSM_HAO_TOOLCHAIN_TARBALL is unset. ARM64 apps will report the missing toolchain; assemble it with packaging\linux\fetch-hao-embed-toolchain.sh and re-stage to include it."
}
Copy-Payload (Join-Path $repo "src\lsm-guest\arm64\toolchain-manifest.json") `
    "share\lsm\guest-agent\toolchain-manifest.json"
Copy-Payload (Join-Path $repo "packaging\linux\fetch-hao-embed-toolchain.sh") `
    "share\lsm\fetch-hao-embed-toolchain.sh"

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
                      "share\lsm\guest\lsm-install.sh",
                      "share\lsm\guest\lsm-trim.sh",
                      "share\lsm\guest\lsm-shrink.sh",
                      "share\lsm\guest-agent\lsm-guest-agent",
                      "share\lsm\guest-agent\lsm-guest-agent-legacy",
                      "VERSION",
                      "share\lsm\VERSION",
                      "share\lsm\guest\lsm-offline-setup.sh",
                      "share\lsm\guest\lsm-stage-installer.sh",
                      "share\lsm\guest\lsm-session-policy.sh",
                      "share\lsm\guest-agent\install-in-guest-linux.sh",
                      "share\lsm\guest-agent\lsm-session-policy.sh",
                      "assets\brand\lsm.ico") {
    if (-not (Test-Path (Join-Path $StageDir $required))) {
        throw "staged payload is missing $required"
    }
}

# Sign the staged payload before the manifest is written, so the
# manifest hashes describe the signed files users actually install.
# Scope: every staged .exe/.dll (today the four bin\ executables; the
# guest-agent prebuilts are macOS Mach-O binaries, not PE files, and
# are never Authenticode-signed).
if ($script:SigningEnabled) {
    $payloadBinaries = @(Get-ChildItem $StageDir -Recurse -File `
        -Include "*.exe", "*.dll" | Sort-Object FullName |
        ForEach-Object { $_.FullName })
    Invoke-CodeSigning $payloadBinaries "payload"
} else {
    Say "payload is UNSIGNED (no signing certificate configured)"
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
    Remove-ImportedSigningCert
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
$isccArgs = @("/DStageDir=$StageDir", "/DAppVersion=$Version",
              "/DOutputDir=$OutputDir")
if ($script:SigningEnabled) {
    # Inno Setup signs the embedded uninstaller itself when the script
    # declares SignTool + SignedUninstaller (packaging\windows\wsm.iss,
    # under #ifdef SignUninstaller). The command carries only the
    # thumbprint -- no password ever reaches it. $f is Inno Setup's
    # placeholder for the file to sign.
    $signToolForInno = $script:SignToolExe
    try {
        $fso = New-Object -ComObject Scripting.FileSystemObject
        $signToolForInno = $fso.GetFile($script:SignToolExe).ShortPath
    } catch {
        # No 8.3 short path (disabled on this volume): fall back to
        # the quoted full path; pwsh passes it through correctly.
        $signToolForInno = "`"$($script:SignToolExe)`""
    }
    $innoSignCmd = "$signToolForInno sign /fd sha256 " +
        "/sha1 $($script:SignCertThumbprint)"
    if ($script:SignCertInMachineStore) { $innoSignCmd += " /sm" }
    if ($SignTimestampUrl -ne "") {
        $innoSignCmd += " /tr $SignTimestampUrl /td sha256"
    }
    $innoSignCmd += " `$f"
    $isccArgs += "/DSignUninstaller=1"
    $isccArgs += "/Swsm-sign=$innoSignCmd"
}
$isccArgs += $iss
& $IsccPath @isccArgs
if ($LASTEXITCODE -ne 0) { throw "ISCC failed (exit $LASTEXITCODE)" }
$installer = Join-Path $OutputDir "WSM-Setup-$Version-x64.exe"
if (-not (Test-Path $installer)) { throw "ISCC finished but $installer is missing" }
if ($script:SigningEnabled) {
    Invoke-CodeSigning @($installer) "installer"
}
Remove-ImportedSigningCert
$hash = Get-Sha256Hex $installer
if ($script:SigningEnabled) {
    Say "installer: $installer ($([math]::Round((Get-Item $installer).Length / 1MB, 2)) MB, sha256 $hash, code-signed by $($script:SignCertThumbprint))"
} else {
    Write-Warning "UNSIGNED installer: $installer -- do not publish this build as a release."
    Say "installer: $installer ($([math]::Round((Get-Item $installer).Length / 1MB, 2)) MB, sha256 $hash, UNSIGNED)"
}
