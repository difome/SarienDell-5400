[CmdletBinding()]
param([ValidateSet('Status','Actions','Functions')][string]$Mode='Status')
$ErrorActionPreference='Stop'
if ($Mode -ne 'Status' -and !([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    $argsLine = '-NoProfile -ExecutionPolicy Bypass -File "' + $PSCommandPath + '" -Mode '+$Mode
    $child=Start-Process "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -Verb RunAs -ArgumentList $argsLine -Wait -PassThru
    if ($child.ExitCode) { throw 'Mode change failed. Run from elevated PowerShell for details.' }
    Write-Host "$Mode selected"
    return
}
$dev=@(Get-PnpDevice -PresentOnly | Where-Object { $_.Status -eq 'OK' -and $_.HardwareID -contains 'HID\VID_18D1&PID_5023&Col03' })
if ($dev.Count -ne 1) { throw 'Expected one SarienI8042 22.0.0.3 settings interface' }
if (!('Sarien.TopRow' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.ComponentModel;
using Microsoft.Win32.SafeHandles;
namespace Sarien {
public static class TopRow {
    [DllImport("cfgmgr32.dll",CharSet=CharSet.Unicode)]
    static extern uint CM_Get_Device_Interface_List_Size(out uint size,ref Guid type,string id,uint flags);
    [DllImport("cfgmgr32.dll",CharSet=CharSet.Unicode)]
    static extern uint CM_Get_Device_Interface_List(ref Guid type,string id,[Out] char[] data,uint size,uint flags);
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]
    static extern SafeFileHandle CreateFile(string path,uint access,uint share,IntPtr sec,uint create,uint flags,IntPtr template);
    [DllImport("hid.dll",SetLastError=true)]
    static extern bool HidD_GetFeature(SafeFileHandle h,[In,Out] byte[] data,int size);
    [DllImport("hid.dll",SetLastError=true)]
    static extern bool HidD_SetFeature(SafeFileHandle h,byte[] data,int size);
    public static int Apply(string id,int mode) {
        Guid type = new Guid("4D1E55B2-F16F-11CF-88CB-001111000030");
        uint size;
        if(CM_Get_Device_Interface_List_Size(out size,ref type,id,0)!=0 || size<2) throw new Exception("No HID path");
        char[] data=new char[size];
        if(CM_Get_Device_Interface_List(ref type,id,data,size,0)!=0) throw new Exception("HID path changed");
        string path=new string(data).Split('\0')[0];
        using(var h=CreateFile(path,mode<0?0u:0xc0000000u,3,IntPtr.Zero,3,0,IntPtr.Zero)) {
            if(h.IsInvalid) throw new Win32Exception();
            if(mode>=0 && !HidD_SetFeature(h,new byte[]{3,(byte)mode},2)) throw new Win32Exception();
            byte[] report={3,255};
            if(!HidD_GetFeature(h,report,2)) throw new Win32Exception();
            if(report[0]!=3 || report[1]>1 || (mode>=0 && report[1]!=mode)) throw new Exception("Mode readback mismatch");
            return report[1];
        }
    }
}
}
'@
}
$key='HKLM:\SYSTEM\CurrentControlSet\Services\SarienI8042\Parameters'
$id=$dev[0].InstanceId
$before=[Sarien.TopRow]::Apply($id,-1)
if ($Mode -eq 'Status') {
    Write-Host "Active FunctionFirst = $before"
    return
}
$value=[int]($Mode -eq 'Functions')
try {
    [void][Sarien.TopRow]::Apply($id,$value)
    New-ItemProperty -LiteralPath $key -Name FunctionFirst -Value $value -PropertyType DWord -Force | Out-Null
} catch {
    [void][Sarien.TopRow]::Apply($id,$before)
    throw
}
Write-Host "$Mode active and saved."
