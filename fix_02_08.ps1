param([string]$Root = (Get-Location).Path, [switch]$Apply)
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path $Root).Path
if (!(Test-Path (Join-Path $Root 'Game/StageLoader.h'))) { throw 'Run from repository root (Game/StageLoader.h not found).' }
$utf8 = New-Object System.Text.UTF8Encoding($false)
$changes = @{}
function Read-Code($p) { [IO.File]::ReadAllText($p) }
$bullet = Join-Path $Root 'Game/Bullet.h'
$b = Read-Code $bullet
if ($b -notmatch 'class Bullet\s*\{\s*public:') { throw 'Unexpected Bullet declaration; no files changed.' }
$changes[$bullet] = [regex]::Replace($b,'class Bullet\s*\{\s*public:', 'struct Bullet {')
$stage = Join-Path $Root 'Game/StageLoader.h'
$s = Read-Code $stage
$fields = [ordered]@{id='std::string';model='std::string';playerPosition='YanEngine::Vector3';playerRotation='YanEngine::Vector3';collision='StageWorld';shutters='StageShutterSystem';doors='StageDoorSystem';removableMeshes='std::vector<RemovableMesh>';transfer='std::optional<Transfer>';fallDeathY='std::optional<float>';cameraSequences='std::vector<CameraSequenceDefinition>';blenderCameraSequences='std::vector<CameraSequenceDefinition>';cameraOverrides='CameraSequenceOverrides';cameraOverrideWarning='std::string';cameraWarning='std::string';hotelEscape='std::optional<HotelEscape>';hotelEscapeWarning='std::string';playerVisual='PlayerVisualSettings';playerVisualWarning='std::string'}
$start=$s.IndexOf('    std::string id, model;'); $end=$s.IndexOf('    const std::string& Error()')
if ($start -lt 0 -or $end -le $start) { throw 'Unexpected StageLoader declaration; no files changed.' }
$nl=if($s.Contains("`r`n")){"`r`n"}else{"`n"}
$decl=$s.Substring($start,$end-$start)
$body=$s.Substring($end)
$api=@()
foreach($f in $fields.Keys){
 $name=$f.Substring(0,1).ToUpperInvariant()+$f.Substring(1)
 $t=$fields[$f]
 $decl=[regex]::Replace($decl,'\b'+$f+'\b',$f+'_')
 # Internal access: next.field and bare fields in ValidateAssets only.
 $body=[regex]::Replace($body,'\bnext\.'+$f+'\b','next.'+$f+'_')
 $api += "    const $t& Get$name() const { return ${f}_; }"
 # Runtime systems and editor data need mutable access; preserve existing behavior.
 $api += "    $t& Edit$name() { return ${f}_; }"
}
$idx=$body.IndexOf('    bool ValidateAssets(')
if($idx -lt 0){throw 'ValidateAssets not found'}
$tail=$body.Substring($idx)
foreach($f in @('model','shutters','removableMeshes')){
 # Only bare member identifiers, not shutter.definition.model or shutters_.shutters.
 $tail=[regex]::Replace($tail,'(?<![.\w"\x27])'+$f+'\b(?!["\x27])',$f+'_')
}
$body=$body.Substring(0,$idx)+$tail
$changes[$stage]=$s.Substring(0,$start)+'private:'+$nl+$decl+'public:'+$nl+($api -join $nl)+$nl+$body
# Identify named StageLoader objects from declarations in tracked C++ sources.
$paths=@(& git -C $Root ls-files -- '*.h' '*.hpp' '*.cpp' '*.inl') | Where-Object {$_ -match '^(Game|Engine|tests)/' }
$names=New-Object 'System.Collections.Generic.HashSet[string]'
foreach($rel in $paths){$p=Join-Path $Root $rel;if(!(Test-Path $p)){continue};$v=Read-Code $p;foreach($m in [regex]::Matches($v,'\bStageLoader\s*(?:const\s*)?[&*]?\s*([A-Za-z_]\w*)\b')){[void]$names.Add($m.Groups[1].Value)}}
[void]$names.Add('level_'); [void]$names.Remove('next')
$receivers=($names | ForEach-Object {[regex]::Escape($_)}) -join '|'
foreach($rel in $paths){
 $p=Join-Path $Root $rel;if(!(Test-Path $p) -or $p -eq $stage -or $p -eq $bullet){continue}
 $old=Read-Code $p;$v=$old
 # Restrict generic receiver names to files that mention StageLoader or its scene headers.
 if($v -notmatch 'StageLoader|GameScene|TitleScene|EnemyPlacementEditorScene|level_'){continue}
 foreach($f in $fields.Keys){$name=$f.Substring(0,1).ToUpperInvariant()+$f.Substring(1);$pattern='\b('+$receivers+')\s*(\.|->)\s*'+$f+'\b';$v=[regex]::Replace($v,$pattern,('${1}${2}Edit'+$name+'()'))}
 if($v -ne $old){$changes[$p]=$v}
}
# Provide const overloads for read-only callers; mutable access remains explicit.
$v=$changes[$stage];foreach($f in $fields.Keys){$name=$f.Substring(0,1).ToUpperInvariant()+$f.Substring(1);$t=$fields[$f];$line="    $t& Edit$name() { return ${f}_; }";$v=$v.Replace($line,$line+$nl+"    const $t& Edit$name() const { return ${f}_; }")};$changes[$stage]=$v
$changes.Keys | Sort-Object | ForEach-Object {Write-Host $_}
Write-Host "Files: $($changes.Count). Receivers: $receivers"
if(!$Apply){Write-Host 'Preview only. Run again with -Apply to write files.';return}
$backup=Join-Path ([IO.Path]::GetTempPath()) ('anAlive-02-08-'+[guid]::NewGuid().ToString('N'))
foreach($p in $changes.Keys){$relative=$p.Substring($Root.Length).TrimStart('\','/');$dest=Join-Path $backup $relative;[void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest));[IO.File]::Copy($p,$dest)}
foreach($p in $changes.Keys){[IO.File]::WriteAllText($p,$changes[$p],$utf8)}
Write-Host "Backup: $backup"
& git -C $Root diff --stat
Write-Host 'Review git diff, then build Debug and Release. No commit was made.'
