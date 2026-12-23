[CmdletBinding()]
param([switch]$CheckOnly,[switch]$DownloadOnly)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
if ($PSVersionTable.PSEdition -ne 'Desktop' -or ![Environment]::Is64BitProcess) { throw 'Use 64-bit Windows PowerShell 5.1' }
$cache = Join-Path $PSScriptRoot 'cache\igcc'
$app = Get-AppxPackage AppUp.IntelGraphicsExperience
if ($app) {
    Write-Host "Installed $($app.PackageFullName)"
    if (!$DownloadOnly -and !$CheckOnly) {
        if ($app.Version -ne '1.100.5688.0') { throw 'Existing version differs. No replacement attempted.' }
        return
    }
}

function Get-PackageUrl($id,$digest) {
$url = 'https://fe3.delivery.mp.microsoft.com/ClientWebService/client.asmx/secured'
$ns = 'http://www.microsoft.com/SoftwareDistribution/Server/ClientWebService'
$body = @"
<s:Envelope xmlns:s="http://www.w3.org/2003/05/soap-envelope" xmlns:a="http://www.w3.org/2005/08/addressing">
<s:Header><a:Action s:mustUnderstand="1">$ns/GetExtendedUpdateInfo2</a:Action>
<a:MessageID>urn:uuid:$([guid]::NewGuid())</a:MessageID><a:To s:mustUnderstand="1">$url</a:To>
<o:Security xmlns:o="http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-secext-1.0.xsd" s:mustUnderstand="1">
<Timestamp xmlns="http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-utility-1.0.xsd">
<Created>$([datetime]::UtcNow.ToString('yyyy-MM-ddTHH:mm:ss.fffZ'))</Created><Expires>$([datetime]::UtcNow.AddMinutes(5).ToString('yyyy-MM-ddTHH:mm:ss.fffZ'))</Expires></Timestamp>
<WindowsUpdateTicketsToken xmlns:u="http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-utility-1.0.xsd" u:id="ClientMSA" xmlns="http://schemas.microsoft.com/msus/2014/10/WindowsUpdateAuthorization"><TicketType Name="MSA" Version="1.0" Policy="MBI_SSL"/></WindowsUpdateTicketsToken>
</o:Security></s:Header>
<s:Body><GetExtendedUpdateInfo2 xmlns="$ns">
<updateIDs><UpdateIdentity><UpdateID>$id</UpdateID><RevisionNumber>1</RevisionNumber></UpdateIdentity></updateIDs>
<infoTypes><XmlUpdateFragmentType>FileUrl</XmlUpdateFragmentType></infoTypes>
<deviceAttributes>OSArchitecture=AMD64;DeviceFamily=Windows.Desktop;</deviceAttributes>
</GetExtendedUpdateInfo2></s:Body></s:Envelope>
"@
[xml]$response = (Invoke-RestMethod -UseBasicParsing -Method Post -Uri $url -ContentType 'application/soap+xml; charset=utf-8' -Body $body)
    foreach ($entry in $response.GetElementsByTagName('FileLocation')) {
        if ($entry.FileDigest -cne $digest) { continue }
        $uri = [uri]$entry.Url
        if ($uri.Scheme -notin 'http','https' -or $uri.Host -notlike '*.delivery.mp.microsoft.com' -or !$uri.IsDefaultPort) { continue }
        # Windows Update can return HTTP CDN links. Require pinned SHA-256 and
        # a valid Windows package signature even for previously cached files.
        return $uri.AbsoluteUri
    }
    throw "No Microsoft download available for $id"
}

function Get-VerifiedFile($name,$id,$digest,$hash) {
    $file = Join-Path $cache $name
    if (!(Test-Path -LiteralPath $file)) {
        if ($CheckOnly) { throw "Missing cached file $name" }
        if (!(Test-Path -LiteralPath $cache)) { New-Item -ItemType Directory -Path $cache | Out-Null }
        Write-Host "Downloading $name"
        $source = Get-PackageUrl $id $digest
        $temp = "$file.$([guid]::NewGuid()).tmp"
        try {
            Invoke-WebRequest -UseBasicParsing -Uri $source -OutFile $temp
            if ((Get-FileHash -LiteralPath $temp).Hash -ne $hash) { throw "Unexpected download $name" }
            Move-Item -LiteralPath $temp -Destination $file
        } finally {
            if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp }
        }
    }
    if ((Get-FileHash -LiteralPath $file).Hash -ne $hash) { throw "Unexpected cached package $name" }
    if ((Get-AuthenticodeSignature -LiteralPath $file).Status -ne 'Valid') { throw "Windows could not verify $name" }
    Write-Host "Verified $name"
    return $file
}

$bundle = Get-VerifiedFile 'IntelGraphicsExperience_1.100.5688.0.appxbundle' '9a3368ea-032a-478d-ba19-4f780e533de7' 'sR+ExgnpU6haHpxv9/b/Ri7sxEc=' '0362CD6A1D737BC97908093115894024298096035C58DC0F33331DDA50C2012F'
$deps = @()
$frameworks = @(
    @('Microsoft.VCLibs.140.00','14.0.33519.0','9e6286e9-c493-45c7-b12a-1bd1cce93d72','AMWhizJDyZKWck1MApdbqPw/81M=','9C17B521F9D690A1F504DA5108ED6EEC5669EB3A8FD1331EEF43E40D84E74283'),
    @('Microsoft.NET.Native.Runtime.2.2','2.2.28604.0','227b3c13-e787-42b9-908c-b81be2e9087e','4ahYhf1EUxZQYTUWUSiczo+FkMQ=','27FAE660D8C609E020703BB463B6601E62811DC75DB19975BCB7D68D959B527D'),
    @('Microsoft.NET.Native.Framework.2.2','2.2.29512.0','98e5b059-5337-4e08-aff3-f474421cfba6','YSrUQrh0D0xXuMhOa/RlukaZEYw=','C195047F4AF9C3FF3D92C40E55A901CF7CFA08A679B8CA2543BB104BAB2F7FF1')
)
foreach ($framework in $frameworks) {
    $name,$version,$id,$digest,$hash = $framework
    $path = Get-VerifiedFile "$name`_$version`_x64.appx" $id $digest $hash
    if (!(Get-AppxPackage -Name $name | Where-Object { $_.Architecture -eq 'X64' -and [version]$_.Version -ge [version]$version })) {
        $deps += $path
    }
}
if ($CheckOnly -or $DownloadOnly) { return }
$params = @{ Path=$bundle }
if ($deps.Count) { $params.DependencyPath = $deps }
Add-AppxPackage @params
if ((Get-AppxPackage AppUp.IntelGraphicsExperience).Version -ne '1.100.5688.0') { throw 'Check installed application version' }
Write-Host 'Installed Intel Graphics Command Center 1.100.5688.0'
