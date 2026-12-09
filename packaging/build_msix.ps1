param(
    [Parameter(Mandatory = $true)][string]$IdentityName,
    [Parameter(Mandatory = $true)][string]$Publisher,
    [Parameter(Mandatory = $true)][string]$PublisherDisplayName,
    [string]$Version = "1.0.0.0",
    [string]$BuildDir = "",
    [switch]$TestSign
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$project = Split-Path -Parent $root
if (-not $BuildDir) { $BuildDir = Join-Path $project "build\Release" }
if (-not (Test-Path (Join-Path $BuildDir "keff.exe"))) { throw "keff.exe was not found in $BuildDir. Run build_windows.ps1 first." }
if ($Version -notmatch '^[1-9]\d*\.\d+\.\d+\.0$') { throw "The Store requires a version of the form major.minor.build.0 with major of at least 1." }

$kits = Join-Path ${env:ProgramFiles(x86)} "Windows Kits\10\bin"
$makeappx = Get-ChildItem -Path $kits -Recurse -Filter makeappx.exe -ErrorAction SilentlyContinue | Where-Object { $_.FullName -match "\\x64\\" } | Sort-Object FullName -Descending | Select-Object -First 1
if (-not $makeappx) { throw "makeappx.exe was not found. Install the Windows 10/11 SDK." }
$sdkBin = Split-Path -Parent $makeappx.FullName
$makepri = Join-Path $sdkBin "makepri.exe"
$signtool = Join-Path $sdkBin "signtool.exe"

$stage = Join-Path $root "stage"
$out = Join-Path $root "Output"
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force -Path $stage, $out | Out-Null

Copy-Item -Path (Join-Path $BuildDir "*") -Destination $stage -Recurse -Force
$data = Join-Path $project "installer\data"
if (Test-Path $data) { Copy-Item -Path $data -Destination (Join-Path $stage "data") -Recurse -Force }
Copy-Item (Join-Path $project "THIRD_PARTY_NOTICES.md") $stage -Force
Copy-Item (Join-Path $project "installer\license.txt") (Join-Path $stage "LICENSE.txt") -Force
Copy-Item (Join-Path $root "Assets") (Join-Path $stage "Assets") -Recurse -Force

$manifest = Get-Content (Join-Path $root "AppxManifest.xml.in") -Raw
$manifest = $manifest.Replace("@IDENTITY_NAME@", $IdentityName).Replace("@PUBLISHER@", $Publisher).Replace("@PUBLISHER_DISPLAY@", $PublisherDisplayName).Replace("@VERSION@", $Version)
[System.IO.File]::WriteAllText((Join-Path $stage "AppxManifest.xml"), $manifest, (New-Object System.Text.UTF8Encoding($false)))

if (Test-Path $makepri) {
    $priConfig = Join-Path $root "priconfig.xml"
    & $makepri createconfig /cf $priConfig /dq en-US /pv 10.0.0 /o
    if ($LASTEXITCODE -ne 0) { throw "makepri createconfig failed." }
    & $makepri new /pr $stage /cf $priConfig /mn (Join-Path $stage "AppxManifest.xml") /of (Join-Path $stage "resources.pri") /o
    if ($LASTEXITCODE -ne 0) { throw "makepri new failed." }
}

$package = Join-Path $out ("KEFF_{0}_x64.msix" -f $Version)
if (Test-Path $package) { Remove-Item $package -Force }
& $makeappx.FullName pack /d $stage /p $package /o
if ($LASTEXITCODE -ne 0) { throw "makeappx failed." }

if ($TestSign) {
    $cert = New-SelfSignedCertificate -Type Custom -Subject $Publisher -KeyUsage DigitalSignature -FriendlyName "KEFF test signing" -CertStoreLocation "Cert:\CurrentUser\My" -TextExtension @("2.5.29.37={text}1.3.6.1.5.5.7.3.3", "2.5.29.19={text}")
    $pfx = Join-Path $out "KEFF-test.pfx"
    $cer = Join-Path $out "KEFF-test.cer"
    $password = ConvertTo-SecureString -String "keff-test" -Force -AsPlainText
    Export-PfxCertificate -Cert $cert -FilePath $pfx -Password $password | Out-Null
    Export-Certificate -Cert $cert -FilePath $cer | Out-Null
    & $signtool sign /fd SHA256 /f $pfx /p "keff-test" $package
    if ($LASTEXITCODE -ne 0) { throw "signtool failed." }
    Write-Host "Test package signed. Import $cer into Local Machine, Trusted People (elevated PowerShell) before installing the package."
}

Write-Host "Package written to $package"
