param([string]$VCTools=$env:VCToolsInstallDir, [switch]$Diagnostic)
$name = if ($Diagnostic) {'SarienCheck'} else {'SarienPack'}
$source = if ($Diagnostic) {'diagnostic'} else {'battery'}
$ErrorActionPreference='Stop'
Push-Location (Split-Path $PSScriptRoot)
try {
. ./tools/setup.ps1
./battery/test.ps1
$vc=$VCTools
New-Item -ItemType Directory -Force build/battery | Out-Null
$bin="$vc/bin/Hostx64/x64"
$i='build/c/Include/10.0.26100.0'
$l='build/c/Lib/10.0.26100.0/km/x64'
& "$bin/cl.exe" /nologo /c /kernel /std:c11 /O2 /GS /Z7 /Zp8 /W4 /WX /external:anglebrackets /external:W0 /Zl /X "/I$i/km" "/I$i/km/crt" "/I$i/shared" "/I$vc/include" /Ibuild/c/Include/wdf/kmdf/1.31 /D_AMD64_ /DAMD64 /D_WIN64 /D_WIN32_WINNT=0x0A00 /DNTDDI_VERSION=0x0A000008 /DKMDF_VERSION_MAJOR=1 /DKMDF_VERSION_MINOR=31 /Fobuild/battery/$name.obj "battery/$source.c"
if ($LASTEXITCODE) {throw "MSVC $LASTEXITCODE"}
& "$bin/link.exe" /nologo /driver /kernel /release /subsystem:native,10.0 /machine:x64 /entry:FxDriverEntry /nodefaultlib /dynamicbase /nxcompat /debug /incremental:no /opt:ref /opt:icf /out:build/battery/$name.sys "/libpath:$l" /libpath:build/c/Lib/wdf/kmdf/x64/1.31 build/battery/$name.obj wdfdriverentry.lib wdfldr.lib ntoskrnl.lib hal.lib wmilib.lib battc.lib bufferoverflowfastfailk.lib
if ($LASTEXITCODE) {throw "MS link $LASTEXITCODE"}
python battery/verify.py $name
if ($LASTEXITCODE) {throw 'PE checks'}
if (!$Diagnostic) {
    New-Item -ItemType Directory -Force build/battery/unsigned | Out-Null
    Copy-Item build/battery/SarienPack.sys,battery/SarienPack.inf -Destination build/battery/unsigned
    Write-Host 'Unsigned output in build/battery/unsigned'
}
} finally {Pop-Location}
