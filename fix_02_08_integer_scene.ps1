param([switch]$Apply)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
if (!(Test-Path -LiteralPath (Join-Path $root '.git'))) { throw 'Place script in repository root.' }
$rules = @{
 'Game/scene/Main/GameScene.h' = @('int impact = 0;', 'int selectedEnemy=0,lastHitEnemy=-1;', 'int bounceCount = 0;', 'int selectedEnemy_ = 0;', 'int lastHitEnemy_ = -1;', 'static constexpr int kMaxBounceRays = 64;')
 'Game/scene/Main/GameScene.cpp' = @('const int weaponShots = player_.UpdateShooting', 'constexpr int routeNodesPerFrame=1024;', 'const int alive=static_cast<int>(std::count_if', 'const int navigationBudget=std::max', 'for (int shot=0;', 'lastHitEnemy_=static_cast<int>(impact.enemyIndex);', 'Enemy* enemy,int fallback', 'static_cast<int>(found-enemies_.begin())')
 'Game/scene/Main/GameScene.Muzzle.cpp' = @('for (int row = 0;', 'BounceRayDirection(int index, int count)', 'static_cast<int>(axes.size())', 'const int axisCount =', 'for (int i = 0; i < settings.rayCount;')
 'Game/scene/Main/GameScene.HotelEscape.cpp' = @('for (int i=0;i<8;', 'int impact = 0;', 'impact = static_cast<int>(entry.placement) + 1;')
}
$changes = @{}
$utf8 = New-Object System.Text.UTF8Encoding($false,$true)
foreach ($rel in ($rules.Keys | Sort-Object)) {
 $path = Join-Path $root $rel
 $bytes = [IO.File]::ReadAllBytes($path)
 $bom = $bytes.Length -ge 3 -and $bytes[0] -eq 239 -and $bytes[1] -eq 187 -and $bytes[2] -eq 191
 $offset = if ($bom) {3} else {0}
 $old = $utf8.GetString($bytes,$offset,$bytes.Length-$offset)
 $new = $old
 foreach ($needle in $rules[$rel]) {
  if (!$new.Contains($needle)) { throw "Expected text missing in ${rel}: $needle" }
  $replacement = [regex]::Replace($needle,'\bint\b','int32_t')
  $new = $new.Replace($needle,$replacement)
 }
 if ($new -ne $old) {
  if ($new -notmatch '(?m)^\s*#include\s*<cstdint>') {
   $nl = if ($new.Contains("`r`n")) {"`r`n"} else {"`n"}
   $rx = [regex]'(?m)^#include[^\r\n]*'
   if (!$rx.IsMatch($new)) {throw "No include in $rel"}
   $new = $rx.Replace($new, ('#include <cstdint>'+$nl+'$0'),1)
  }
  $changes[$rel] = @{Text=$new; Bom=$bom}
  Write-Host "Change: $rel"
 }
}
Write-Host "Changed files: $($changes.Count)"
if (!$Apply) { Write-Host 'Dry run only. Use -Apply.'; exit }
$backup = Join-Path (Split-Path $root -Parent) ('integer-scene-backup-'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
foreach ($rel in $changes.Keys) {
 $dest = Join-Path $backup $rel
 New-Item -ItemType Directory -Force -Path (Split-Path $dest -Parent) | Out-Null
 Copy-Item -LiteralPath (Join-Path $root $rel) -Destination $dest
}
foreach ($rel in $changes.Keys) {
 $entry = $changes[$rel]
 $enc = New-Object System.Text.UTF8Encoding([bool]$entry.Bom)
 [IO.File]::WriteAllText((Join-Path $root $rel),$entry.Text,$enc)
}
Write-Host "Backup: $backup"
Write-Host 'Applied. Inspect diff and rebuild.'
