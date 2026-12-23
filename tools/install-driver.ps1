[CmdletBinding()]
param(
    [ValidateSet('all','battery','touchpad','brightness','keys')][string]$Project,
    [switch]$CheckOnly, [switch]$FromBuild, [switch]$Resign
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
. "$PSScriptRoot\sign.ps1"
. "$PSScriptRoot\cleanup.ps1"
$catalog = Get-Content -LiteralPath "$PSScriptRoot\packages.json" -Raw | ConvertFrom-Json

function Test-RunningPackage($Device,$Name,$Sys,$Inf) {
    $driver = Get-CimInstance Win32_SystemDriver -Filter "Name='$Name'"
    if (!$driver -or $driver.State -ne 'Running') { return $false }
    $dev = Get-PnpDevice -InstanceId $Device
    $stack = (Get-PnpDeviceProperty -InstanceId $Device -KeyName DEVPKEY_Device_Stack).Data
    if ($dev.Status -ne 'OK' -or $stack -notcontains "\Driver\$Name") { return $false }
    $path = $driver.PathName.Trim('"') -replace '^\\\?\?\\',''
    $path = $path -replace '^\\SystemRoot\\',"$env:SystemRoot\"
    if (!(Test-Path -LiteralPath $path)) { return $false }
    $activeInf = Join-Path (Split-Path $path) "$Name.inf"
    return ((Test-Path -LiteralPath $activeInf) -and
        (Get-FileHash -LiteralPath $activeInf).Hash -eq (Get-FileHash -LiteralPath $Inf).Hash -and
        (Get-ImageHash $path) -eq (Get-ImageHash $Sys))
}

# Compare installed payloads across different test signatures. Full package hashes
# are checked separately before trusting the release signer.
function Get-ImageHash($File) {
    $data = [IO.File]::ReadAllBytes($File)
    $pe = [BitConverter]::ToInt32($data,60)
    if ($pe -lt 64 -or $pe -gt ($data.Length-264) -or
        [BitConverter]::ToUInt32($data,$pe) -ne 0x4550 -or
        [BitConverter]::ToUInt16($data,$pe+4) -ne 0x8664 -or
        [BitConverter]::ToUInt16($data,$pe+24) -ne 0x20b) { throw "Expected AMD64 PE32+ in $File" }
    $directory = $pe+24+112+32
    $offset = [BitConverter]::ToUInt32($data,$directory)
    $size = [BitConverter]::ToUInt32($data,$directory+4)
    $length = $data.Length
    if ($size) {
        if ($offset -lt ($directory+8) -or ($offset+$size) -ne $length) { throw 'Unexpected certificate directory' }
        $length = $offset
    }
    [array]::Clear($data,$pe+24+64,4)
    [array]::Clear($data,$directory,8)
    $sha = [Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($sha.ComputeHash($data,0,$length)) }
    finally { $sha.Dispose() }
}

function Find-Target($Item) {
    $found = @($devices | Where-Object { $_.HardwareID -contains $Item.hardware })
    if ($found.Count -eq 0) { return }
    if ($found.Count -ne 1) { throw "Multiple devices match $($Item.hardware)" }
    $dev = $found[0]
    if ($Item.project -eq 'battery') {
        if ($devices.InstanceId -like 'ACPI\PNP0C0A\*') { throw 'Native ACPI battery detected' }
        if ($dev.Service -and $dev.Service -notin 'SarienPack','SarienCheck') { throw "Battery target in use by $($dev.Service)" }
    }
    if ($Item.project -eq 'brightness') {
        $parent = (Get-PnpDeviceProperty -InstanceId $dev.InstanceId -KeyName DEVPKEY_Device_Parent).Data
        if ($parent -notlike 'PCI\VEN_8086&DEV_3EA0&SUBSYS_22128086*') { throw 'Unexpected panel parent' }
        $key = (Get-PnpDeviceProperty -InstanceId $dev.InstanceId -KeyName DEVPKEY_Device_Driver).Data
        $value = (Get-ItemProperty -LiteralPath "HKLM:\SYSTEM\CurrentControlSet\Control\Class\$key").BrightnessControl
        if ($null -ne $value -and $value -ne 2) { throw 'Existing OEM brightness policy' }
    }
    if ($Item.project -eq 'keys' -and ($dev.HardwareID -notcontains 'HID_DEVICE_SYSTEM_CONSUMER' -or
        $devices.Service -notcontains 'SarienI8042')) { return }
    return $dev.InstanceId
}

function Install-Package($Item) {
    $name = $Item.name
    $id = $Item.project
    $homeDir = Join-Path $root $id
    if (Test-Path -LiteralPath "$root\$name.inf") { $homeDir = $root }
    $source = "$homeDir\release\$($Item.version)-x64"
    if ($homeDir -eq $root) { $source = $root }
    if ($FromBuild) { $source = "$root\build\$id\unsigned" }
    $sys = "$source\$name.sys"
    $inf = "$source\$name.inf"
    $cat = "$source\$name.cat"
    $fresh = $FromBuild -or $Resign
    if (!(Test-Path -LiteralPath $sys) -or !(Test-Path -LiteralPath $inf)) { throw "Missing package in $source" }
    if ((Get-FileHash -LiteralPath $inf).Hash -ne $Item.inf) { throw 'Unexpected INF. Check the package manifest.' }
    if (!$FromBuild) {
        if ((Get-FileHash -LiteralPath $sys).Hash -ne $Item.sys -or
            (Get-FileHash -LiteralPath $cat).Hash -ne $Item.cat) { throw 'Release integrity check failed' }
        $cert = (Get-AuthenticodeSignature -LiteralPath $sys).SignerCertificate
        if (!$cert -or $cert.Thumbprint -ne $Item.signer -or
            (Get-AuthenticodeSignature -LiteralPath $cat).SignerCertificate.Thumbprint -ne $Item.signer -or
            $cert.NotAfter -le (Get-Date) -or $cert.NotBefore -gt (Get-Date)) { $fresh = $true }
    }
    if ($id -eq 'keys' -and $devices.Service -contains 'SarienI8042' -and
        ($devices | Where-Object { $_.Status -eq 'OK' -and $_.HardwareID -contains 'HID\VID_18D1&PID_5023&Col02' })) {
        Write-Host 'Brightness keys are built into the active keyboard. Skipping legacy filter.'
        return 'Integrated'
    }
    $device = Find-Target $Item
    if (!$device) {
        if ($Project -ne 'all') { throw "Missing hardware or prerequisite for $name" }
        Write-Warning "$name skipped. Missing $($Item.hardware) or prerequisite."
        return 'Skipped'
    }
    if ($id -eq 'touchpad') {
        $current = Get-PnpDevice -InstanceId $device
        if ($current.Service -and $current.Service -ne $name) {
            if ($current.Status -ne 'OK') { throw "Resolve the existing touchpad binding ($($current.Service)) first" }
            Write-Host "Keeping existing touchpad driver $($current.Service)"
            return 'Kept'
        }
    }
    if ($id -eq 'keys' -and !$CheckOnly -and !(Get-CimInstance -Namespace root/wmi WmiMonitorBrightness -ErrorAction SilentlyContinue | Where-Object Active)) {
        throw 'No active brightness control. Install SarienPanel first.'
    }
    $active = Test-RunningPackage $device $name $sys $inf
    $action = if ($active) {'Already running'} elseif ($fresh) {'Sign locally and install'} else {'Install verified release'}
    Write-Host "$name $($Item.version) - $action"
    if ($CheckOnly) {
        if ($active) { Update-SarienStore $name $Item.hardware $inf $true }
        return 'Checked'
    }
    if (!$active) {
        $package = (New-Item -ItemType Directory -Path "$work\$name").FullName
        Copy-Item -LiteralPath $inf,$sys -Destination $package
        $verify = $null
        if ($fresh) {
            if (!$script:toolsReady) {
                Get-SigningTools $work "$root\build"
                $script:toolsReady = $true
            }
            $public = New-DriverSignature $name $package $work (!$FromBuild)
            $verify = "$work\x64\signtool.exe"
        } else {
            Copy-Item -LiteralPath $cat -Destination $package
            $public = [System.Security.Cryptography.X509Certificates.X509Certificate2]::new($cert.RawData)
        }
        foreach ($ext in 'inf','sys','cat') {
            if ($fresh -and $ext -ne 'inf') { continue }
            if ((Get-FileHash -LiteralPath "$package\$name.$ext").Hash -ne $Item.$ext) { throw "Unexpected $ext copy" }
        }
        Add-TestPackage $name $package $public $verify
        & "$env:SystemRoot\System32\pnputil.exe" /add-driver "$package\$name.inf" /install | Out-Host
        if ($LASTEXITCODE -eq 3010) { return 'Restart required' }
        if ($LASTEXITCODE -ne 0) { throw "Device installation failed ($LASTEXITCODE)" }
        for ($i=0; $i -lt 8; $i++) {
            Start-Sleep -Seconds 1
            if (Test-RunningPackage $device $name "$package\$name.sys" "$package\$name.inf") { $active=$true; break }
        }
        if (!$active) { throw 'Package staged, but expected driver is not active. Check Device Manager.' }
    }
    if ($id -eq 'brightness') {
        & "$homeDir\setup-startup.ps1" | Out-Host
        $modulePath = $env:PSModulePath
        try { & "$env:ProgramFiles\SarienPanel\start-panel.ps1" | Out-Host }
        finally { $env:PSModulePath = $modulePath }
        if (!(Get-CimInstance -Namespace root/wmi WmiMonitorBrightness | Where-Object { $_.Active -and $_.InstanceName -like "$device*" })) {
            throw 'Monitor started without a brightness interface'
        }
    }
    Update-SarienStore $name $Item.hardware $inf $false
    return 'Ready'
}

if (![Environment]::Is64BitProcess -or [Environment]::OSVersion.Version.Build -lt 19041) { throw 'Use Windows 10 x64 build 19041 or newer' }
if ((Get-ItemPropertyValue 'HKLM:\SYSTEM\CurrentControlSet\Control' SystemStartOptions) -notmatch '(?i)(^|\s)TESTSIGNING(\s|$)') {
    throw 'Windows Test Mode is required. No boot settings were changed.'
}
$machine = Get-CimInstance Win32_ComputerSystem
if ($machine.Model -ne 'Sarien' -or $machine.Manufacturer -ne 'Dell Inc.' -or
    (Get-CimInstance Win32_BIOS).SMBIOSBIOSVersion -ne 'Google_Sarien.12200.222.0') { throw 'Unsupported Sarien model or firmware' }
$devices = @(Get-PnpDevice -PresentOnly)
$selected = @($catalog | Where-Object { $Project -eq 'all' -or $_.project -eq $Project })
if (!$selected.Count) { throw 'No matching packages' }
$toolsReady = $false
$work = $null
$incomplete = $false
try {
    if (!$CheckOnly) {
        $work = (New-Item -ItemType Directory -Path "$env:ProgramFiles\SarienSetup-$([guid]::NewGuid())").FullName
    }
    foreach ($item in $selected) {
        try {
            if ($Project -eq 'all' -and $item.project -eq 'keys' -and
                ($devices.HardwareID -notcontains 'HID\VID_18D1&PID_5022&Col02')) {
                Write-Host 'Using SarienI8042 with integrated brightness keys'
                & "$root\keyboard\install.ps1" -CheckOnly:$CheckOnly -FromBuild:$FromBuild
                continue
            }
            $result = Install-Package $item
            Write-Host "$($item.name) - $result"
            if ($result -in 'Skipped','Restart required') { $incomplete=$true }
        } catch {
            $incomplete=$true
            Write-Warning "$($item.name) - $($_.Exception.Message)"
        }
    }
} finally {
    if ($work -and (Split-Path $work) -eq $env:ProgramFiles -and (Split-Path $work -Leaf) -match '^SarienSetup-[0-9a-f-]{36}$') {
        Remove-Item -LiteralPath $work -Recurse -Force
    }
}
if ($incomplete) { throw 'Setup incomplete. See individual results above. No automatic restart.' }
Write-Host 'All selected checks passed.'
