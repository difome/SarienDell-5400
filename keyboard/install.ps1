[CmdletBinding()]
param([switch]$CheckOnly,[switch]$FromBuild,[switch]$ReplaceExisting)
$ErrorActionPreference='Stop'
if ($PSVersionTable.PSEdition -ne 'Desktop' -or ![Environment]::Is64BitProcess) {
    throw 'Use 64-bit Windows PowerShell 5.1 or Install.cmd'
}
$root = Split-Path $PSScriptRoot
if (Test-Path -LiteralPath "$PSScriptRoot\tools\sign.ps1") { $root = $PSScriptRoot }
$source = "$PSScriptRoot\release\22.0.0.3-x64"
if ($FromBuild) { $source = "$root\build\keyboard\unsigned" }
. "$root\tools\sign.ps1"
. "$root\tools\cleanup.ps1"
$name = 'SarienI8042'
$infHash = '464C3002188C8F6726E922A98DE1446B09511BA9C838926F3962AE0D8E5CA1C0'
$sysHash = '36BB92AC991481F9E3644094268C3FD021DF4C40D32763A80A9992ADA5979B34'
function Confirm-Files($Folder) {
    if ((Get-FileHash -LiteralPath "$Folder\$name.inf").Hash -ne $infHash) { throw 'Unexpected keyboard INF' }
    if (!$FromBuild -and (Get-FileHash -LiteralPath "$Folder\$name.cat").Hash -ne 'ABD1706BA531F435DE228BA9E87BB843E877A4C445E7192711409E6965A2A43A') { throw 'Unexpected catalog' }
    if (!$FromBuild -and (Get-FileHash -LiteralPath "$Folder\$name.sys").Hash -ne $sysHash) { throw 'Unexpected keyboard SYS' }
}
function Find-Root {
    Get-PnpDevice | Where-Object { $_.HardwareID -contains 'Root\SarienI8042Vhf' -or $_.Service -eq $name }
}
function Test-USB {
    foreach ($dev in Get-PnpDevice -PresentOnly -Class Keyboard | Where-Object Status -eq 'OK') {
        $id = $dev.InstanceId
        for ($i=0; $i -lt 6 -and $id; $i++) {
            if ($id -like 'USB\VID_*') { return $true }
            if ($id -like 'ROOT\*') { break }
            $id = (Get-PnpDeviceProperty -InstanceId $id -KeyName DEVPKEY_Device_Parent).Data
        }
    }
    return $false
}
function Confirm-Port {
    $prt = Get-CimInstance Win32_SystemDriver -Filter "Name='i8042prt'"
    $devices = Get-PnpDevice -PresentOnly
    if (($prt -and $prt.State -ne 'Stopped') -or
        ($devices | Where-Object { $_.Service -eq 'i8042prt' -or $_.InstanceId -match '^ACPI\\(PNP03|PNP0F|GOOG000A)' })) {
        throw 'Another i8042 owner may be present. Do not disable it or force installation.'
    }
}
$pc = Get-CimInstance Win32_ComputerSystem
if ($pc.Manufacturer -ne 'Dell Inc.' -or $pc.Model -ne 'Sarien' -or
    (Get-CimInstance Win32_BIOS).SMBIOSBIOSVersion -ne 'Google_Sarien.12200.222.0' -or
    [Environment]::OSVersion.Version.Build -ne 19044) { throw 'Expected Sarien with tested BIOS and Windows 10 build 19044' }
if ((Get-ItemPropertyValue 'HKLM:\SYSTEM\CurrentControlSet\Control' SystemStartOptions) -notmatch '(^|\s)TESTSIGNING(\s|$)') { throw 'Test Mode required' }
Confirm-Files $source
Confirm-Port
if (!('Sarien.KeyboardRoot' -as [type])) { Add-Type -Path "$PSScriptRoot\RootDevice.cs" }
$found = @(Find-Root)
if ($found.Count -gt 1) { throw 'More than one keyboard root' }
$old = $null
if ($found.Count) {
    $device = $found[0]
    if ($device.Status -ne 'OK' -or $device.HardwareID -notcontains 'Root\SarienI8042Vhf' -or $device.Service -ne $name) {
        throw 'Unexpected or inactive keyboard root'
    }
    $old = Get-CimInstance Win32_PnPSignedDriver | Where-Object DeviceID -eq $device.InstanceId
    Write-Host "Existing keyboard $($old.DriverVersion) $($old.InfName)"
    if ($old.DriverVersion -notin '21.59.40.755','22.0.0.1','22.0.0.2','22.0.0.3' -or $old.InfName -notmatch '^oem\d+\.inf$') { throw 'Unknown base version' }
} else { Write-Host 'Fresh keyboard root required' }
$current = $old -and $old.DriverVersion -eq '22.0.0.3'
if ($current -and ($CheckOnly -or ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator))) {
    Write-Host 'Already installed'
    Update-SarienStore $name 'Root\SarienI8042Vhf' "$source\$name.inf" $CheckOnly.IsPresent
    return
}
$usb = Test-USB
Write-Host "USB backup keyboard detected: $usb"
if ($CheckOnly) { return }
if ($old -and !$current -and !$usb) { throw 'Connect a working USB keyboard first' }
if ($old -and !$current -and !$ReplaceExisting) { throw 'Existing base preserved. Use -ReplaceExisting only for a planned upgrade.' }
if (!([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    $argsLine = '-NoProfile -ExecutionPolicy Bypass -File "' + $PSCommandPath + '"'
    if ($ReplaceExisting) { $argsLine += ' -ReplaceExisting' }
    if ($FromBuild) { $argsLine += ' -FromBuild' }
    $child = Start-Process "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -ArgumentList $argsLine -Verb RunAs -PassThru -Wait
    if ($child.ExitCode) { throw 'Setup failed. Repeat checks in elevated PowerShell.' }
    return
}
$pnputil = "$env:SystemRoot\System32\pnputil.exe"
if ($old) {
    $backup = (New-Item -ItemType Directory -Path "$env:ProgramData\Sarien-Keyboard-$([guid]::NewGuid())").FullName
    & $pnputil /export-driver $old.InfName $backup
    if ($LASTEXITCODE -or !(Test-Path -LiteralPath "$backup\$name.sys")) { throw 'Backup failed' }
    Write-Host "Rollback package $backup"
}
$work = (New-Item -ItemType Directory -Path "$env:ProgramFiles\SarienSetup-$([guid]::NewGuid())").FullName
$lock = [Threading.Mutex]::new($false,'Global\SarienI8042-Install')
$ownsLock = $false
try {
    try { $ownsLock = $lock.WaitOne(0) }
    catch [Threading.AbandonedMutexException] { $ownsLock = $true }
    if (!$ownsLock) { throw 'Another Sarien keyboard installation is already running' }
    $pkg = (New-Item -ItemType Directory -Path "$work\package").FullName
    Copy-Item -LiteralPath "$source\$name.inf","$source\$name.sys" -Destination $pkg
    $verify = $null
    if (!$FromBuild) {
        Copy-Item -LiteralPath "$source\$name.cat" -Destination $pkg
        $signer = (Get-AuthenticodeSignature -LiteralPath "$pkg\$name.sys").SignerCertificate
        if ($signer.Thumbprint -ne '683E4DB5ABD722D6FB2430704AA1CB0B26DC669F') { throw 'Unexpected signer' }
    }
    Confirm-Files $pkg
    if ($FromBuild -or (Get-Date) -ge $signer.NotAfter -or (Get-Date) -lt $signer.NotBefore) {
        Get-SigningTools $work "$root\build"
        if (!$FromBuild) { Remove-Item -LiteralPath "$pkg\$name.cat" }
        $public = New-DriverSignature $name $pkg $work (!$FromBuild)
        $verify = "$work\x64\signtool.exe"
    } else {
        $public = [System.Security.Cryptography.X509Certificates.X509Certificate2]::new($signer.RawData)
    }
    if ($old -and !(Test-USB)) { throw 'USB keyboard disconnected' }
    Confirm-Port
    if (@(Find-Root).Count -ne $found.Count) { throw 'Keyboard root changed' }
    Add-TestPackage $name $pkg $public $verify
    if (!$old) {
        if (@(Find-Root).Count) { throw 'Keyboard root appeared during staging. Recheck before continuing.' }
        [Sarien.KeyboardRoot]::Create()
    }
    & $pnputil /add-driver "$pkg\$name.inf" /install
    if ($LASTEXITCODE -eq 3010) { throw 'Windows requested a restart. No restart performed.' }
    if ($LASTEXITCODE) { throw "PnPUtil failed $LASTEXITCODE" }
    for ($i=0;$i -lt 10;$i++) {
        Start-Sleep -Seconds 1
        $hid = Get-PnpDevice -PresentOnly -Class Keyboard | Where-Object { $_.HardwareID -contains 'HID\VID_18D1&PID_5023&Col01' -and $_.Status -eq 'OK' }
        if ($hid) {
            Write-Host 'New VHF keyboard present. Test input with USB backup attached.'
            Update-SarienStore $name 'Root\SarienI8042Vhf' "$source\$name.inf" $false
            return
        }
    }
    throw 'No new keyboard. Check the active INF and follow the rollback instructions.'
} finally {
    if ($ownsLock) { $lock.ReleaseMutex() }
    $lock.Dispose()
    if ((Split-Path $work) -eq $env:ProgramFiles -and (Split-Path $work -Leaf) -match '^SarienSetup-[0-9a-f-]{36}$') {
        Remove-Item -LiteralPath $work -Recurse -Force
    }
}
