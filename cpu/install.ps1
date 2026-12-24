[CmdletBinding()]
param([switch]$CheckOnly)
$ErrorActionPreference='Stop'
$name='SarienCpu'
$source=Join-Path $PSScriptRoot 'release\0.1.0.9-x64'
$hashes=@{
    sys='913279EECB5CF1C0281BCD2D3D7AF0D4FD3E663F68F85449D817D94EB85584E8'
    inf='3929CEA19CCFD6242B5D18567857C7A15D7B7F04C477FF7B7297D79E53BA1985'
    cat='9ACE2787F7BA2F37A53C28B93CD73E3C93C0CBB41F6BD83BE6DB101EF0667BD2'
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
$cert=(Get-AuthenticodeSignature -LiteralPath "$source\$name.sys").SignerCertificate
if(!$cert -or $cert.Thumbprint -ne 'C44F5122402285E25EEEB6FA645BC7C3CBED00C9' -or
    (Get-AuthenticodeSignature -LiteralPath "$source\$name.cat").SignerCertificate.Thumbprint -ne $cert.Thumbprint) {
    throw 'Unexpected package signer'
}
$drv=Get-CimInstance Win32_SystemDriver -Filter "Name='SarienCpu'"
if($drv){
    $existing=Join-Path (Split-Path $drv.PathName) 'SarienCpu.inf'
    $installed=(Get-FileHash -LiteralPath $existing).Hash
    if($installed -eq '2940CCB849E09AB71F702767502323194B10BE0FB311AEFE22094B2E639229B9'){
        Write-Host 'Upgrading SarienCpu 0.1.0.2'
    } elseif($installed -eq 'CAFAA1A3FB61ED3E49F1223CBB1D815E94D6693E3B160D1AAB10956F420356D2'){
        Write-Host 'Upgrading SarienCpu 0.1.0.3'
    } elseif($installed -eq 'D9ABD23FF168DBD8E3419F8CA198ED1FA4E646E10E7D1CBAB3AB55C3A156E232'){
        Write-Host 'Upgrading SarienCpu 0.1.0.6'
    } elseif($installed -ne $hashes.inf){
        throw 'A different SarienCpu package is installed. Review the rollback instructions before changing it.'
    }
    if($installed -eq $hashes.inf){
        Write-Host "SarienCpu 0.1.0.9 already installed. State $($drv.State), startup $($drv.StartMode)."
        return
    }
}
$fresh=$cert.NotAfter -le (Get-Date) -or $cert.NotBefore -gt (Get-Date)
Write-Host "SarienCpu 0.1.0.9. Automatic startup. HWP remains enabled until hardware reset. Local signing required: $fresh"
if($CheckOnly){return}
Write-Warning 'Windows may briefly disconnect the touchpad and other devices during installation. Save your work and keep a USB mouse available.'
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
$restart = $drv -and $drv.State -eq 'Running'
if($drv){
    $backup=New-Item -ItemType Directory -Path "$env:ProgramFiles\SarienCpuBackup-$([guid]::NewGuid())"
    Copy-Item -LiteralPath $existing,$drv.PathName,(Join-Path (Split-Path $existing) 'sariencpu.cat') -Destination $backup.FullName
    Write-Host "Previous package saved in $backup"
}
Add-TestPackage $name $package $public $verify
try {
    if($restart){ Stop-Service SarienCpu -ErrorAction Stop }
    & "$env:SystemRoot\System32\pnputil.exe" /add-driver "$package\$name.inf" /install
    $installCode=$LASTEXITCODE
} finally {
    if($restart -and (Get-Service SarienCpu).Status -eq 'Stopped'){Start-Service SarienCpu}
}
if($installCode -eq 3010){Write-Warning 'Restart Windows to finish CPU installation.';return}
if($installCode){throw "CPU installation failed ($installCode)"}
Write-Host 'Restart Windows when ready and check SarienCpu as described in cpu\README.md.'
