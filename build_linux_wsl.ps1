param(
    [string]$NuclearData = "",
    [switch]$GammaOnly,
    [switch]$AlphaOnly,
    [string]$Formats = "appimage,deb,rpm",
    [switch]$RunTests,
    [string]$Distro = "Ubuntu-22.04"
)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot

if ($GammaOnly -and $AlphaOnly) { throw "Use only one of -GammaOnly and -AlphaOnly." }
if (-not $GammaOnly -and -not $NuclearData) { throw "Alpha needs -NuclearData <folder with cross_sections.xml>; use -GammaOnly to build without it." }
if ($NuclearData -and -not (Test-Path (Join-Path $NuclearData "cross_sections.xml")) -and
    -not (Get-ChildItem $NuclearData -Recurse -Depth 1 -Filter cross_sections.xml -ErrorAction SilentlyContinue)) {
    throw "No cross_sections.xml was found in $NuclearData."
}
if (-not (Get-Command wsl.exe -ErrorAction SilentlyContinue)) {
    throw "WSL is not installed. Run 'wsl --install -d $Distro' in an administrator PowerShell, restart, and try again."
}
$installed = (& wsl.exe -l -q) -replace "`0", "" | ForEach-Object { $_.Trim() } | Where-Object { $_ }
if ($installed -notcontains $Distro) {
    throw "The WSL distribution '$Distro' is not installed. Run 'wsl --install -d $Distro', start it once to finish setup, and try again."
}

function Invoke-Wsl([string]$Command) {
    & wsl.exe -d $Distro -u root -- bash -lc $Command
    if ($LASTEXITCODE -ne 0) { throw "A command in WSL failed (exit code $LASTEXITCODE)." }
}
function ConvertTo-WslPath([string]$Path) {
    $full = (Resolve-Path $Path).Path -replace '\\', '/'
    $out = (& wsl.exe -d $Distro -u root -- wslpath -a $full) | Select-Object -First 1
    if (-not $out) { throw "Could not convert $Path to a WSL path." }
    return $out.Trim()
}
function Quote([string]$s) { return "'" + $s.Replace("'", "'\''") + "'" }

$rootWsl = ConvertTo-WslPath $root
$src = "/root/keff-src"
$buildDir = "/root/keff-build"
$outDir = "/root/keff-out"

Write-Host "==> Copy the sources into WSL"
$copy = @(
    "set -e",
    "rm -rf $src",
    "mkdir -p $src",
    "cd $(Quote $rootWsl)",
    "tar cf - --exclude=./build --exclude=./build-linux --exclude=./packaging/linux/Output --exclude=./installer/data --exclude=./installer/Output --exclude=./packaging/Output --exclude=__pycache__ . | tar xf - -C $src",
    "cd $src",
    "find . -type f \( -name '*.sh' -o -name '*.in' -o -name '*.desktop' \) -exec sed -i 's/\r`$//' {} +",
    "chmod +x build_linux.sh packaging/linux/*.sh"
) -join "; "
Invoke-Wsl $copy

Write-Host "==> Prepare the build environment (first run installs Qt and takes a while)"
Invoke-Wsl "bash $src/packaging/linux/setup_ubuntu_2204.sh"

$args2 = "--build-dir $buildDir --output-dir $outDir --formats $Formats"
if ($RunTests) { $args2 += " --run-tests" }
if ($GammaOnly) { $args2 += " --only gamma" }
elseif ($AlphaOnly) { $args2 += " --only alpha" }
if ($NuclearData -and -not $GammaOnly) { $args2 += " --nuclear-data " + (Quote (ConvertTo-WslPath $NuclearData)) }

Write-Host "==> Build"
Invoke-Wsl "rm -rf $outDir && bash $src/packaging/linux/build_variants.sh $args2"

Write-Host "==> Copy the packages back to Windows"
$dest = Join-Path $root "packaging\linux\Output"
Invoke-Wsl "mkdir -p $(Quote "$rootWsl/packaging/linux/Output") && cp -a $outDir/. $(Quote "$rootWsl/packaging/linux/Output")/"

Write-Host ""
Write-Host "Done. Packages are in $dest" -ForegroundColor Green
Get-ChildItem $dest -Recurse -File | ForEach-Object { "{0,10:N1} MB  {1}" -f ($_.Length / 1MB), $_.FullName.Substring($dest.Length + 1) }
