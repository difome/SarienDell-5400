[CmdletBinding()]
param([switch]$CheckOnly)
$ErrorActionPreference='Stop'
$name='SarienCpu'
$source=Join-Path $PSScriptRoot 'release\0.1.0.2-x64'
$hashes=@{
    sys='F5985AF212488FB1B69122C3AF15201DE566AA73A9E66BDFA59E2B66DA4B7827'
    inf='2940CCB849E09AB71F702767502323194B10BE0FB311AEFE22094B2E639229B9'
    cat='782AB9CD3AB935E1A6825EF7270AE7E5FD0664D150AF865C7C6ABE4ABB95F797'
}
$pc=Get-CimInstance Win32_ComputerSystem
$cpu=Get-CimInstance Win32_Processor
if ($pc.Model -ne 'Sarien' -or $pc.Manufacturer -ne 'Dell Inc.' -or
    (Get-CimInstance Win32_BIOS).SMBIOSBIOSVersion -ne 'Google_Sarien.12200.222.0' -or
    (Get-CimInstance Win32_OperatingSystem).BuildNumber -ne '19044' -or
    ![Environment]::Is64BitProcess -or $pc.HypervisorPresent -or
    $cpu.Name -notmatch 'i5-8265U' -or $cpu.NumberOfCores -ne 4 -or $cpu.NumberOfLogicalProcessors -ne 8) {
    throw 'Requires Sarien i5-8265U, matching firmware and Windows 10 x64 build 19044 without a hypervisor.'
}
if ((Get-ItemPropertyValue 'HKLM:\SYSTEM\CurrentControlSet\Control' SystemStartOptions) -notmatch '(^|\s)TESTSIGNING(\s|$)') {
    throw 'Windows Test Mode required.'
}
foreach($ext in $hashes.Keys) {
    if ((Get-FileHash -LiteralPath "$source\$name.$ext").Hash -ne $hashes[$ext]) {throw "Unexpected $ext file"}
}
$drv=Get-CimInstance Win32_SystemDriver -Filter "Name='SarienCpu'"
if($drv){
    $existing=Join-Path (Split-Path $drv.PathName) 'SarienCpu.inf'
    if(!(Test-Path $existing) -or (Get-FileHash $existing).Hash -ne $hashes.inf){
        throw 'A different SarienCpu package is installed. Review the rollback instructions before changing it.'
    }
    Write-Host "SarienCpu 0.1.0.2 already installed. State $($drv.State), startup $($drv.StartMode)."
    return
}
$cert=(Get-AuthenticodeSignature -LiteralPath "$source\$name.sys").SignerCertificate
if(!$cert -or $cert.Thumbprint -ne '976B3F75208C69C2AD1E238BD292D0E37EAB5886' -or
    (Get-AuthenticodeSignature -LiteralPath "$source\$name.cat").SignerCertificate.Thumbprint -ne $cert.Thumbprint) {
    throw 'Unexpected package signer'
}
$fresh=$cert.NotAfter -le (Get-Date) -or $cert.NotBefore -gt (Get-Date)
Write-Host "SarienCpu 0.1.0.2. Automatic startup. HWP remains enabled until hardware reset. Local signing required: $fresh"
if($CheckOnly){return}
if(!([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)){
    $result=Start-Process "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -ArgumentList ('-NoProfile -ExecutionPolicy Bypass -File "'+$PSCommandPath+'"') -Verb RunAs -Wait -PassThru
    if($result.ExitCode){throw 'CPU installation failed'}
    return
}
Add-Type -AssemblyName System.Windows.Forms
if([System.Windows.Forms.SystemInformation]::PowerStatus.PowerLineStatus -ne 'Online'){throw 'Connect AC power first.'}
$root=Split-Path $PSScriptRoot
. "$root\tools\sign.ps1"
$package=$source
$verify=$null
if($fresh){
    $work=(New-Item -ItemType Directory -Path (Join-Path $env:TEMP ("SarienCpu-"+[guid]::NewGuid()))).FullName
    $package=(New-Item -ItemType Directory -Path "$work\package").FullName
    Copy-Item -LiteralPath "$source\$name.sys","$source\$name.inf" -Destination $package
    Get-SigningTools $work "$root\build"
    $cert=New-DriverSignature $name $package $work $true
    $verify="$work\x64\signtool.exe"
}
$public=[Security.Cryptography.X509Certificates.X509Certificate2]::new($cert.RawData)
Add-TestPackage $name $package $public $verify
& "$env:SystemRoot\System32\pnputil.exe" /add-driver "$package\$name.inf" /install
if($LASTEXITCODE -eq 3010){Write-Warning 'Restart Windows to finish CPU installation.';return}
if($LASTEXITCODE){throw "CPU installation failed ($LASTEXITCODE)"}
Write-Host 'Restart Windows when ready and check SarienCpu as described in cpu\README.md.'
