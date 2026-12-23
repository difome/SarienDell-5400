[CmdletBinding()]
param([string]$VCTools = $env:VCToolsInstallDir)
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot)
try {
    . ./tools/setup.ps1
    ./touchpad/test.ps1
    ./touchpad/msvc.ps1 -VCTools $VCTools
    New-Item -ItemType Directory -Force build/touchpad/unsigned | Out-Null
    Copy-Item build/SarienElan.sys,touchpad/kmdf/SarienElan.inf -Destination build/touchpad/unsigned
    Write-Host 'Unsigned output in build/touchpad/unsigned'
} finally {
    Pop-Location
}
