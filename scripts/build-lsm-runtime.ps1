# Compatibility wrapper: the WSM runtime build now lives in
# build-wsm-runtime.ps1 (parameterized; no machine-specific paths).
# This name is kept so existing instructions keep working.
param(
    [string]$WsmRoot = "",
    [string]$Msys2Dir = "C:\msys64",
    [string]$ReimsCheckout = "",
    [switch]$DryRun
)
& (Join-Path $PSScriptRoot "build-wsm-runtime.ps1") `
    -WsmRoot $WsmRoot -Msys2Dir $Msys2Dir -ReimsCheckout $ReimsCheckout -DryRun:$DryRun
exit $LASTEXITCODE
