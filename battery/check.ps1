$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot)
try {
    $zig = 'build/tool/ziglang/zig.exe'
    if (!(Test-Path $zig)) {
        uv pip install --target build/tool ziglang==0.13.0
        if ($LASTEXITCODE) { throw 'Zig setup failed' }
    }
    & $zig cc -std=c11 -Wall -Wextra -Werror battery/probe.c -o build/power-probe.exe -luser32 -lpowrprof -lcfgmgr32
    if ($LASTEXITCODE) { throw 'Power probe build failed' }
    Get-PnpDevice -PresentOnly | Where-Object InstanceId -Match '^ACPI\\(ACPI0003|PNP0C0A|PNP0C09)\\' |
        Format-Table Status,InstanceId,FriendlyName
    & ./build/power-probe.exe
    if ($LASTEXITCODE) { throw "Power probe failed ($LASTEXITCODE)" }
} finally { Pop-Location }
