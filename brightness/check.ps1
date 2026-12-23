# Read-only query for Windows 10 monitor interfaces.
$ErrorActionPreference = 'Stop'
if (!('Sarien.Panel' -as [type])) {
    Add-Type -Namespace Sarien -Name Panel -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("cfgmgr32.dll")]
public static extern uint CM_Get_Device_Interface_List_SizeW(
    out uint length, ref Guid id, IntPtr device, uint flags);
'@
}
# Monitor.sys publishes the panel control interface separately from DXGK.
$ids = @{
    'Monitor brightness' = 'a7029aac-77dd-4ddd-959b-054f5574f4fb'
    'Monitor brightness v3' = 'db524086-ba90-4e1e-be42-894e94ecf289'
}
foreach ($entry in $ids.GetEnumerator()) {
    [guid]$id = $entry.Value
    [uint32]$size = 0
    $result = [Sarien.Panel]::CM_Get_Device_Interface_List_SizeW([ref]$size,[ref]$id,[IntPtr]::Zero,0)
    if ($result) { throw "Configuration Manager error $result" }
    Write-Host "$($entry.Key) present = $($size -gt 1)"
}
foreach ($name in 'WmiMonitorBrightness','WmiMonitorBrightnessMethods') {
    try {
        $items = @(Get-CimInstance -Namespace root/wmi -ClassName $name)
        Write-Host "$name instances = $($items.Count)"
        $items | Format-List InstanceName,Active,CurrentBrightness,Levels
    } catch { Write-Warning "$name $($_.Exception.Message)" }
}
Get-CimInstance Win32_VideoController | Format-Table Name,DriverVersion,CurrentRefreshRate
