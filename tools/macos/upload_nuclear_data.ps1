param(
    [Parameter(Mandatory = $true)][string]$DataDir,
    [Parameter(Mandatory = $true)][string]$Repo,
    [string]$Tag = "nuclear-data",
    [int]$PartSizeMB = 1900
)
$ErrorActionPreference = "Stop"
if (-not (Get-Command gh -ErrorAction SilentlyContinue)) { throw "The GitHub CLI (gh) is not installed. See https://cli.github.com" }
$DataDir = (Resolve-Path $DataDir).Path
$index = Get-ChildItem -Path $DataDir -Filter cross_sections.xml -Recurse -Depth 1 | Select-Object -First 1
if (-not $index) { throw "No cross_sections.xml was found in $DataDir." }
$placeholders = Get-ChildItem -Path $DataDir -Filter *.h5 -Recurse | Where-Object { $_.Length -lt 1024 }
if ($placeholders) { throw "$($placeholders.Count) data file(s) are smaller than 1 kB and are probably Git LFS placeholders. Fetch the real files first." }

$name = Split-Path -Leaf $DataDir
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) "keff-data-upload"
if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }
New-Item -ItemType Directory -Path $tmp | Out-Null
$tar = Join-Path $tmp "$name.tar"

Write-Host "Packing $DataDir ..."
tar.exe -cf $tar -C (Split-Path -Parent $DataDir) $name
if ($LASTEXITCODE -ne 0) { throw "tar failed." }

Write-Host "Splitting into parts of $PartSizeMB MiB ..."
$partBytes = [int64]$PartSizeMB * 1MB
$in = [System.IO.File]::OpenRead($tar)
$buffer = New-Object byte[] (16MB)
$letters = "abcdefghijklmnopqrstuvwxyz"
$parts = @()
try {
    $i = 0
    while ($in.Position -lt $in.Length) {
        $suffix = "" + $letters[[math]::Floor($i / 26)] + $letters[$i % 26]
        $partPath = "$tar.part-$suffix"
        $out = [System.IO.File]::Create($partPath)
        try {
            $written = [int64]0
            while ($written -lt $partBytes -and $in.Position -lt $in.Length) {
                $toRead = [int][math]::Min($buffer.Length, $partBytes - $written)
                $n = $in.Read($buffer, 0, $toRead)
                if ($n -le 0) { break }
                $out.Write($buffer, 0, $n)
                $written += $n
            }
        } finally { $out.Dispose() }
        $parts += $partPath
        $i++
    }
} finally { $in.Dispose() }
Remove-Item $tar -Force

Write-Host "Uploading $($parts.Count) part(s) to release '$Tag' of $Repo ..."
gh release view $Tag --repo $Repo *> $null
if ($LASTEXITCODE -ne 0) {
    gh release create $Tag --repo $Repo --title "Nuclear data ($name)" --notes "Nuclear data for the macOS Alpha build. Not an application release." --prerelease
    if ($LASTEXITCODE -ne 0) { throw "Could not create the release." }
}
gh release upload $Tag @parts --repo $Repo --clobber
if ($LASTEXITCODE -ne 0) { throw "Upload failed." }
Remove-Item $tmp -Recurse -Force
Write-Host "Done. In the workflow, set data_release_tag = $Tag"
