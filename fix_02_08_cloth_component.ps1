param([switch]$Apply)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$utf = New-Object System.Text.UTF8Encoding($false,$true)
$paths = @('Engine/Physics/ClothComponent.h','Engine/Physics/ClothComponent.cpp','tests/ClothRuntimeTests.h')
$names = @('enabled','showColliders','showParticles','showConstraints','showCollisionSamples','groups','colliders','error')
$changes = @{}
foreach ($p in $paths) {
 $full = Join-Path $root $p
 $bytes = [IO.File]::ReadAllBytes($full)
 $bom = $bytes.Length -ge 3 -and $bytes[0] -eq 239 -and $bytes[1] -eq 187 -and $bytes[2] -eq 191
 $offset = if ($bom) {3} else {0}
 $s = $utf.GetString($bytes,$offset,$bytes.Length-$offset)
 $old = $s
 if ($p.EndsWith('ClothComponent.h')) {
  $pattern = '(?m)^    bool enabled=true,[^\r\n]*\r?\n    std::vector<Group> groups;\r?\n    std::vector<ColliderBinding> colliders;\r?\n    std::string error;\r?\nprivate:'
  if ([regex]::Matches($s,$pattern).Count -ne 1) {throw 'Unexpected ClothComponent header; no files written.'}
  $nl = if ($s.Contains("`r`n")) {"`r`n"} else {"`n"}
  $lines = @('    bool IsEnabled() const { return enabled_; }','    void SetEnabled(bool value) { enabled_ = value; }','    const std::vector<Group>& GetGroups() const { return groups_; }','    const std::vector<ColliderBinding>& GetColliders() const { return colliders_; }','    const std::string& GetError() const { return error_; }','#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)','    std::vector<Group>& EditGroupsForDiagnostics() { return groups_; }','    std::vector<ColliderBinding>& EditCollidersForDiagnostics() { return colliders_; }')
  foreach ($n in $names[1..4]) {$cap=$n.Substring(0,1).ToUpperInvariant()+$n.Substring(1); $lines += "    bool& Edit${cap}ForDiagnostics() { return ${n}_; }"}
  $lines += @('#endif','private:','    bool enabled_=true, showColliders_=true, showParticles_=false, showConstraints_=false, showCollisionSamples_=false;','    std::vector<Group> groups_;','    std::vector<ColliderBinding> colliders_;','    std::string error_;')
  $s=[regex]::Replace($s,$pattern,($lines -join $nl))
 } elseif ($p.EndsWith('.cpp')) {
  # Skip string literals, comments and members of other objects.
  $pattern='"(?:\\.|[^"\\])*"|//[^\r\n]*|/\*[\s\S]*?\*/|(?<![\w.>])(?:'+($names -join '|')+')\b'
  $s=[regex]::Replace($s,$pattern,[System.Text.RegularExpressions.MatchEvaluator]{param($m) if ($names -ccontains $m.Value) {return $m.Value+'_'} return $m.Value})
 } else {
  # Known ClothComponent variables only; preserve nested solver/collider members.
  $s=[regex]::Replace($s,'\b(component|cloth|compatible)\.enabled\s*=(?!=)\s*([^;]+);','$1.SetEnabled($2);')
  $s=[regex]::Replace($s,'\b(component|cloth|compatible)\.enabled\b','$1.IsEnabled()')
  foreach ($n in $names[1..4]) {$cap=$n.Substring(0,1).ToUpperInvariant()+$n.Substring(1);$s=[regex]::Replace($s,('\b(component|cloth|compatible)\.'+$n+'\b'),('$1.Edit'+$cap+'ForDiagnostics()'))}
  # const parameters in ClothSkirtProbes use read-only getters.
  $split=$s.IndexOf('inline void RunClothPerformanceTests')
  if ($split -lt 0) {throw 'Unexpected test layout; no files written.'}
  $a=$s.Substring(0,$split);$b=$s.Substring($split)
  foreach ($n in @('groups','colliders')) {$cap=$n.Substring(0,1).ToUpperInvariant()+$n.Substring(1);$pat='\b(component|cloth|compatible)\.'+$n+'\b';$a=[regex]::Replace($a,$pat,('$1.Get'+$cap+'()'));$b=[regex]::Replace($b,$pat,('$1.Edit'+$cap+'ForDiagnostics()'))}
  $s=$a+$b
 }
 if ($s -cne $old) {$changes[$p]=@{Text=$s;Bom=$bom};Write-Host $p}
}
Write-Host "Changed files: $($changes.Count)"
if (!$Apply) {Write-Host 'Preview only. Use -Apply to write.';return}
$backup=Join-Path (Split-Path $root -Parent) ('cloth-component-backup-'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
foreach ($p in $changes.Keys) {$dest=Join-Path $backup $p;[IO.Directory]::CreateDirectory((Split-Path $dest -Parent)) | Out-Null;Copy-Item -LiteralPath (Join-Path $root $p) -Destination $dest}
foreach ($p in $changes.Keys) {$v=$changes[$p];$enc=New-Object System.Text.UTF8Encoding([bool]$v.Bom);[IO.File]::WriteAllText((Join-Path $root $p),$v.Text,$enc)}
Write-Host "Applied. Backup: $backup"
