param([string]$VCTools=$env:VCToolsInstallDir)
$name="SarienCpu"
$source="cpu/driver.c"
$ErrorActionPreference="Stop"
Push-Location (Split-Path $PSScriptRoot)
try {
. ./tools/setup.ps1
$vc=$VCTools
New-Item -ItemType Directory -Force build/cpu | Out-Null
& build/tool/ziglang/zig.exe cc cpu/test.c -o build/cpu/test.exe
if ($LASTEXITCODE) {throw "Test compilation failed"}
& ./build/cpu/test.exe
if ($LASTEXITCODE) {throw "Offline checks failed"}
$bin="$vc/bin/Hostx64/x64"
$i='build/c/Include/10.0.26100.0'
$l='build/c/Lib/10.0.26100.0/km/x64'
& "$bin/cl.exe" /nologo /c /kernel /std:c11 /O2 /GS /Z7 /Zp8 /W4 /WX /external:anglebrackets /external:W0 /Zl /X "/I$i/km" "/I$i/km/crt" "/I$i/shared" "/I$vc/include" /D_AMD64_ /DAMD64 /D_WIN64 /D_WIN32_WINNT=0x0A00 /DNTDDI_VERSION=0x0A000008 /Fobuild/cpu/$name.obj $source
if ($LASTEXITCODE) {throw "MSVC $LASTEXITCODE"}
& "$bin/link.exe" /nologo /driver /kernel /release /subsystem:native,10.0 /machine:x64 /entry:GsDriverEntry /nodefaultlib /dynamicbase /nxcompat /debug /incremental:no /opt:ref /opt:icf /out:build/cpu/$name.sys "/libpath:$l" build/cpu/$name.obj wdmsec.lib wdmguid.lib ntoskrnl.lib hal.lib bufferoverflowfastfailk.lib
if ($LASTEXITCODE) {throw "MS link $LASTEXITCODE"}
python cpu/verify.py $name
if ($LASTEXITCODE) { throw 'Image checks failed' }
} finally { Pop-Location }
