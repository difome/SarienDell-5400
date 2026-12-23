param([string]$VCTools=$env:VCToolsInstallDir)
$name='SarienI8042'
$source='keyboard'
$ErrorActionPreference='Stop'
Push-Location (Split-Path $PSScriptRoot)
try {
. ./tools/setup.ps1
New-Item -ItemType Directory -Force build/keyboard | Out-Null
& ./build/tool/ziglang/zig.exe cc -Wall -Wextra -Werror keyboard/test.c -o build/keyboard/test.exe
if ($LASTEXITCODE) {throw 'Test compilation failed'}
& ./build/keyboard/test.exe
if ($LASTEXITCODE) {throw 'Test failed'}
$vc=$VCTools
$entry='FxDriverEntry'
$extra=@('wdfdriverentry.lib','wdfldr.lib','vhfkm.lib')
$bin="$vc/bin/Hostx64/x64"
$i='build/c/Include/10.0.26100.0'
$l='build/c/Lib/10.0.26100.0/km/x64'
& "$bin/cl.exe" /nologo /c /kernel /std:c11 /O2 /GS /Z7 /Zp8 /W4 /WX /external:anglebrackets /external:W0 /Zl /X "/I$i/km" "/I$i/km/crt" "/I$i/shared" "/I$vc/include" /Ibuild/c/Include/wdf/kmdf/1.31 /D_AMD64_ /DAMD64 /D_WIN64 /D_WIN32_WINNT=0x0A00 /DNTDDI_VERSION=0x0A000008 /DKMDF_VERSION_MAJOR=1 /DKMDF_VERSION_MINOR=31 /Fobuild/keyboard/$name.obj "keyboard/$source.c"
if ($LASTEXITCODE) {throw "MSVC $LASTEXITCODE"}
& "$bin/link.exe" /nologo /driver /kernel /release /subsystem:native,10.0 /machine:x64 /entry:$entry /nodefaultlib /dynamicbase /nxcompat /debug /incremental:no /opt:ref /opt:icf /out:build/keyboard/$name.sys "/libpath:$l" /libpath:build/c/Lib/wdf/kmdf/x64/1.31 build/keyboard/$name.obj ntoskrnl.lib hal.lib $extra bufferoverflowfastfailk.lib
if ($LASTEXITCODE) {throw "MS link $LASTEXITCODE"}
python keyboard/verify.py $name
if ($LASTEXITCODE) {throw 'PE checks'}

New-Item -ItemType Directory -Force build/keyboard/unsigned | Out-Null
Copy-Item build/keyboard/SarienI8042.sys,keyboard/SarienI8042.inf -Destination build/keyboard/unsigned
Write-Host 'Unsigned output in build/keyboard/unsigned'
} finally {Pop-Location}
