#Requires -RunAsAdministrator
# Run after the test-signed panel extension has been installed.
[CmdletBinding(SupportsShouldProcess)]
param([switch]$Undo)
$ErrorActionPreference = 'Stop'
if ((Get-CimInstance Win32_BIOS).SMBIOSBIOSVersion -ne 'Google_Sarien.12200.222.0') { throw 'Unexpected firmware' }
$targets = @(Get-PnpDevice -PresentOnly -Class Monitor | Where-Object InstanceId -like 'DISPLAY\CMN14E6\*')
if ($targets.Count -ne 1) { throw 'Expected one CMN14E6' }
$id = $targets[0].InstanceId
function Read-PanelProperty([string]$Property) {
    (Get-PnpDeviceProperty -InstanceId $id -KeyName "DEVPKEY_Device_$Property").Data
}
if ((Read-PanelProperty Parent) -notlike 'PCI\VEN_8086&DEV_3EA0&SUBSYS_22128086*') { throw 'Unexpected graphics adapter' }
if (!$Undo -and (Read-PanelProperty Stack) -notcontains '\Driver\SarienPanel') { throw 'Install SarienPanel first' }
$key = Read-PanelProperty Driver
if ($key -notmatch '^\{4d36e96e-e325-11ce-bfc1-08002be10318\}\\\d{4}$') { throw 'Unexpected monitor key' }
$path = "HKLM:\SYSTEM\CurrentControlSet\Control\Class\$key"
$property = 'BrightnessControl'
$present = (Get-Item -LiteralPath $path).GetValueNames() -contains $property
if ($present -and (Get-ItemPropertyValue -LiteralPath $path -Name $property) -ne 2) { throw 'Existing OEM setting, stop' }
if ($present -eq (!$Undo)) { Write-Host 'Already configured'; return }
if (!$PSCmdlet.ShouldProcess($id,"Change brightness override and restart monitor and Display Enhancement Service")) { return }
function Restart-Panel {
    pnputil.exe /restart-device $id
    if ($LASTEXITCODE) { throw "Monitor restart returned $LASTEXITCODE" }
    if ((Get-Service DisplayEnhancementService).Status -eq 'Running') {
        Restart-Service -Name DisplayEnhancementService
    }
}
if ($Undo) {
    Remove-ItemProperty -LiteralPath $path -Name $property
    Restart-Panel
} else {
    New-ItemProperty -LiteralPath $path -Name $property -Value 2 -PropertyType DWord | Out-Null
    try {
        Restart-Panel
        Start-Sleep -Seconds 2
        $data = Get-CimInstance -Namespace root/wmi -ClassName WmiMonitorBrightness
        if (!($data | Where-Object { $_.Active -and $_.InstanceName -like "$id*" })) { throw 'Missing brightness interface' }
    } catch {
        Remove-ItemProperty -LiteralPath $path -Name $property
        Restart-Panel
        throw
    }
}
