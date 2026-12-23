[CmdletBinding()]
param([string]$VCTools = $env:VCToolsInstallDir)
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot)
try {
    if (!$VCTools) {
        $local = 'build/ms/Contents/VC/Tools/MSVC/14.44.35207'
        $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
        if (Test-Path "$local/bin/Hostx64/x64/cl.exe") {
            $VCTools = $local
        } elseif (Test-Path $vswhere) {
            $vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
            if ($vs) {
                $version = (Get-Content "$vs/VC/Auxiliary/Build/Microsoft.VCToolsVersion.default.txt" -Raw).Trim()
                $VCTools = "$vs/VC/Tools/MSVC/$version"
            }
        }
    }
    if (!$VCTools -or !(Test-Path "$VCTools/bin/Hostx64/x64/cl.exe")) {
        throw 'Install VS 2022 C++ x64 tools or pass -VCTools with your MSVC version directory.'
    }
    python tools/kits.py
    if ($LASTEXITCODE) {throw 'Windows kit download or hash check failed'}
    if (!(Test-Path build/tool/ziglang/zig.exe)) {
        uv pip install --target build/tool ziglang==0.13.0
        if ($LASTEXITCODE) {throw 'Zig setup failed'}
    }
    if (!(Test-Path build/inspect/pefile.py)) {
        uv pip install --target build/inspect pefile==2024.8.26
        if ($LASTEXITCODE) {throw 'PE checker setup failed'}
    }
    ./touchpad/test.ps1
    ./touchpad/msvc.ps1 -VCTools $VCTools
    New-Item -ItemType Directory -Force build/touchpad/unsigned | Out-Null
    Copy-Item build/SarienElan.sys,touchpad/kmdf/SarienElan.inf -Destination build/touchpad/unsigned
    Write-Host 'Unsigned output in build/touchpad/unsigned'
} finally {
    Pop-Location
}
