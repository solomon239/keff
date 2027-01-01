param(
    [Parameter(Mandatory = $true)][string]$QtDir,
    [string]$NuclearData = "",
    [string]$Vcpkg = "",
    [string]$InnoSetup = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) { throw "Visual Studio with the C++ desktop workload was not found." }
$vcvars = Join-Path $vsPath "VC\Auxiliary\Build\vcvars64.bat"

$build = Join-Path $root "build"
$vcpkgRoot = if ($Vcpkg) { $Vcpkg } else { Join-Path $root "build\vcpkg" }
if (-not (Test-Path (Join-Path $vcpkgRoot "vcpkg.exe"))) {
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $vcpkgRoot) | Out-Null
    if (Get-Command git -ErrorAction SilentlyContinue) {
        git clone --depth 1 https://github.com/microsoft/vcpkg $vcpkgRoot
        if ($LASTEXITCODE -ne 0) { throw "Could not download vcpkg." }
    } else {
        $zip = Join-Path ([System.IO.Path]::GetTempPath()) "vcpkg.zip"
        $extract = Join-Path ([System.IO.Path]::GetTempPath()) "vcpkg-unpacked"
        if (Test-Path $extract) { Remove-Item $extract -Recurse -Force }
        Invoke-WebRequest -Uri "https://github.com/microsoft/vcpkg/archive/refs/heads/master.zip" -OutFile $zip
        Expand-Archive -Path $zip -DestinationPath $extract -Force
        Move-Item (Join-Path $extract "vcpkg-master") $vcpkgRoot
    }
    & (Join-Path $vcpkgRoot "bootstrap-vcpkg.bat") -disableMetrics
    if ($LASTEXITCODE -ne 0) { throw "Could not set up vcpkg." }
}
& (Join-Path $vcpkgRoot "vcpkg.exe") install hdf5:x64-windows zlib:x64-windows opencascade:x64-windows
if ($LASTEXITCODE -ne 0) { throw "Could not install the HDF5, zlib and OpenCASCADE libraries." }
$toolchain = Join-Path $vcpkgRoot "scripts\buildsystems\vcpkg.cmake"
$cmd = "`"$vcvars`" && cmake -S `"$root`" -B `"$build`" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=`"$QtDir`" -DCMAKE_TOOLCHAIN_FILE=`"$toolchain`" -DVCPKG_TARGET_TRIPLET=x64-windows && cmake --build `"$build`" --target keff"
cmd /c $cmd
if ($LASTEXITCODE -ne 0) { throw "Build failed." }

$deploy = Join-Path $build "Release"
New-Item -ItemType Directory -Force -Path $deploy | Out-Null
Copy-Item (Join-Path $build "keff.exe") $deploy -Force
Get-ChildItem (Join-Path $build "*.dll") | ForEach-Object { Copy-Item $_.FullName $deploy -Force }
& (Join-Path $QtDir "bin\windeployqt.exe") --release --no-translations --no-system-d3d-compiler --no-opengl-sw --no-compiler-runtime (Join-Path $deploy "keff.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed." }

$redist = & cmd /c "`"$vcvars`" >nul && echo %VCToolsRedistDir%"
$redist = $redist.Trim()
foreach ($folder in @("x64\Microsoft.VC143.CRT", "x64\Microsoft.VC143.OpenMP", "x64\Microsoft.VC142.CRT", "x64\Microsoft.VC142.OpenMP")) {
    $path = Join-Path $redist $folder
    if (Test-Path $path) { Copy-Item (Join-Path $path "*.dll") $deploy -Force }
}

$licenses = Join-Path $deploy "licenses"
New-Item -ItemType Directory -Force -Path $licenses | Out-Null
Get-ChildItem (Join-Path $vcpkgRoot "installed\x64-windows\share\*\copyright") -ErrorAction SilentlyContinue |
    ForEach-Object { Copy-Item $_.FullName (Join-Path $licenses "$($_.Directory.Name).txt") -Force }

$dataTarget = Join-Path $root "installer\data"
$edition = if ($NuclearData) { "Alpha" } else { "Gamma" }
if (-not $NuclearData -and (Test-Path $dataTarget)) {
    Write-Host "Removing nuclear data retained from a preceding Alpha build: $dataTarget"
    Remove-Item $dataTarget -Recurse -Force
}
if ($NuclearData) {
    if (Test-Path $dataTarget) { Remove-Item $dataTarget -Recurse -Force }
    $index = Get-ChildItem -Path $NuclearData -Filter cross_sections.xml -Recurse -Depth 1 | Select-Object -First 1
    if (-not $index) { throw "No cross_sections.xml was found in $NuclearData." }
    $placeholders = Get-ChildItem -Path $NuclearData -Filter *.h5 -Recurse | Where-Object { $_.Length -lt 1024 }
    if ($placeholders) {
        $names = ($placeholders | Select-Object -First 10 | ForEach-Object { $_.Name }) -join ", "
        throw "$($placeholders.Count) data file(s) are smaller than 1 kB and are probably Git LFS placeholders ($names). Fetch the real files before building the installer."
    }
    $bytes = (Get-ChildItem -Path $NuclearData -Recurse -File | Measure-Object -Property Length -Sum).Sum
    Write-Host ("Bundling {0:N0} MB of nuclear data from {1}" -f ($bytes / 1MB), $NuclearData)
    if ($bytes -gt 1.8GB) { Write-Warning "The data exceed 1.8 GB. Inno Setup needs DiskSpanning=yes above 2 GB; add it to installer\keff.iss or ship the data as a separate download." }
    Copy-Item $NuclearData $dataTarget -Recurse
}

& $InnoSetup (Join-Path $root "installer\keff.iss")
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed." }
$output = Join-Path $root "installer\Output"
$version = [regex]::Match((Get-Content (Join-Path $root "CMakeLists.txt") -Raw), 'project\(KEFF VERSION ([0-9.]+)').Groups[1].Value
$named = Join-Path $output "KEFF-$edition-Windows-Setup.exe"
Move-Item (Join-Path $output "KEFF-Setup-$version.exe") $named -Force
Write-Host "Installer: $named"
