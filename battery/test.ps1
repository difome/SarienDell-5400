$ErrorActionPreference='Stop'
Push-Location (Split-Path $PSScriptRoot)
try {
    $zig='build/tool/ziglang/zig.exe'
    if (!(Test-Path $zig)) {
        uv pip install --target build/tool ziglang==0.13.0
        if ($LASTEXITCODE) { throw 'Zig setup failed' }
    }
    New-Item -ItemType Directory -Force build/battery | Out-Null
    foreach ($case in 'reading','notifications') {
        & $zig cc -std=c11 -Wall -Wextra -Werror "battery/tests/$case.c" -o "build/battery/$case.exe"
        if ($LASTEXITCODE) {throw "Build failed for $case"}
        & "./build/battery/$case.exe"
        if ($LASTEXITCODE) {throw "Test failed for $case"}
    }
} finally { Pop-Location }
