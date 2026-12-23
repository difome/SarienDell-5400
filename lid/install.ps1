[CmdletBinding()]
param([switch]$CheckOnly)
$ErrorActionPreference='Stop'
$name='SarienLid'
$source=Join-Path $PSScriptRoot 'release\0.1.0.2-x64'
$hashes=@{
    'SarienLid.sys'='932FE13BF1BB2A93D78395B85622CED3D6A9EEB5F7909AC7335C7C7D182C7E13'
    'SarienLid.inf'='706E566CB54780A7C3A27582B12AC0FBDD3A442259F2E65166C5D06CD6020359'
    'SarienLid.cat'='E3B3A71130CF65A66DED681556696AB7E1744E2F918EE7704943896EA63E1CC8'
    'Display.exe'='65F7E386E8C82E95D7A1D68B84F0C5016E302E35EB50B980B86B45B34171A4C5'
    'LidSystem.dll'='F75A30D21BC1D04D9D0B43BA28F8CC1DAB91CAAC16FE23AAA0B33C55158FCCE9'
}
$pc=Get-CimInstance Win32_ComputerSystem
if($pc.Model -ne 'Sarien' -or $pc.Manufacturer -ne 'Dell Inc.' -or
    (Get-CimInstance Win32_BIOS).SMBIOSBIOSVersion -ne 'Google_Sarien.12200.222.0' -or
    ![Environment]::Is64BitProcess -or [Environment]::OSVersion.Version.Build -ne 19044){
    throw 'Expected Sarien, tested firmware and Windows 10 x64 build 19044'
}
if((Get-ItemPropertyValue 'HKLM:\SYSTEM\CurrentControlSet\Control' SystemStartOptions) -notmatch '(^|\s)TESTSIGNING(\s|$)'){throw 'Test Mode required'}
foreach($file in $hashes.Keys){
    if((Get-FileHash -LiteralPath "$source\$file").Hash -ne $hashes[$file]){throw "Unexpected $file"}
}
$ids=(Get-PnpDevice -PresentOnly).InstanceId
foreach($id in 'ACPI\PNP0C09\1','ACPI\PNP0C0D\1'){
    if($ids -notcontains $id){throw "Missing $id"}
}
function Find-LidRoot {
    Get-PnpDevice | Where-Object { $_.HardwareID -contains 'Root\SarienLid' -or $_.Service -eq 'SarienLid' }
}
function Test-LidRoot($device){
    if($device.HardwareID -notcontains 'Root\SarienLid'){throw 'Unexpected lid binding'}
    if(!$device.Service -and $device.Status -ne 'OK'){return $false}
    $version=(Get-PnpDeviceProperty -InstanceId $device.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data
    if($device.Service -ne $name -or $version -notin '0.1.0.1','0.1.0.2'){throw "Unknown lid version $version"}
    return ($version -eq '0.1.0.2' -and $device.Status -eq 'OK')
}
$devices=@(Find-LidRoot)
if($devices.Count -gt 1){throw 'Multiple lid roots'}
$current=$devices.Count -eq 1 -and (Test-LidRoot $devices[0])
if(!('Sarien.LidRoot' -as [type])){Add-Type -Path "$PSScriptRoot\RootDevice.cs"}
$dir="$env:ProgramFiles\SarienLid"
$event='HKLM:\SYSTEM\CurrentControlSet\Services\EventLog\System\SarienLid'
if((Test-Path $event) -and (Get-ItemProperty $event).EventMessageFile -ne "$dir\LidSystem.dll"){throw 'Existing event source conflict'}
if(Test-Path $dir){
    if((Get-Item $dir).Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Unexpected helper directory'}
    foreach($file in 'Display.exe','LidSystem.dll'){
        if((Test-Path "$dir\$file") -and (((Get-Item "$dir\$file").Attributes -band [IO.FileAttributes]::ReparsePoint) -or
            (Get-FileHash "$dir\$file").Hash -ne $hashes[$file])){throw "Unexpected installed $file"}
    }
}
$cert=(Get-AuthenticodeSignature -LiteralPath "$source\$name.sys").SignerCertificate
if(!$cert -or $cert.Thumbprint -ne 'B8F8111F757D17A7AC0D0C7280BD7D2DEA613CDD' -or
    (Get-AuthenticodeSignature -LiteralPath "$source\$name.cat").SignerCertificate.Thumbprint -ne $cert.Thumbprint) {
    throw 'Unexpected package signer'
}
$fresh=$cert.NotAfter -le (Get-Date) -or $cert.NotBefore -gt (Get-Date)
Write-Host "SarienLid 0.1.0.2 active: $current. Lid close keeps Windows awake on AC and battery."
if($CheckOnly){
    & "$PSScriptRoot\register-task.ps1" -CheckOnly
    return
}
if(!([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)){
    $result=Start-Process "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -ArgumentList ('-NoProfile -ExecutionPolicy Bypass -File "'+$PSCommandPath+'"') -Verb RunAs -Wait -PassThru
    if($result.ExitCode){throw 'Lid installation failed'}
    return
}
$lock=[Threading.Mutex]::new($false,'Global\SarienLid-Install')
$held=$false
try {
    try {$held=$lock.WaitOne(0)} catch [Threading.AbandonedMutexException] {$held=$true}
    if(!$held){throw 'Another lid setup is running'}
    if(!$current){
        $root=Split-Path $PSScriptRoot
        . "$root\tools\sign.ps1"
        $package=$source
        $verify=$null
        if($fresh){
            $work=(New-Item -ItemType Directory -Path (Join-Path $env:ProgramFiles ("SarienLid-"+[guid]::NewGuid()))).FullName
            $package=(New-Item -ItemType Directory -Path "$work\package").FullName
            Copy-Item -LiteralPath "$source\$name.sys","$source\$name.inf" -Destination $package
            Get-SigningTools $work "$root\build"
            $cert=New-DriverSignature $name $package $work $true
            $verify="$work\x64\signtool.exe"
        }
        $public=[Security.Cryptography.X509Certificates.X509Certificate2]::new($cert.RawData)
        Add-TestPackage $name $package $public $verify
        if(@(Find-LidRoot).Count -ne $devices.Count){throw 'Lid root changed'}
        if(!$devices.Count){[Sarien.LidRoot]::Create()}
        & "$env:SystemRoot\System32\pnputil.exe" /add-driver "$package\$name.inf" /install
        if($LASTEXITCODE -eq 3010){throw 'Restart Windows and repeat setup to finish the lid task'}
        if($LASTEXITCODE){throw "Lid installation failed ($LASTEXITCODE)"}
        $found=@(Find-LidRoot)
        if($found.Count -ne 1 -or !(Test-LidRoot $found[0])){throw 'Check Device Manager and repeat setup'}
    }
    if(!(Test-Path $dir)){New-Item -ItemType Directory $dir | Out-Null}
    foreach($file in 'Display.exe','LidSystem.dll'){
        if(!(Test-Path "$dir\$file")){Copy-Item -LiteralPath "$source\$file" -Destination $dir}
        if((Get-FileHash "$dir\$file").Hash -ne $hashes[$file]){throw "Copy failed for $file"}
    }
    if(!(Test-Path $event)){New-Item $event | Out-Null}
    New-ItemProperty -Path $event -Name EventMessageFile -Value "$dir\LidSystem.dll" -PropertyType ExpandString -Force | Out-Null
    New-ItemProperty -Path $event -Name TypesSupported -Value 4 -PropertyType DWord -Force | Out-Null
    & "$PSScriptRoot\register-task.ps1"
    $power="$env:SystemRoot\System32\powercfg.exe"
    $scheme=[regex]::Match((& $power /getactivescheme | Out-String),'[0-9a-fA-F-]{36}').Value
    if(!$scheme){throw 'Cannot identify active power plan'}
    foreach($mode in '/setacvalueindex','/setdcvalueindex'){
        & $power $mode $scheme SUB_BUTTONS LIDACTION 0
        if($LASTEXITCODE){throw 'Cannot set lid close policy'}
        & $power $mode $scheme SUB_BUTTONS LIDOPENWAKE 1
        if($LASTEXITCODE){throw 'Cannot set lid open policy'}
    }
    & $power /setactive $scheme
    if($LASTEXITCODE){throw 'Cannot apply lid settings'}
} finally {
    if($held){$lock.ReleaseMutex()}
    $lock.Dispose()
}
