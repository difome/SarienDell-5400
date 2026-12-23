# Extract only the signing tools from the hash-pinned Microsoft NuGet packages.
function Get-SigningTools([string]$Directory,[string]$Build) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $version = '10.0.26100.6584'
    $kits = @(
        @{ Id='sdk.cpp'; Arch='x64'; Hash='5D31B38205BDD9AC761B4CB39FBBC6B7209B01C11194324AFC674D7D119483A0'
           Names=@('signtool.exe','mssign32.dll','wintrust.dll') },
        @{ Id='wdk.x64'; Arch='x86'; Hash='C393D03DFB640B5C92F546B32F6770EF68CD3AAF691956E7D66D8E2C28A1B55E'
           Names=@('Inf2Cat.exe','aitstatic.exe','WindowsProtectedFiles.xml',
               'Microsoft.UniversalStore.HardwareWorkflow.Cabinets.dll',
               'Microsoft.UniversalStore.HardwareWorkflow.Catalogs.dll',
               'Microsoft.UniversalStore.HardwareWorkflow.InfReader.dll',
               'Microsoft.UniversalStore.HardwareWorkflow.SubmissionBuilder.dll') }
    )
    foreach ($kit in $kits) {
        $id = $kit.Id
        $archive = "$Directory\$id.zip"
        if (Test-Path -LiteralPath "$Build\$id.zip") {
            Copy-Item -LiteralPath "$Build\$id.zip" -Destination $archive
        } else {
            $pkg = "microsoft.windows.$id"
            Write-Host "Downloading $pkg $version from NuGet"
            $ProgressPreference = 'SilentlyContinue'
            Invoke-WebRequest -UseBasicParsing -Uri "https://api.nuget.org/v3-flatcontainer/$pkg/$version/$pkg.$version.nupkg" -OutFile $archive
        }
        if ((Get-FileHash -LiteralPath $archive).Hash -ne $kit.Hash) { throw "Unexpected $id archive" }
        $dest = New-Item -ItemType Directory -Path "$Directory\$($kit.Arch)"
        $zip = [IO.Compression.ZipFile]::OpenRead($archive)
        try {
            foreach ($file in $kit.Names) {
                $entry = $zip.GetEntry("c/bin/10.0.26100.0/$($kit.Arch)/$file")
                if (!$entry) { throw "Missing $file in $id" }
                [IO.Compression.ZipFileExtensions]::ExtractToFile($entry,"$dest\$file")
            }
        } finally { $zip.Dispose() }
    }
}

function New-DriverSignature($Name,$Package,$Tools,$HasSignature) {
    $sys = "$Package\$Name.sys"
    $tool = "$Tools\x64\signtool.exe"
    if ($HasSignature) {
        & $tool remove /s $sys | Out-Host
        if ($LASTEXITCODE) { throw 'Could not prepare a clean copy of the SYS' }
    }
    $cert = New-SelfSignedCertificate -Subject "CN=$Name test $([guid]::NewGuid())" -Type CodeSigningCert -KeyExportPolicy NonExportable -HashAlgorithm SHA256 -KeyLength 3072 -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddYears(1)
    $id = $cert.Thumbprint
    try {
        & $tool sign /sha1 $id /fd SHA256 $sys | Out-Host
        if ($LASTEXITCODE) { throw 'SYS signing failed' }
        & "$Tools\x86\Inf2Cat.exe" "/driver:$Package" /os:10_VB_X64 /uselocaltime | Out-Host
        if ($LASTEXITCODE) { throw 'Catalog generation failed' }
        & $tool sign /sha1 $id /fd SHA256 "$Package\$Name.cat" | Out-Host
        if ($LASTEXITCODE) { throw 'Catalog signing failed' }
        return [System.Security.Cryptography.X509Certificates.X509Certificate2]::new($cert.RawData)
    } finally {
        Remove-Item -LiteralPath "Cert:\CurrentUser\My\$id" -DeleteKey -Force
    }
}

function Add-TestPackage($Name,$Package,$PublicCert,$VerifyTool) {
    # Only add public certificates. Leave any pre-existing trust untouched.
    $added = @()
    $id = $PublicCert.Thumbprint
    if ($PublicCert.HasPrivateKey -or !$id) { throw 'Expected a public certificate' }
    Write-Host "Temporary signer $id"
    try {
        foreach ($storeName in 'Root','TrustedPublisher') {
            $path = "Cert:\LocalMachine\$storeName\$id"
            if (Test-Path -LiteralPath $path) { continue }
            $store = [System.Security.Cryptography.X509Certificates.X509Store]::new($storeName,'LocalMachine')
            try {
                $store.Open('ReadWrite')
                $store.Add($PublicCert)
                $added += $path
            } finally { $store.Close() }
        }
        if ($VerifyTool) {
            & $VerifyTool verify /pa "$Package\$Name.sys" | Out-Host
            if ($LASTEXITCODE) { throw 'SYS verification failed' }
            foreach ($ext in 'sys','inf') {
                & $VerifyTool verify /pa /c "$Package\$Name.cat" "$Package\$Name.$ext" | Out-Host
                if ($LASTEXITCODE) { throw "Catalog verification failed for $ext" }
            }
        }
        # Stage first. Remove temporary trust before any device restart.
        & "$env:SystemRoot\System32\pnputil.exe" /add-driver "$Package\$Name.inf" | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "Driver Store staging failed ($LASTEXITCODE)" }
    } finally {
        foreach ($path in $added) {
            Remove-Item -LiteralPath $path -Force -ErrorAction Continue
        }
        foreach ($path in $added) {
            if (Test-Path -LiteralPath $path) { throw "Check remaining certificate $path" }
        }
    }
}
