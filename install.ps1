[CmdletBinding()]
param([switch]$CheckOnly,[switch]$DownloadOnly,[switch]$FromBuild,[switch]$Resign,[switch]$Machine)
$ErrorActionPreference = 'Stop'
$win = "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe"
if (![Environment]::Is64BitProcess) { $win = "$env:SystemRoot\Sysnative\WindowsPowerShell\v1.0\powershell.exe" }
$options = @()
foreach ($key in 'CheckOnly','DownloadOnly','FromBuild','Resign','Machine') {
    if (Get-Variable $key -ValueOnly) { $options += "-$key" }
}
if ($PSVersionTable.PSEdition -ne 'Desktop' -or ![Environment]::Is64BitProcess) {
    & $win -NoProfile -ExecutionPolicy Bypass -File $PSCommandPath @options
    if ($LASTEXITCODE) { throw "Setup failed ($LASTEXITCODE)" }
    return
}
$intel = "$PSScriptRoot\intel\install.ps1"
$center = "$PSScriptRoot\intel\CommandCenter.ps1"
if ($DownloadOnly) {
    & $intel -DownloadOnly -CheckOnly:$CheckOnly
    & $center -DownloadOnly -CheckOnly:$CheckOnly
    Write-Host 'Intel packages ready. Copy the entire setup folder, including intel\cache.'
    return
}
$pc = Get-CimInstance Win32_ComputerSystem
if ($pc.Model -ne 'Sarien' -or $pc.Manufacturer -ne 'Dell Inc.' -or
    (Get-CimInstance Win32_BIOS).SMBIOSBIOSVersion -ne 'Google_Sarien.12200.222.0') { throw 'Unsupported Sarien model or firmware' }
if ((Get-ItemPropertyValue 'HKLM:\SYSTEM\CurrentControlSet\Control' SystemStartOptions) -notmatch '(^|\s)TESTSIGNING(\s|$)') {
    throw 'Setup requires Windows Test Mode. No boot changes were made.'
}
$admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
$errorsFound = @()
if (!$Machine) {
    # Finish downloads before a network driver can interrupt connectivity.
    & $intel -Prepare -CheckOnly:$CheckOnly
    $app = Get-AppxPackage AppUp.IntelGraphicsExperience
    if ($app) { Write-Host "Intel Graphics Command Center $($app.Version)" }
    elseif ($CheckOnly) { Write-Host 'Intel Graphics Command Center 1.100.5688.0 required' }
    else {
        try { & $center -DownloadOnly }
        catch { $errorsFound += "Command Center download failed. $_" }
    }
}
if ($admin -or $CheckOnly) {
    if (!$CheckOnly) {
        try { & $intel } catch { $errorsFound += "Intel drivers. $_" }
    }
    try {
        & "$PSScriptRoot\tools\install-driver.ps1" -Project all -CheckOnly:$CheckOnly -FromBuild:$FromBuild -Resign:$Resign
    } catch { $errorsFound += "Sarien drivers. $_" }
    foreach ($component in 'lid','cpu') {
        try { & "$PSScriptRoot\$component\install.ps1" -CheckOnly:$CheckOnly }
        catch { $errorsFound += "$component setup. $_" }
    }
} elseif (!$Machine) {
    $argsLine = '-NoProfile -ExecutionPolicy Bypass -File "' + $PSCommandPath + '" -Machine ' + ($options -join ' ')
    $child = Start-Process -FilePath $win -ArgumentList $argsLine -Verb RunAs -Wait -PassThru
    if ($child.ExitCode) { $errorsFound += 'Driver setup incomplete. See elevated window for details.' }
} else { throw 'Administrator rights required' }
# Use the original user account for AppX even if UAC used different credentials.
if (!$Machine -and !$CheckOnly -and !$errorsFound.Where({ $_ -like 'Command Center download*' })) {
    try { & $center } catch { $errorsFound += "Command Center. $_" }
}
if ($errorsFound.Count) {
    $errorsFound | ForEach-Object { Write-Warning $_ }
    if ($Machine -and !$CheckOnly) { Read-Host 'Press Enter to close' | Out-Null }
    throw 'Setup incomplete. Review the messages above.'
}
Write-Host 'Done.'
