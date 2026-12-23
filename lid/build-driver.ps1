param([string]$VCTools=$env:VCToolsInstallDir)
$name = 'SarienLid'
$source = 'lid'
$ErrorActionPreference='Stop'
Push-Location (Split-Path $PSScriptRoot)
try {
. ./tools/setup.ps1
./lid/test.ps1
$vc=$VCTools
New-Item -ItemType Directory -Force build/lid | Out-Null
$bin="$vc/bin/Hostx64/x64"
$i='build/c/Include/10.0.26100.0'
$l='build/c/Lib/10.0.26100.0/km/x64'
& "$bin/cl.exe" /nologo /c /kernel /std:c11 /O2 /GS /Z7 /Zp8 /W4 /WX /external:anglebrackets /external:W0 /Zl /X "/I$i/km" "/I$i/km/crt" "/I$i/shared" "/I$vc/include" /Ibuild/c/Include/wdf/kmdf/1.31 /D_AMD64_ /DAMD64 /D_WIN64 /D_WIN32_WINNT=0x0A00 /DNTDDI_VERSION=0x0A000008 /DKMDF_VERSION_MAJOR=1 /DKMDF_VERSION_MINOR=31 /Fobuild/lid/$name.obj "lid/$source.c"
if ($LASTEXITCODE) {throw "MSVC $LASTEXITCODE"}
& "$bin/link.exe" /nologo /driver /kernel /release /subsystem:native,10.0 /machine:x64 /entry:FxDriverEntry /nodefaultlib /dynamicbase /nxcompat /debug /incremental:no /opt:ref /opt:icf /out:build/lid/$name.sys "/libpath:$l" /libpath:build/c/Lib/wdf/kmdf/x64/1.31 build/lid/$name.obj wdfdriverentry.lib wdfldr.lib ntoskrnl.lib hal.lib  bufferoverflowfastfailk.lib
if ($LASTEXITCODE) {throw "MS link $LASTEXITCODE"}
python lid/verify.py $name
if ($LASTEXITCODE) {throw 'PE checks'}
$link=(Resolve-Path "$bin/link.exe").Path
Push-Location build/lid
try {
    & ../tool/ziglang/zig.exe cc -Wall -Wextra -Werror '-Wl,--subsystem,windows' ../../lid/display.c -o Display.exe -luser32
    if ($LASTEXITCODE) {throw 'Display build failed'}
    $sdk='../c/bin/10.0.26100.0/x64'
    & "$sdk/mc.exe" ../../lid/LidSystem.mc
    if ($LASTEXITCODE) {throw 'Message build failed'}
    & "$sdk/rc.exe" /nologo /fo LidSystem.res LidSystem.rc
    if ($LASTEXITCODE) {throw 'Resource build failed'}
    & $link /nologo /dll /noentry /machine:x64 /out:LidSystem.dll LidSystem.res
    if ($LASTEXITCODE) {throw 'Event DLL build failed'}
} finally {Pop-Location}
& {
    New-Item -ItemType Directory -Force build/lid/unsigned | Out-Null
    Copy-Item build/lid/SarienLid.sys,lid/SarienLid.inf,build/lid/Display.exe,build/lid/LidSystem.dll -Destination build/lid/unsigned
    Write-Host 'Unsigned output in build/lid/unsigned'
}
} finally {Pop-Location}
