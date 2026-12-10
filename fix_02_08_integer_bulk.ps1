param([switch]$Apply)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
if (!(Test-Path -LiteralPath (Join-Path $root '.git'))) { throw 'Save this script in the repository root.' }
$utf8 = New-Object System.Text.UTF8Encoding($false,$true)
# Tokenize comments, literals and preprocessor lines before matching simple loop declarations.
$pattern = '(?ms)^[ \t]*\#[^\r\n]*(?:\\\r?\n[^\r\n]*)*|//[^\r\n]*|/\*.*?\*/|(?:u8|u|U|L)?R"(?<delim>[^\s()\\]{0,16})\(.*?\)\k<delim>"|"(?:\\.|[^"\\])*"|''(?:\\.|[^''\\])*''|\bfor\s*\(\s*(?<type>unsigned\s+int|int)\b(?=\s+[A-Za-z_]\w*\s*(?:=|:))'
$rx = New-Object System.Text.RegularExpressions.Regex($pattern)
$changes = @()
foreach ($dir in @('Engine','Game','tests')) {
  $base = Join-Path $root $dir
  if (!(Test-Path -LiteralPath $base)) { continue }
  foreach ($file in Get-ChildItem -LiteralPath $base -Recurse -File | Where-Object { $_.Extension -in '.cpp','.h','.hpp','.inl','.cc' }) {
    $bytes = [IO.File]::ReadAllBytes($file.FullName)
    $bom = $bytes.Length -ge 3 -and $bytes[0] -eq 239 -and $bytes[1] -eq 187 -and $bytes[2] -eq 191
    $offset = if ($bom) { 3 } else { 0 }
    try { $old = $utf8.GetString($bytes,$offset,$bytes.Length-$offset) } catch { Write-Warning "Skipped non-UTF8: $($file.FullName)"; continue }
    $new = $rx.Replace($old, [System.Text.RegularExpressions.MatchEvaluator]{param($m) if (!$m.Groups['type'].Success) { return $m.Value }; $g=$m.Groups['type']; $t=if ($g.Value -eq 'int') {'int32_t'} else {'uint32_t'}; return $m.Value.Substring(0,$g.Index-$m.Index)+$t })
    if ($new -ceq $old) { continue }
    if ($new -notmatch '(?m)^\s*#\s*include\s*<cstdint>') {
      $inc = [regex]::Match($new,'(?m)^[ \t]*#\s*include\b[^\r\n]*')
      if (!$inc.Success) { Write-Warning "Skipped (no include anchor): $($file.FullName)"; continue }
      $nl=if ($old.Contains("`r`n")) {"`r`n"} else {"`n"}
      $new=$new.Insert($inc.Index+$inc.Length,$nl+'#include <cstdint>')
    }
    $rel=$file.FullName.Substring($root.Length).TrimStart('\','/')
    $changes += [pscustomobject]@{Path=$file.FullName;Relative=$rel;Text=$new;Bom=$bom}
    Write-Host $rel
  }
}
Write-Host "Changed files: $($changes.Count)"
if (!$Apply) { Write-Host 'Dry run only. Use -Apply to write changes.'; return }
$backup=Join-Path (Split-Path -Parent $root) ('integer-bulk-backup-'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
foreach ($c in $changes) { $dest=Join-Path $backup $c.Relative; [IO.Directory]::CreateDirectory((Split-Path -Parent $dest)) | Out-Null; [IO.File]::Copy($c.Path,$dest) }
foreach ($c in $changes) { $enc=New-Object System.Text.UTF8Encoding($c.Bom); [IO.File]::WriteAllText($c.Path,$c.Text,$enc) }
Write-Host "Backup: $backup"
Write-Host 'Applied. Inspect diff and rebuild.'
