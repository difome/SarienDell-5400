#Requires -RunAsAdministrator
# Run once after Intel starts. Never leave the ACPI override for the next boot.
$ErrorActionPreference = 'Stop'
$env:PSModulePath = "$PSHOME\Modules"
if ((Get-CimInstance Win32_BIOS).SMBIOSBIOSVersion -ne 'Google_Sarien.12200.222.0') { throw 'Unsupported firmware' }
$ready = $false
for ($attempt=0; $attempt -lt 20; $attempt++) {
    $panels = @(Get-PnpDevice -Class Monitor -PresentOnly -ErrorAction SilentlyContinue |
        Where-Object { $_.InstanceId -like 'DISPLAY\CMN14E6\*' -and $_.Status -eq 'OK' })
    if ($panels.Count -eq 1) {
        $id = $panels[0].InstanceId
        $parent = (Get-PnpDeviceProperty -InstanceId $id -KeyName DEVPKEY_Device_Parent).Data
        $stack = (Get-PnpDeviceProperty -InstanceId $id -KeyName DEVPKEY_Device_Stack).Data
        if ($parent -notlike 'PCI\VEN_8086&DEV_3EA0&SUBSYS_22128086*') { throw 'Unexpected parent' }
        if ($stack -contains '\Driver\SarienPanel' -and $stack -contains '\Driver\igfx' -and
            (Get-PnpDevice -InstanceId $parent).Status -eq 'OK') {
            $ready = $true
            break
        }
    }
    Start-Sleep -Seconds 2
}
if (!$ready) { throw 'Intel and SarienPanel not ready' }
Start-Sleep -Seconds 3
$key = (Get-PnpDeviceProperty -InstanceId $id -KeyName DEVPKEY_Device_Driver).Data
if ($key -notmatch '^\{4d36e96e-e325-11ce-bfc1-08002be10318\}\\\d{4}$') { throw 'Unexpected class key' }
$path = "HKLM:\SYSTEM\CurrentControlSet\Control\Class\$key"
$name = 'BrightnessControl'
$old = (Get-Item -LiteralPath $path).GetValue($name)
if ($null -ne $old -and $old -ne 2) { throw 'Existing OEM setting' }
try {
    if ($null -eq $old) {
        New-ItemProperty -LiteralPath $path -Name $name -Value 2 -PropertyType DWord | Out-Null
    }
    & "$env:SystemRoot\System32\pnputil.exe" /restart-device $id
    if ($LASTEXITCODE -ne 0) { throw "Monitor restart failed $LASTEXITCODE" }
} finally {
    if ((Get-Item -LiteralPath $path).GetValue($name) -eq 2) {
        Remove-ItemProperty -LiteralPath $path -Name $name
    }
}
Start-Sleep -Seconds 2
if ((Get-Service DisplayEnhancementService).Status -eq 'Running') {
    Restart-Service DisplayEnhancementService
}
Start-Sleep -Seconds 2
$wmi = @(Get-CimInstance -Namespace root/wmi -ClassName WmiMonitorBrightness |
    Where-Object { $_.Active -and $_.InstanceName -eq ($id + '_0') })
if ($wmi.Count -ne 1 -or $wmi[0].Levels -ne 5) { throw 'Panel levels missing' }
