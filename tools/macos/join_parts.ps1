param([Parameter(Mandatory = $true)][string]$First)
$ErrorActionPreference = "Stop"
$First = (Resolve-Path $First).Path
$base = $First -replace '\.part-aa$', ''
if ($base -eq $First) { throw "Pass the first part, the file that ends in .part-aa." }
$parts = Get-ChildItem -Path "$base.part-*" | Sort-Object Name
$out = [System.IO.File]::Create($base)
try {
    foreach ($p in $parts) {
        $in = [System.IO.File]::OpenRead($p.FullName)
        try { $in.CopyTo($out, 16MB) } finally { $in.Dispose() }
    }
} finally { $out.Dispose() }
Write-Host "Created $base from $($parts.Count) parts."
Write-Host "SHA-256: $((Get-FileHash $base -Algorithm SHA256).Hash)"
