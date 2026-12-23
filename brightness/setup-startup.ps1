#Requires -RunAsAdministrator
# Automatic startup repair for the SarienPanel 0.1.0.4 Windows 10 package.
param([switch]$Undo)
$ErrorActionPreference = 'Stop'
$task = 'SarienPanel-Startup'
$folder = Join-Path ([Environment]::GetFolderPath('ProgramFiles')) 'SarienPanel'
$file = Join-Path $folder 'start-panel.ps1'
$exe = "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe"
$arguments = '-NoLogo -NoProfile -NonInteractive -File "' + $file + '"'
function Test-PanelScript {
    $a=[IO.File]::ReadAllText($file).Replace("`r`n","`n")
    $b=[IO.File]::ReadAllText("$PSScriptRoot\start-panel.ps1").Replace("`r`n","`n")
    return $a -ceq $b
}
$newArguments=$arguments.Replace('-File ', '-ExecutionPolicy Bypass -File ')
$existing = Get-ScheduledTask -TaskPath '\' -TaskName $task -ErrorAction SilentlyContinue
if ($Undo) {
    if (!$existing -or $existing.Actions.Execute -ne $exe -or $existing.Actions.Arguments -notin $arguments,$newArguments -or $existing.State -eq 'Running') { throw 'Task missing, changed or running' }
    Unregister-ScheduledTask -TaskName $task -TaskPath '\' -Confirm:$false
    if ((Test-PanelScript)) {
        Remove-Item -LiteralPath $file
        if (!(Get-ChildItem -LiteralPath $folder -Force)) { [IO.Directory]::Delete($folder) }
    }
    return
}
if ($existing -and @($existing.Actions).Count -eq 1 -and $existing.Actions.Execute -eq $exe -and
    $existing.Actions.Arguments -in $arguments,$newArguments -and $existing.State -eq 'Ready' -and
    (Test-PanelScript)) { return }
if ($existing -or (Test-Path -LiteralPath $folder)) { throw 'Existing task or folder' }
if ((Get-CimInstance Win32_BIOS).SMBIOSBIOSVersion -ne 'Google_Sarien.12200.222.0') { throw 'Unexpected firmware' }
New-Item -ItemType Directory -Path $folder | Out-Null
$acl = Get-Acl -LiteralPath $folder
$acl.SetAccessRuleProtection($true,$false)
foreach ($sid in 'S-1-5-18','S-1-5-32-544') {
    $acl.AddAccessRule([Security.AccessControl.FileSystemAccessRule]::new(
        [Security.Principal.SecurityIdentifier]::new($sid),'FullControl','ContainerInherit,ObjectInherit','None','Allow'))
}
Set-Acl -LiteralPath $folder -AclObject $acl
Copy-Item -LiteralPath "$PSScriptRoot\start-panel.ps1" -Destination $file
if ((Get-FileHash $file).Hash -ne (Get-FileHash "$PSScriptRoot\start-panel.ps1").Hash) { throw 'Copy mismatch' }
$action = New-ScheduledTaskAction -Execute $exe -Argument $newArguments -WorkingDirectory $folder
$trigger = New-ScheduledTaskTrigger -AtStartup
$trigger.Delay = 'PT12S'
$settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit (New-TimeSpan -Minutes 3) -MultipleInstances IgnoreNew
$principal = New-ScheduledTaskPrincipal -UserId 'SYSTEM' -LogonType ServiceAccount -RunLevel Highest
Register-ScheduledTask -TaskPath '\' -TaskName $task -Action $action -Trigger $trigger -Settings $settings -Principal $principal -Description 'Initialize the Sarien CMN14E6 brightness slider once after Intel graphics starts.' | Out-Null
