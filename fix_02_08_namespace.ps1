param([switch]$Apply)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
if (-not (Test-Path -LiteralPath (Join-Path $root '.git'))) {
    throw 'Run inside the Git repository.'
}$root = [string]$root
Set-Location -LiteralPath $root
$files = @(git -c core.quotepath=false ls-files)
if ($LASTEXITCODE -ne 0) { throw 'git ls-files failed.' }
$changes = @()
foreach ($rel in $files) {
    if ($rel -match '^(archive|externals|external|third_party|vendor|generated|packages|resources|assets|tools)/') { continue }
    if ($rel -notmatch '\.(cpp|h|hpp|cc|cxx|hxx|inl|ipp|ixx|cppm)$') { continue }
    $path = Join-Path $root $rel
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { continue }
    $bytes = [IO.File]::ReadAllBytes($path)
    $bom = $bytes.Length -ge 3 -and $bytes[0] -eq 239 -and $bytes[1] -eq 187 -and $bytes[2] -eq 191
    $enc = New-Object System.Text.UTF8Encoding($bom, $true)
    $offset = if ($bom) { 3 } else { 0 }
    try { $old = $enc.GetString($bytes, $offset, $bytes.Length - $offset) } catch { throw "Non-UTF8 source; stopped before writing: $rel" }
    $new = [regex]::Replace($old, '\bYanEngine\b(?=\s*::)|(?<=\bnamespace\s)YanEngine\b', 'yanEngine')
    $new = [regex]::Replace($new, '(\bnamespace\s+)YanEngine\b', '${1}yanEngine')
    $new = [regex]::Replace($new, '(\bnamespace\s+\w+\s*=\s*)YanEngine\b', '${1}yanEngine')
    if ($new -cne $old) { $changes += [pscustomobject]@{ Rel=$rel; Path=$path; Text=$new; Encoding=$enc } }
}
$changes | ForEach-Object { Write-Host $_.Rel }
Write-Host "Files: $($changes.Count)"
if (-not $Apply) { Write-Host 'Preview only. Run with -Apply to modify files.'; exit 0 }
if ($changes.Count -eq 0) { exit 0 }
$backup = Join-Path (Split-Path $root -Parent) ('namespace-backup-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
foreach ($c in $changes) {
    $dest = Join-Path $backup $c.Rel
    New-Item -ItemType Directory -Force -Path (Split-Path $dest -Parent) | Out-Null
    Copy-Item -LiteralPath $c.Path -Destination $dest
}
foreach ($c in $changes) { [IO.File]::WriteAllText($c.Path, $c.Text, $c.Encoding) }
Write-Host "Applied. Backup: $backup"
