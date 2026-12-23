# Only retire older Sarien packages for a verified, running replacement.
# No device removal, /force, /uninstall, registry changes or reboot.
function Get-SarienRevision($Text) {
    if ($Text -match '(?im)^DriverVer\s*=[^,\r\n]+,\s*(\d+\.\d+\.\d+\.\d+)\s*$') {
        return [version]$Matches[1]
    }
}
function Get-RetiredSarien($Name,$Hardware,$Inf) {
    if ($Name -notin 'SarienElan','SarienI8042','SarienPack','SarienPanel','SarienKeys') { throw 'Unknown package' }
    $targets = @(Get-PnpDevice -PresentOnly | Where-Object { $_.HardwareID -contains $Hardware })
    if ($targets.Count -ne 1 -or $targets[0].Status -ne 'OK') { return }
    $stack = (Get-PnpDeviceProperty -InstanceId $targets[0].InstanceId -KeyName DEVPKEY_Device_Stack).Data
    if ($stack -notcontains "\Driver\$Name") { return }
    $driver = Get-CimInstance Win32_SystemDriver -Filter "Name='$Name'"
    if ($driver.State -ne 'Running') { return }
    $live = Join-Path (Split-Path $driver.PathName.Trim('"')) "$Name.inf"
    if (!(Test-Path -LiteralPath $live) -or
        (Get-FileHash -LiteralPath $live).Hash -ne (Get-FileHash -LiteralPath $Inf).Hash) { return }
    $text = Get-Content -LiteralPath $live -Raw
    $version = Get-SarienRevision $text
    if (!$version) { return }
    $extension = $null
    if ($text -match '(?im)^ExtensionId\s*=\s*(\{[a-f0-9-]+\})') { $extension=$Matches[1] }
    $names = @($Name)
    if ($Name -eq 'SarienPack') { $names += 'SarienCheck' }
    $bound = @(Get-CimInstance Win32_PnPSignedDriver | ForEach-Object { $_.InfName })
    foreach ($file in Get-ChildItem -LiteralPath "$env:SystemRoot\INF" -Filter 'oem*.inf' -File) {
        if ($file.Name -notmatch '^oem\d+\.inf$' -or $bound -contains $file.Name) { continue }
        $old = Get-Content -LiteralPath $file.FullName -Raw
        if ($old -notmatch '(?im)^CatalogFile\s*=\s*(Sarien\w+)\.cat\s*$') { continue }
        $service = $Matches[1]
        if ($service -notin $names -or $old -notmatch "(?im)^AddService\s*=\s*$service\s*," -or
            $old -notmatch ('(?im),\s*'+[regex]::Escape($Hardware)+'\s*$') -or
            $old -notmatch '(?im)^Provider(Name)?\s*=\s*"Sarien (local project|Drivers Project)"\s*$') { continue }
        if ($extension -and $old -notmatch ('(?im)^ExtensionId\s*=\s*'+[regex]::Escape($extension)+'\s*$')) { continue }
        $revision = Get-SarienRevision $old
        if (!$revision -or $revision -ge $version) { continue }
        [pscustomobject]@{ Published=$file.Name; Service=$service; Version=$revision.ToString()
            Hash=(Get-FileHash -LiteralPath $file.FullName).Hash }
    }
}
function Backup-SarienPackages($Packages,$Directory) {
    foreach ($old in $Packages) {
        $dir = (New-Item -ItemType Directory -Path (Join-Path $Directory $old.Published)).FullName
        & "$env:SystemRoot\System32\pnputil.exe" /export-driver $old.Published $dir | Out-Host
        if ($LASTEXITCODE -or (Get-FileHash -LiteralPath "$dir\$($old.Service).inf").Hash -ne $old.Hash -or
            !(Test-Path -LiteralPath "$dir\$($old.Service).sys") -or !(Test-Path -LiteralPath "$dir\$($old.Service).cat")) {
            throw "Backup failed for $($old.Published)"
        }
    }
}
function Remove-RetiredSarien($Packages,$Directory) {
    foreach ($old in $Packages) {
        $oem = $old.Published
        if ($oem -notmatch '^oem\d+\.inf$' -or
            (Get-FileHash -LiteralPath "$Directory\$oem\$($old.Service).inf").Hash -ne $old.Hash -or
            (Get-FileHash -LiteralPath "$env:SystemRoot\INF\$oem").Hash -ne $old.Hash) { throw "Package changed: $oem" }
        & "$env:SystemRoot\System32\pnputil.exe" /delete-driver $oem | Out-Host
        if ($LASTEXITCODE) { Write-Warning "Windows kept $oem. No forced removal." }
    }
}
function Update-SarienStore($Name,$Hardware,$Inf,[bool]$Preview) {
    $obsolete = @(Get-RetiredSarien $Name $Hardware $Inf)
    if (!$obsolete.Count) { return }
    Write-Host "Older $Name packages: $($obsolete.Published -join ', ')"
    if ($Preview) { return }
    $dir = (New-Item -ItemType Directory -Path "$env:ProgramFiles\SarienBackup-$([guid]::NewGuid())").FullName
    Write-Host "Rollback files: $dir"
    Backup-SarienPackages $obsolete $dir
    Remove-RetiredSarien $obsolete $dir
}
