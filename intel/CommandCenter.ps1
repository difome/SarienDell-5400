[CmdletBinding()]
param([switch]$CheckOnly,[switch]$DownloadOnly)
$ErrorActionPreference='Stop'
$cache = "$PSScriptRoot\cache\igcc"
$hash = '0362CD6A1D737BC97908093115894024298096035C58DC0F33331DDA50C2012F'
if ($PSVersionTable.PSEdition -ne 'Desktop') { throw 'Use Windows PowerShell 5.1 or CommandCenter.cmd' }
$app = Get-AppxPackage -Name AppUp.IntelGraphicsExperience
if ($app) {
    Write-Host "Installed $($app.PackageFullName)"
    if (!$DownloadOnly) {
        if ($app.Version -ne '1.100.5688.0') { throw 'Existing version differs. No replacement attempted.' }
        return
    }
}
if (!(Test-Path -LiteralPath $cache)) {
    Write-Host 'Need WinGet with msstore or a prepared cache\igcc folder.'
    if ($CheckOnly) { return }
    & winget.exe download --id 9PLFNLNT3G5G --source msstore --architecture x64 --skip-license --download-directory $cache
    if ($LASTEXITCODE) { throw 'Download incomplete. Check WinGet and package terms.' }
}
$files = Get-ChildItem -LiteralPath $cache -Recurse -File
$bundle = @($files | Where-Object { $_.Extension -in '.appxbundle','.msixbundle' -and (Get-FileHash -LiteralPath $_.FullName).Hash -eq $hash })
if ($bundle.Count -ne 1) { throw 'Expected Microsoft bundle 1.100.5688.0. Check cache or catalog version.' }
Write-Host 'Verified Intel Graphics Command Center 1.100.5688.0'
if ($CheckOnly -or $DownloadOnly) { return }
Add-Type -AssemblyName System.IO.Compression.FileSystem
$deps = foreach ($file in $files) {
    if ($file.Extension -notin '.appx','.msix') { continue }
    $zip = [IO.Compression.ZipFile]::OpenRead($file.FullName)
    try {
        $reader = New-Object IO.StreamReader($zip.GetEntry('AppxManifest.xml').Open())
        try { $identity = ([xml]$reader.ReadToEnd()).Package.Identity } finally { $reader.Dispose() }
        if ($identity.Name -in 'Microsoft.VCLibs.140.00','Microsoft.NET.Native.Framework.2.2','Microsoft.NET.Native.Runtime.2.2' -and
            $identity.ProcessorArchitecture -in 'x64','neutral' -and
            $identity.Publisher -eq 'CN=Microsoft Corporation, O=Microsoft Corporation, L=Redmond, S=Washington, C=US') {
            $installed = Get-AppxPackage -Name $identity.Name | Where-Object { $_.Architecture -in 'X64','Neutral' -and [version]$_.Version -ge [version]$identity.Version }
            if (!$installed) { $file.FullName }
        }
    } finally { $zip.Dispose() }
}
$params = @{ Path=$bundle[0].FullName }
if ($deps) { $params.DependencyPath = @($deps) }
Add-AppxPackage @params
if ((Get-AppxPackage AppUp.IntelGraphicsExperience).Version -ne '1.100.5688.0') { throw 'Check installed application version' }
