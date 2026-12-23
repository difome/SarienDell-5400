[CmdletBinding()]
param([switch]$CheckOnly,[switch]$FromBuild,[switch]$Resign,[switch]$PauseOnError)
$ErrorActionPreference = 'Stop'
$project = 'brightness'
$win = "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe"
if (![Environment]::Is64BitProcess) { $win = "$env:SystemRoot\Sysnative\WindowsPowerShell\v1.0\powershell.exe" }
$admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
$elevate = !$CheckOnly -and !$admin
if ($elevate -or $PSVersionTable.PSEdition -ne 'Desktop' -or ![Environment]::Is64BitProcess) {
    $options = @()
    $arguments = '-NoProfile -ExecutionPolicy Bypass -File "' + $PSCommandPath + '"'
    if ($CheckOnly) { $options += '-CheckOnly' }
    if ($FromBuild) { $options += '-FromBuild' }
    if ($Resign) { $options += '-Resign' }
    if ($elevate) {
        $process = Start-Process -FilePath $win -ArgumentList ($arguments + ' -PauseOnError ' + ($options -join ' ')) -Verb RunAs -PassThru -Wait
        if ($process.ExitCode) { throw "Installer returned $($process.ExitCode)" }
    } else {
        & $win -NoProfile -ExecutionPolicy Bypass -File $PSCommandPath @options
        if ($LASTEXITCODE) { throw "Installer returned $LASTEXITCODE" }
    }
    return
}
$tools = "$PSScriptRoot\tools"
if (!(Test-Path -LiteralPath "$tools\install-driver.ps1")) { $tools = "$(Split-Path $PSScriptRoot)\tools" }
try {
    & "$tools\install-driver.ps1" -Project $project -CheckOnly:$CheckOnly -FromBuild:$FromBuild -Resign:$Resign
} catch {
    if ($PauseOnError) {
        Write-Warning $_
        Read-Host "Press Enter to exit" | Out-Null
    }
    throw
}
