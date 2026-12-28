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


# --- Staging safety and bundled-executable verification ----------------------
# The staging folder is deleted recursively before every build, so a
# mistyped -StageDir must never be able to take the repo, the build
# output, the installer output, or an unrelated folder with it.
function Test-PathAtOrUnder($path, $ancestor) {
    $p = [IO.Path]::GetFullPath($path).TrimEnd("\")
    $a = [IO.Path]::GetFullPath($ancestor).TrimEnd("\")
    return ($p -ieq $a) -or
        $p.StartsWith($a + "\", [StringComparison]::OrdinalIgnoreCase)
}

function Assert-StageDirSafe($stageDir, $outputDir, $buildDir, $repoDir) {
    if (Test-PathAtOrUnder $repoDir $stageDir) {
        throw "refusing StageDir '$stageDir': it is the repository root or an ancestor of it ($repoDir); the staging folder is deleted recursively"
    }
    if ((Test-PathAtOrUnder $stageDir $outputDir) -or
        (Test-PathAtOrUnder $outputDir $stageDir)) {
        throw "refusing StageDir '$stageDir': it overlaps OutputDir '$outputDir' (one contains the other); staging is deleted recursively and would take the installer output with it"
    }
    if ((Test-PathAtOrUnder $stageDir $buildDir) -or
        (Test-PathAtOrUnder $buildDir $stageDir)) {
        throw "refusing StageDir '$stageDir': it overlaps BuildDir '$buildDir' (one contains the other); staging is deleted recursively and would take the built executables with it"
    }
    if (-not (Test-Path -LiteralPath $stageDir)) { return }
    $item = Get-Item -LiteralPath $stageDir -Force
    if (-not $item.PSIsContainer) {
        throw "refusing StageDir '$stageDir': it exists and is not a directory"
    }
    if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {
        throw "refusing StageDir '$stageDir': it is a reparse point (junction/symlink); recursive deletion through it could delete the target's contents"
    }
    $children = @(Get-ChildItem -LiteralPath $stageDir -Force -ErrorAction SilentlyContinue)
    if ($children.Count -eq 0) { return }
    # Marker: a staging folder from a previous run of this script
    # carries payload-manifest.txt with this header (written before
    # any payload copy, rewritten with the hashes at the end). A
    # non-empty folder without the marker is not ours to delete.
    $manifest = Join-Path $stageDir "payload-manifest.txt"
    $markerOk = $false
    if (Test-Path -LiteralPath $manifest -PathType Leaf) {
        try {
            $firstLine = [IO.File]::ReadLines($manifest) |
                Select-Object -First 1
            $markerOk = ($firstLine -match
                "^WSM .+ payload manifest \(SHA-256\)$")
        } catch { $markerOk = $false }
    }
    if (-not $markerOk) {
        throw "refusing to recursively delete StageDir '$stageDir': it is not empty and has no WSM payload-manifest.txt marker, so it does not look like a staging folder from this script. Pass a new or empty -StageDir, or delete that folder yourself if it really is disposable."
    }
}

function Convert-PeRvaToOffset($rva, $sections, $fileLength, $path) {
    foreach ($section in $sections) {
        $span = [Math]::Max($section.VirtualSize, $section.RawSize)
        if ($rva -ge $section.VirtualAddress -and
            $rva -lt ($section.VirtualAddress + $span)) {
            return $section.RawPointer + ($rva - $section.VirtualAddress)
        }
    }
    if ($rva -lt $fileLength) { return $rva }
    throw "malformed PE file $path : RVA 0x$($rva.ToString('X')) is outside every section"
}

function Read-PeAsciiZ($bytes, $offset, $path) {
    if ($offset -lt 0 -or $offset -ge $bytes.Length) {
        throw "malformed PE file $path : string offset $offset is outside the file"
    }
    $end = $offset
    while ($end -lt $bytes.Length -and $bytes[$end] -ne 0) { $end++ }
    if ($end -ge $bytes.Length) {
        throw "malformed PE file $path : unterminated string at offset $offset"
    }
    return [Text.Encoding]::ASCII.GetString($bytes, $offset, $end - $offset)
}

# Parses just enough of the PE headers to prove the bundled
# executables are x64 and to list their imported DLLs (normal and
# delay-loaded), so a Debug build or a 32-bit build can never be
# staged silently.
function Get-PeInfo($path) {
    $bytes = [IO.File]::ReadAllBytes($path)
    if ($bytes.Length -lt 64 -or $bytes[0] -ne 0x4D -or $bytes[1] -ne 0x5A) {
        throw "$path is not a PE executable (no MZ header)"
    }
    $peOffset = [BitConverter]::ToInt32($bytes, 0x3C)
    if ($peOffset -lt 0 -or ($peOffset + 24) -gt $bytes.Length -or
        $bytes[$peOffset] -ne 0x50 -or $bytes[$peOffset + 1] -ne 0x45 -or
        $bytes[$peOffset + 2] -ne 0 -or $bytes[$peOffset + 3] -ne 0) {
        throw "$path is not a PE executable (no PE signature)"
    }
    $machine = [BitConverter]::ToUInt16($bytes, $peOffset + 4)
    $sectionCount = [BitConverter]::ToUInt16($bytes, $peOffset + 6)
    $optionalSize = [BitConverter]::ToUInt16($bytes, $peOffset + 20)
    $optional = $peOffset + 24
    if (($optional + $optionalSize) -gt $bytes.Length) {
        throw "malformed PE file $path : optional header runs past the file"
    }
    $magic = [BitConverter]::ToUInt16($bytes, $optional)
    $sections = @()
    $sectionTable = $optional + $optionalSize
    for ($i = 0; $i -lt $sectionCount; $i++) {
        $entry = $sectionTable + ($i * 40)
        if (($entry + 40) -gt $bytes.Length) {
            throw "malformed PE file $path : section table runs past the file"
        }
        $sections += @{
            VirtualSize = [BitConverter]::ToUInt32($bytes, $entry + 8)
            VirtualAddress = [BitConverter]::ToUInt32($bytes, $entry + 12)
            RawSize = [BitConverter]::ToUInt32($bytes, $entry + 16)
            RawPointer = [BitConverter]::ToUInt32($bytes, $entry + 20)
        }
    }
    $imports = New-Object Collections.ArrayList
    if ($magic -eq 0x20B -and $optionalSize -ge 112) {
        # PE32+ data directories start 112 bytes into the optional
        # header; import table is index 1, delay imports index 13.
        $directoryCount = [BitConverter]::ToUInt32($bytes, $optional + 108)
        $directories = @(
            @{ Index = 1; EntrySize = 20; NameOffset = 12 },
            @{ Index = 13; EntrySize = 32; NameOffset = 4 })
        foreach ($directory in $directories) {
            $index = $directory.Index
            if ($directoryCount -le $index) { continue }
            $dirEntry = $optional + 112 + ($index * 8)
            if (($dirEntry + 8) -gt ($optional + $optionalSize)) { continue }
            $dirRva = [BitConverter]::ToUInt32($bytes, $dirEntry)
            if ($dirRva -eq 0) { continue }
            $descriptor = Convert-PeRvaToOffset $dirRva $sections `
                $bytes.Length $path
            for ($n = 0; $n -lt 512; $n++) {
                $entry = $descriptor + ($n * $directory.EntrySize)
                if (($entry + $directory.EntrySize) -gt $bytes.Length) {
                    throw "malformed PE file $path : import descriptor runs past the file"
                }
                $nameRva = [BitConverter]::ToUInt32(
                    $bytes, $entry + $directory.NameOffset)
                if ($nameRva -eq 0) { break }
                $nameOffset = Convert-PeRvaToOffset $nameRva $sections `
                    $bytes.Length $path
                [void]$imports.Add((Read-PeAsciiZ $bytes $nameOffset $path))
            }
        }
    }
    return @{ Machine = $machine; Magic = $magic; Imports = $imports;
              Bytes = $bytes }
}

function Assert-BundledExecutable($path, $version) {
    $name = Split-Path $path -Leaf
    $info = Get-PeInfo $path
    if ($info.Machine -ne 0x8664 -or $info.Magic -ne 0x20B) {
        throw "$name is not an x64 PE32+ executable (machine 0x$($info.Machine.ToString('X4')), optional-header magic 0x$($info.Magic.ToString('X'))); build the x64 Release targets first"
    }
    $debugCrt = @($info.Imports | Where-Object {
        $_ -match "(?i)^(msvcr|msvcp|vcruntime|concrt|vcomp)\d+d\.dll$" -or
        $_ -ieq "ucrtbased.dll" })
    if ($debugCrt.Count -gt 0) {
        throw "$name imports the debug C runtime ($($debugCrt -join ', ')); it is a Debug build and would not run on a user machine. Build the Release configuration."
    }
    # Version consistency, from every signal the executable carries:
    # a VERSIONINFO resource when present, `lsm.exe --version`, and
    # the embedded kLsmVersion string in lsmd.exe. LsmManager.exe
    # and lsmlaunch.exe carry no version signal today (no
    # VERSIONINFO resource in lsm.rc), so for them only the
    # architecture/CRT checks above can run; that is stated, not
    # silently assumed.
    $versionInfo = [Diagnostics.FileVersionInfo]::GetVersionInfo($path)
    $hasVersionSignal = $false
    foreach ($candidate in $versionInfo.ProductVersion,
                           $versionInfo.FileVersion) {
        if ($candidate -and $candidate -match "^(\d+\.\d+\.\d+)") {
            $hasVersionSignal = $true
            if ($Matches[1] -ne $version) {
                throw "$name version resource says $($Matches[1]) but the installer version is $version; rebuild the executables from this source tree"
            }
        }
    }
    if ($name -ieq "lsm.exe") {
        $reported = ""
        try {
            $reported = (& $path --version 2>&1 | Out-String).Trim()
        } catch {
            $reported = $_.Exception.Message
        }
        if ($LASTEXITCODE -ne 0 -or $reported -ne $version) {
            throw "lsm.exe --version reported '$reported' (exit $LASTEXITCODE) but the installer version is $version; rebuild the executables from this source tree"
        }
        $hasVersionSignal = $true
    }
    if ($name -ieq "lsmd.exe") {
        $text = [Text.Encoding]::ASCII.GetString($info.Bytes)
        $pattern = "(?<![0-9.])" + [regex]::Escape($version) + "(?![0-9.])"
        if ($text -notmatch $pattern) {
            throw "lsmd.exe does not contain the version string $version; it was built from a different source version. Rebuild the executables from this source tree."
        }
        $hasVersionSignal = $true
    }
    if ($hasVersionSignal) {
        Say "verified $name : x64, no debug CRT import, version $version"
    } else {
        Say "verified $name : x64, no debug CRT import (no version resource/signal to check against $version)"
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
# Fail before staging (and before deleting any previous stage) when
# the staging folder is unsafe to delete recursively or a bundled
# executable is the wrong architecture, a Debug build, or from a
# different version than the installer being built.
Assert-StageDirSafe $StageDir $OutputDir $BuildDir $repo
foreach ($exe in "lsm.exe", "lsmd.exe", "LsmManager.exe", "lsmlaunch.exe") {
    Assert-BundledExecutable (Join-Path $BuildDir $exe) $Version
}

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
if (Test-Path -LiteralPath $StageDir) { Remove-Item -LiteralPath $StageDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $StageDir, $OutputDir | Out-Null
# Marker first (see Assert-StageDirSafe): even an interrupted build
# leaves a staging folder the next run may delete recursively. The
# placeholder is rewritten with the real hashes at the end and is
# excluded from its own manifest listing.
[IO.File]::WriteAllLines((Join-Path $StageDir "payload-manifest.txt"),
    @("WSM $Version payload manifest (SHA-256)", ""))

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
    # Enumerated copy, not Copy-Item -Recurse: developer-machine
    # debris (__pycache__, *.pyc, .DS_Store and friends) must never
    # reach the installer payload just because it sat in a source
    # tree on the build machine.
    if (-not (Test-Path -LiteralPath $sourceDir -PathType Container)) {
        throw "payload tree source is missing: $sourceDir"
    }
    $dest = Join-Path $StageDir $destRelative
    New-Item -ItemType Directory -Force -Path $dest | Out-Null
    $sourceFull = [IO.Path]::GetFullPath($sourceDir).TrimEnd("\")
    $excludedDirs = @("__pycache__", ".git", ".svn", ".hg")
    $excludedFiles = @(".DS_Store", "Thumbs.db", "desktop.ini")
    $copied = 0
    foreach ($dir in @(Get-ChildItem -LiteralPath $sourceFull -Recurse -Directory `
            -Force -ErrorAction SilentlyContinue)) {
        $relative = $dir.FullName.Substring($sourceFull.Length).TrimStart("\")
        $segments = $relative -split "\\"
        if (@($segments | Where-Object { $excludedDirs -contains $_ }).Count -gt 0) {
            continue
        }
        New-Item -ItemType Directory -Force `
            -Path (Join-Path $dest $relative) | Out-Null
    }
    foreach ($file in @(Get-ChildItem -LiteralPath $sourceFull -Recurse -File `
            -Force -ErrorAction SilentlyContinue)) {
        $relative = $file.FullName.Substring($sourceFull.Length).TrimStart("\")
        $segments = $relative -split "\\"
        if (@($segments | Where-Object { $excludedDirs -contains $_ }).Count -gt 0) {
            continue
        }
        if ($excludedFiles -contains $file.Name -or
            $file.Extension -in ".pyc", ".pyo", ".swp" -or
            $file.Name -like "*~") {
            continue
        }
        $target = Join-Path $dest $relative
        New-Item -ItemType Directory -Force `
            -Path (Split-Path $target) | Out-Null
        Copy-Item -LiteralPath $file.FullName $target -Force
        $copied++
    }
    if ($copied -eq 0) {
        throw "no payload files copied from $sourceDir (after exclusions)"
    }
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
if ($env:WSM_HAO_TOOLCHAIN_TARBALL) {
    # Explicitly configured but missing is a misconfiguration, not
    # the documented "not staged" case: fail instead of silently
    # shipping an installer without the toolchain the operator
    # meant to include.
    if (-not (Test-Path $env:WSM_HAO_TOOLCHAIN_TARBALL -PathType Leaf)) {
        throw "WSM_HAO_TOOLCHAIN_TARBALL is set to '$($env:WSM_HAO_TOOLCHAIN_TARBALL)' but that file does not exist; fix the path or unset it to build without the hao-embed toolchain"
    }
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

# Developer-machine debris must not ship, whichever copy path it
# arrived by (Copy-PayloadTree already excludes it; this is the
# backstop for the single-file and filtered copies).
$debris = @(Get-ChildItem -LiteralPath $StageDir -Recurse -Force `
    -ErrorAction SilentlyContinue | Where-Object {
        $_.Name -eq "__pycache__" -or
        $_.Name -in ".DS_Store", "Thumbs.db", "desktop.ini" -or
        (-not $_.PSIsContainer -and $_.Extension -in ".pyc", ".pyo") })
if ($debris.Count -gt 0) {
    throw "staged payload contains developer-machine debris that must not ship: $($debris[0].FullName) (and $($debris.Count - 1) more); remove it from the source tree and re-stage"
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
# The manifest placeholder was written before copying (staging
# marker); the manifest never lists itself.
$files = Get-ChildItem $StageDir -Recurse -File |
    Where-Object { $_.FullName -ine (Join-Path $StageDir "payload-manifest.txt") } |
    Sort-Object FullName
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
    # Inno Setup 6 only: packaging\windows\wsm.iss uses Inno 6
    # facilities (ExecAsOriginalUser, runasoriginaluser), so an
    # Inno Setup 5 compiler is never a usable fallback.
    $candidates = @(
        "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
        "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
        "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe")
    foreach ($candidate in $candidates) {
        if ($candidate -and (Test-Path $candidate -PathType Leaf)) {
            return $candidate
        }
    }
    foreach ($hive in "HKCU:", "HKLM:") {
        foreach ($key in "Inno Setup 6_is1") {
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
function Assert-IsccVersion6($path) {
    # ISCC.exe carries no usable version resource (0.0.0.0), so the
    # version is read from its own banner when the resource says
    # nothing. Running the explicitly configured compiler with /?
    # is the same trust as running it to compile.
    $versionInfo = [Diagnostics.FileVersionInfo]::GetVersionInfo($path)
    $reported = $versionInfo.ProductVersion
    if (-not $reported -or $reported -match "^0\.") {
        $reported = $versionInfo.FileVersion
    }
    $major = 0
    if ($reported -and $reported -match "^(\d+)\.") {
        $major = [int]$Matches[1]
    }
    if ($major -eq 0) {
        # Start-Process with file redirection, not & $path "/?" 2>&1:
        # Windows PowerShell 5.1 wraps native stderr in ErrorRecords
        # and, with ErrorActionPreference Stop, throws instead of
        # returning the banner (observed in CI's PFX step, which
        # runs under powershell.exe while the main build uses pwsh).
        $banner = ""
        $bannerOut = [IO.Path]::GetTempFileName()
        $bannerErr = [IO.Path]::GetTempFileName()
        try {
            Start-Process -FilePath $path -ArgumentList "/?" -Wait `
                -WindowStyle Hidden -RedirectStandardOutput $bannerOut `
                -RedirectStandardError $bannerErr | Out-Null
            $banner = [IO.File]::ReadAllText($bannerOut) +
                [IO.File]::ReadAllText($bannerErr)
        } catch {
            $banner = $_.Exception.Message
        } finally {
            Remove-Item $bannerOut, $bannerErr -Force `
                -ErrorAction SilentlyContinue
        }
        if ($banner -match "Inno Setup (\d+)") {
            $major = [int]$Matches[1]
            $reported = "$major (ISCC banner)"
        }
    }
    if ($major -eq 0) {
        throw "cannot determine the Inno Setup version of $path (version resource: '$reported'); Inno Setup 6 is required"
    }
    if ($major -ne 6) {
        throw "$path is Inno Setup $reported, but Inno Setup 6 is required (packaging\windows\wsm.iss uses Inno 6 facilities; Inno Setup 5 is not supported). Install Inno Setup 6 or point -IsccPath at its ISCC.exe."
    }
}
# An explicitly configured compiler (-IsccPath or $env:ISCC) that
# does not exist is an error, never a silent fallback to whatever
# ISCC happens to be installed.
$explicitIscc = ($IsccPath -ne "" -or [bool]$env:ISCC)
if ($IsccPath -eq "" -and $env:ISCC) { $IsccPath = $env:ISCC }
if ($explicitIscc -and -not (Test-Path $IsccPath -PathType Leaf)) {
    throw "-IsccPath '$IsccPath' does not exist; refusing to fall back to another ISCC.exe. Fix the path or omit -IsccPath (and clear ISCC) to auto-detect Inno Setup 6."
}
if (-not $explicitIscc) { $IsccPath = Find-Iscc }
if (($IsccPath -eq "" -or -not (Test-Path $IsccPath -PathType Leaf)) -and $InstallInno) {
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
if ($IsccPath -eq "" -or -not (Test-Path $IsccPath -PathType Leaf)) {
    throw "ISCC.exe (Inno Setup 6) not found: install Inno Setup 6, pass -IsccPath, or re-run with -InstallInno"
}
Assert-IsccVersion6 $IsccPath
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
        $signToolForInno = $script:SignToolExe
    }
    if (-not $signToolForInno) { $signToolForInno = $script:SignToolExe }
    if ($signToolForInno -match "\s") {
        # ShortPath is the long path unchanged when 8.3 names are
        # disabled on the volume; unquoted, its spaces would split
        # Inno Setup's SignTool command. Quote it (escaping any
        # embedded quote) whenever whitespace remains.
        $signToolForInno = '"' + ($signToolForInno -replace '"', '\"') + '"'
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
