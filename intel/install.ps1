[CmdletBinding()]
param([switch]$CheckOnly,[switch]$DownloadOnly,[switch]$Prepare,
    [ValidateSet('all','gpu','ethernet','wifi','buttons','bt')][string]$Component='all')
$ErrorActionPreference='Stop'
$packages = Get-Content -Raw -LiteralPath "$PSScriptRoot\packages.json" | ConvertFrom-Json
$cache = "$PSScriptRoot\cache"
$ProgressPreference='SilentlyContinue'
if (!$DownloadOnly) {
    $pc = Get-CimInstance Win32_ComputerSystem
    if ($pc.Model -ne 'Sarien' -or $pc.Manufacturer -ne 'Dell Inc.' -or
        ![Environment]::Is64BitProcess -or [Environment]::OSVersion.Version.Build -lt 19041) { throw 'Expected Sarien, Windows 10 x64 19041+' }
    $devices = Get-PnpDevice -PresentOnly
    $drivers = Get-CimInstance Win32_PnPSignedDriver
    if (!$CheckOnly -and !$Prepare -and !([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        $argsLine = '-NoProfile -ExecutionPolicy Bypass -File "' + $PSCommandPath + '" -Component ' + $Component
        $child = Start-Process "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -Verb RunAs -ArgumentList $argsLine -Wait -PassThru
        if ($child.ExitCode) { throw 'Intel setup incomplete. Run as administrator for details.' }
        return
    }
}
foreach ($p in $packages) {
    if ($Component -ne 'all' -and $Component -ne $p.id) { continue }
    $cab = "$cache\$($p.id).cab"
    Write-Host "$($p.name) $($p.version)"
    if (!$DownloadOnly) {
        $dev = @($devices | Where-Object InstanceId -like "$($p.device)*")
        if ($dev.Count -ne 1) { Write-Warning 'Expected one matching device. Skipping.'; continue }
        $current = $drivers | Where-Object DeviceID -eq $dev[0].InstanceId
        if (@($current).Count -gt 1) { throw "Multiple driver records for $($p.name)" }
        if ($current.DriverProviderName -and $current.DriverProviderName -notlike 'Intel*' -and
            $current.DriverProviderName -notlike 'Microsoft*' -and $dev[0].Status -eq 'OK') {
            Write-Host "Keeping existing driver from $($current.DriverProviderName)"
            continue
        }
        if ($current.DriverProviderName -like 'Intel*' -and [version]$current.DriverVersion -ge [version]$p.version) {
            Write-Host "Keeping $($current.DriverVersion)"
            continue
        }
    }
    if (!(Test-Path -LiteralPath $cab)) {
        Write-Host "Download $($p.url)"
        if ($CheckOnly) { continue }
        if (!(Test-Path -LiteralPath $cache)) { New-Item -ItemType Directory -Path $cache | Out-Null }
        Invoke-WebRequest -UseBasicParsing -Uri $p.url -OutFile "$cab.partial"
        if ((Get-FileHash -LiteralPath "$cab.partial").Hash -ne $p.sha256) { throw "Invalid download $cab" }
        Move-Item -LiteralPath "$cab.partial" -Destination $cab
    }
    if ((Get-FileHash -LiteralPath $cab).Hash -ne $p.sha256) { throw "Invalid cached package $cab" }
    if ($CheckOnly -or $DownloadOnly -or $Prepare) { continue }
    $dir = (New-Item -ItemType Directory -Path "$env:ProgramFiles\SarienIntel-$([guid]::NewGuid())").FullName
    try {
        $copy = "$dir\package.cab"
        Copy-Item -LiteralPath $cab -Destination $copy
        if ((Get-FileHash -LiteralPath $copy).Hash -ne $p.sha256) { throw 'Invalid CAB copy' }
        & "$env:SystemRoot\System32\expand.exe" '-F:*' $copy $dir | Out-Null
        if ($LASTEXITCODE) { throw 'Extraction failed' }
        $inf = Join-Path $dir $p.inf
        if ((Get-FileHash -LiteralPath $inf).Hash -ne $p.infHash) { throw 'Unexpected INF' }
        & "$env:SystemRoot\System32\pnputil.exe" /add-driver $inf /install
        if ($LASTEXITCODE -eq 3010) { Write-Warning 'Restart required'; continue }
        if ($LASTEXITCODE) { throw "PnPUtil error $LASTEXITCODE" }
        $after = Get-CimInstance Win32_PnPSignedDriver | Where-Object DeviceID -eq $dev[0].InstanceId
        if ($after.DriverVersion -ne $p.version) { throw "Staged. Windows selected $($after.DriverVersion). Check Device Manager." }
    } finally {
        if ((Split-Path $dir) -eq $env:ProgramFiles -and (Split-Path $dir -Leaf) -match '^SarienIntel-[0-9a-f-]{36}$') {
            Remove-Item -LiteralPath $dir -Recurse -Force
        }
    }
}
