# Read-only. GUID_DEVINTERFACE_BRIGHTNESS, _2 and _3 from the WDK.
$ErrorActionPreference = 'Stop'
if (!('Sarien.Panel' -as [type])) {
    Add-Type -Namespace Sarien -Name Panel -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("cfgmgr32.dll")]
public static extern uint CM_Get_Device_Interface_List_SizeW(
    out uint length, ref Guid id, IntPtr device, uint flags);
'@
}
$ids = 'fde5bba4-b3f9-46fb-bdaa-0728ce3100b4',
       '148a3c98-0ecd-465a-b634-b05f195f7739',
       '197a4a6e-0391-4322-96ea-c2760f881d3a'
foreach ($value in $ids) {
    [guid]$id = $value
    [uint32]$size = 0
    $result = [Sarien.Panel]::CM_Get_Device_Interface_List_SizeW([ref]$size,[ref]$id,[IntPtr]::Zero,0)
    if ($result) { throw "Configuration Manager error $result" }
    Write-Host "Brightness v$($ids.IndexOf($value)+1) present = $($size -gt 1)"
}
foreach ($name in 'WmiMonitorBrightness','WmiMonitorBrightnessMethods') {
    try {
        $items = @(Get-CimInstance -Namespace root/wmi -ClassName $name)
        Write-Host "$name instances = $($items.Count)"
        $items | Format-List InstanceName,Active,CurrentBrightness,Levels
    } catch { Write-Warning "$name $($_.Exception.Message)" }
}
Get-CimInstance Win32_VideoController | Format-Table Name,DriverVersion,CurrentRefreshRate
