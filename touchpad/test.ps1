$ErrorActionPreference='Stop'
Push-Location (Split-Path $PSScriptRoot)
try {
$zig='./build/tool/ziglang/zig.exe'
foreach ($name in 'synthetic','protocol') {
& $zig cc -std=c11 -Wall -Wextra -Werror "touchpad/tests/$name.c" -o "build/$name.exe"
if ($LASTEXITCODE) { throw 'compile' }
& "./build/$name.exe"
if ($LASTEXITCODE) { throw 'tests' }
}
} finally { Pop-Location }
