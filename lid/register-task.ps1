param([switch]$CheckOnly)
$ErrorActionPreference='Stop'
$dir=Join-Path $env:ProgramFiles 'SarienLid'
$task='SarienLid-Display'
$session=(Get-Process -Id $PID).SessionId
$shell=Get-CimInstance Win32_Process -Filter "Name='explorer.exe' AND SessionId=$session" | Select-Object -First 1
if(!$shell){throw 'Run setup from the signed-in Windows desktop'}
$sid=(Invoke-CimMethod -InputObject $shell -MethodName GetOwnerSid).Sid
if($sid -notmatch '^S-1-5-21-[0-9-]+$'){throw 'Cannot identify the desktop user'}
$existing=Get-ScheduledTask -TaskPath '\' -TaskName $task -ErrorAction SilentlyContinue
if($existing -and (@($existing.Actions).Count -ne 1 -or $existing.Actions.Execute -ne "$dir\Display.exe")){throw 'Task name already in use'}
if(!$CheckOnly -and !(Test-Path "$dir\Display.exe")){throw 'Missing app'}
$xml=@"
<Task version="1.4" xmlns="http://schemas.microsoft.com/windows/2004/02/mit/task">
 <RegistrationInfo><Description>Apply the current Sarien lid position to the display once per lid change.</Description></RegistrationInfo>
 <Triggers><EventTrigger><Enabled>true</Enabled><Subscription>&lt;QueryList&gt;&lt;Query Id="0" Path="System"&gt;&lt;Select Path="System"&gt;*[System[Provider[@Name='SarienLid'] and (EventID=1 or EventID=2)]]&lt;/Select&gt;&lt;/Query&gt;&lt;/QueryList&gt;</Subscription></EventTrigger></Triggers>
 <Principals><Principal id="User"><UserId>$sid</UserId><LogonType>InteractiveToken</LogonType><RunLevel>LeastPrivilege</RunLevel></Principal></Principals>
 <Settings>
  <MultipleInstancesPolicy>Queue</MultipleInstancesPolicy>
  <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries><StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>
  <StartWhenAvailable>false</StartWhenAvailable>
  <WakeToRun>false</WakeToRun>
  <ExecutionTimeLimit>PT10S</ExecutionTimeLimit>
 </Settings>
 <Actions Context="User"><Exec><Command>$dir\Display.exe</Command><WorkingDirectory>$dir</WorkingDirectory></Exec></Actions>
</Task>
"@
if($CheckOnly){[xml]$xml | Out-Null; return}
Register-ScheduledTask -TaskName $task -TaskPath '\' -Force -Xml $xml|Format-Table State,TaskName
