[CmdletBinding()]
param(
    [string]$RepoRoot = (Get-Location).Path,
    [switch]$Apply
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $RepoRoot).Path
$utf8 = New-Object System.Text.UTF8Encoding($false, $true)
$original = @{}
$edited = @{}
$meta = @{}
function Read-Source([string]$path) {
    if ($edited.ContainsKey($path)) { return $edited[$path] }
    $full = Join-Path $root $path
    if (!(Test-Path -LiteralPath $full -PathType Leaf)) { throw "Missing file: $full. Run from the repository root." }
    $bytes = [IO.File]::ReadAllBytes($full)
    $bom = $bytes.Length -ge 3 -and $bytes[0] -eq 239 -and $bytes[1] -eq 187 -and $bytes[2] -eq 191
    $offset = if ($bom) { 3 } else { 0 }
    $s = $utf8.GetString($bytes, $offset, $bytes.Length - $offset)
    $meta[$path] = @{ Bom = $bom; CRLF = $s.Contains("`r`n"); Bytes = $bytes }
    $s = $s.Replace("`r`n", "`n")
    $original[$path] = $s
    $edited[$path] = $s
    return $s
}
function Replace-Exact([string]$path,[string]$old,[string]$new,[int]$expected=1) {
    $s = Read-Source $path
    $old = $old.Replace("`r`n", "`n")
    $new = $new.Replace("`r`n", "`n")
    $count = [regex]::Matches($s,[regex]::Escape($old)).Count
    if ($count -ne $expected) { throw "Source mismatch: $path (expected $expected matches, found $count): $($old.Substring(0,[Math]::Min(100,$old.Length)))" }
    $edited[$path] = $s.Replace($old,$new)
}
function Replace-Regex([string]$path,[string]$pattern,[string]$replacement,[int]$expected) {
    $s = Read-Source $path
    $count = [regex]::Matches($s,$pattern).Count
    if ($count -ne $expected) { throw "Source mismatch: $path (expected $expected matches, found $count): $pattern" }
    $edited[$path] = [regex]::Replace($s,$pattern,$replacement)
}

$motion = 'Game/player/FPSMotion.h'
$player = 'Game/player/Player.h'
$cpp = 'Game/player/Player.cpp'
$world = 'Game/StageWorld.h'
$scene = 'Game/scene/Main/GameScene.cpp'
$effects = 'Game/scene/Main/GameScene.WeaponEffects.cpp'
$muzzle = 'Game/scene/Main/GameScene.Muzzle.cpp'
$weapons = 'resources/Data/weapons.json'

# Keep the existing shared movement settings and expose tuning in ImGui.
Replace-Exact $motion '    float moveSpeed = 5.0f;          // world units per second' @'
    float moveSpeed = 5.0f;          // world units per second
    float crouchEyeRatio = .625f;    // 1.6 -> 1.0 m
    float crouchHeight = 1.15f;
    float crouchSpeedMultiplier = .5f;
    float crouchTransitionTime = .15f;
    float jumpHeight = .65f;
'@
Replace-Exact $world '        bool fatalFall=false;' @'
        bool fatalFall=false;
        bool crouched=false;
        float crouchBlend=0;
        float legacyFloorY=0;
'@
# Sweep the newly occupied head volume using horizontal cylinder padding only.
Replace-Exact $world '    // Substeps bound slope height changes and vertical sweeps prevent floor tunnelling.' @'
    // Returns the unobstructed upward travel of the player's top surface.
    float PlayerHeadClearance(const Vector3& feet,float radius,float height,float rise) const {
        if (rise<=0) return 0;
        float clear=rise;
        constexpr float skin=.005f;
        const float top=feet.y+height;
        for (const auto& c:colliders) {
            if (!c.enabled) continue;
            const auto bounds=TransformAABB(c.local,c.world);
            if (bounds.max.y<=top+skin || bounds.min.y>top+clear+skin) continue;
            const float r=std::max(0.0f,radius-skin);
            const Vector3 pad{r*std::hypot(c.inverse.m[0][0],c.inverse.m[2][0]),
                r*std::hypot(c.inverse.m[0][1],c.inverse.m[2][1]),
                r*std::hypot(c.inverse.m[0][2],c.inverse.m[2][2])};
            StageHit hit;
            if (CastBox(c,feet+Vector3{0,height+skin,0},{0,1,0},clear,pad,hit)) {
                if (hit.normal.y<-.01f || hit.distance<=skin)
                    clear=std::max(0.0f,hit.distance-skin);
            }
        }
        return clear;
    }
    bool CanStand(const Vector3& feet,float radius,float currentHeight,float targetHeight) const {
        const float rise=targetHeight-currentHeight;
        return rise<=0 || PlayerHeadClearance(feet,radius,currentHeight,rise)>=rise;
    }
    // Substeps bound slope height changes and vertical sweeps prevent floor tunnelling.
'@
Replace-Exact $world @'
        float radius=.4f,float height=1.8f) const {
        if (!playerGravity) return Move(start,desired,radius,height,true);
'@ @'
        float radius=.4f,float height=1.8f,bool forcePlayerGravity=false) const {
        if (!playerGravity && !forcePlayerGravity) return Move(start,desired,radius,height,true);
'@
Replace-Exact $world @'
            const float falling=motion.verticalSpeed*tick;
            const float snap=motion.grounded ? .3f : 0;
'@ @'
            const float falling=motion.verticalSpeed*tick;
            if (falling>0) {
                // Jump ascent must never run the downward floor snap.
                const float rise=PlayerHeadClearance(next,radius,height,falling);
                next.y=position.y+rise;
                if (rise<falling) motion.verticalSpeed=0;
                motion.grounded=false;
                position=next;
                continue;
            }
            const float snap=motion.grounded ? .3f : 0;
'@
Replace-Exact $world @'
            if (std::isfinite(floor)) {
                next.y=floor; motion.verticalSpeed=0; motion.grounded=true;
'@ @'
            // Legacy flat stages keep their original spawn plane as a fallback.
            // Do not change the shared playerGravity flag (enemy navigation uses it).
            if (!playerGravity && forcePlayerGravity && bottom<=motion.legacyFloorY &&
                top>=motion.legacyFloorY)
                floor=std::max(floor,motion.legacyFloorY);
            if (std::isfinite(floor)) {
                next.y=floor; motion.verticalSpeed=0; motion.grounded=true;
'@
# Use swept clearance for step ascent as well, including player-only colliders.
Replace-Exact $world @'
                StageHit hit;
                if (Raycast(position+Vector3{0,height,0},{0,1,0},next.y-position.y+.002f,hit,radius) && hit.normal.y<-.7f) {
                    next=position; motion.verticalSpeed=0;
                }
'@ @'
                const float rise=next.y-position.y;
                if (PlayerHeadClearance({next.x,position.y,next.z},radius,height,rise)<rise) {
                    next=position; motion.verticalSpeed=0;
                }
'@
# Keep stance in PlayerMotion so existing debug snapshots include it.
Replace-Exact $player '    void Update(const Input& input, float dt);' @'
    void PrepareStance(const Input& input,float dt);
    void Update(const Input& input, float dt, bool stancePrepared=false);
    bool IsCrouched() const { return motion_.crouched; }
    bool IsGrounded() const { return motion_.grounded; }
    float VerticalSpeed() const { return motion_.verticalSpeed; }
    float ColliderHeight() const { return 1.8f+(settings_.crouchHeight-1.8f)*motion_.crouchBlend; }
    float CurrentEyeHeight() const { return settings_.cameraHeight*(1.0f+(settings_.crouchEyeRatio-1.0f)*motion_.crouchBlend); }
'@
Replace-Exact $player '        motion_={};' '        motion_={}; motion_.legacyFloorY=position.y;'
Replace-Exact $player 'transform_.translate+Vector3{0,settings_.cameraHeight,0}' 'transform_.translate+Vector3{0,CurrentEyeHeight(),0}'
Replace-Exact $player '            !std::isfinite(settings.moveSpeed) || settings.moveSpeed < 0) return false;' @'
            !std::isfinite(settings.moveSpeed) || settings.moveSpeed < 0 ||
            !std::isfinite(settings.crouchEyeRatio) || settings.crouchEyeRatio<=0 || settings.crouchEyeRatio>1 ||
            !std::isfinite(settings.crouchHeight) || settings.crouchHeight<.5f || settings.crouchHeight>1.8f ||
            !std::isfinite(settings.crouchSpeedMultiplier) || settings.crouchSpeedMultiplier<=0 || settings.crouchSpeedMultiplier>1 ||
            !std::isfinite(settings.crouchTransitionTime) || settings.crouchTransitionTime<=0 ||
            !std::isfinite(settings.jumpHeight) || settings.jumpHeight<=0 || settings.jumpHeight>3) return false;
'@
Replace-Exact $player @'
        hp_=state.hp; lookSensitivityMultiplier_=state.sensitivity; SyncVisuals(0);
        motion_=state.motion;
        lastImpactDirection_=state.impactDirection;
'@ @'
        hp_=state.hp; lookSensitivityMultiplier_=state.sensitivity;
        motion_=state.motion;
        lastImpactDirection_=state.impactDirection; SyncVisuals(0);
'@
Replace-Exact $player 'void SetPositionForDebug(const Vector3& position) { transform_.translate = position; motion_={}; }' 'void SetPositionForDebug(const Vector3& position) { transform_.translate = position; motion_={}; motion_.legacyFloorY=position.y; }'
Replace-Exact $cpp 'void Player::Update(const Input& input, float dt) {' @'
void Player::PrepareStance(const Input& input,float dt) {
    if (!movementEnabled_ || !input.IsCameraControlEnabled() || !input.HasFocus()) return;
    const bool wantsCrouch=input.IsKeyPressed(DIK_LCONTROL);
    const bool blocked=motion_.crouchBlend>0 && stageWorld_ &&
        !stageWorld_->CanStand(transform_.translate,.4f,ColliderHeight(),1.8f);
    motion_.crouched=wantsCrouch || blocked;
    const float step=std::max(0.0f,dt)/settings_.crouchTransitionTime;
    motion_.crouchBlend=motion_.crouched ? std::min(1.0f,motion_.crouchBlend+step) :
        std::max(0.0f,motion_.crouchBlend-step);
}
void Player::Update(const Input& input, float dt, bool stancePrepared) {
    if (!stancePrepared) PrepareStance(input,dt);
'@
Replace-Exact $cpp '        if (movementEnabled_) FPSMotion::Move(transform_, right, forward, dt, settings_);' @'
        if (movementEnabled_) {
            auto moveSettings=settings_;
            moveSettings.moveSpeed*=1.0f+(settings_.crouchSpeedMultiplier-1.0f)*motion_.crouchBlend;
            FPSMotion::Move(transform_,right,forward,dt,moveSettings);
            if (stageWorld_ && motion_.grounded && input.IsKeyTrigger(DIK_SPACE)) {
                motion_.verticalSpeed=std::sqrt(2.0f*20.0f*settings_.jumpHeight);
                motion_.grounded=false;
                motion_.airborneDrop=0;
            }
        }
'@
Replace-Exact $cpp 'stageWorld_->MovePlayer(previous,transform_.translate,dt,motion_)' 'stageWorld_->MovePlayer(previous,transform_.translate,dt,motion_,.4f,ColliderHeight(),true)'
Replace-Exact $cpp 'camera_->SetTranslate(transform_.translate + Vector3{0.0f, settings_.cameraHeight, 0.0f});' 'camera_->SetTranslate(EyePosition());'
# Evaluate stance before ADS and mouse look; keep the existing blend and shooting code.
Replace-Exact $scene @'
        UpdateADS(input, dt);

        player_.Update(input, dt);
'@ @'
        player_.PrepareStance(input,dt);
        UpdateADS(input, dt);

        player_.Update(input, dt, true);
'@
Replace-Exact $scene '        input.IsRightMousePressed() &&' '        player_.IsCrouched() &&'
Replace-Exact $scene '            !input.IsLeftMousePressed() && !input.IsRightMousePressed()) sequenceInputGuard_=false;' '            !input.IsLeftMousePressed() && !input.IsKeyPressed(DIK_LCONTROL)) sequenceInputGuard_=false;'
Replace-Exact $scene '    const auto offset=kSmokeHipOffset+Vector3{-.073f,.024f,0}*adsBlend_-muzzle;' '    const auto offset=kSmokeHipOffset-muzzle;'
Replace-Exact $scene '    player_.ConfigureMovement(settings);' @'
    ImGui::SliderFloat("Crouch eye ratio", &settings.crouchEyeRatio, .4f, 1.0f);
    ImGui::SliderFloat("Crouch collider height", &settings.crouchHeight, .65f, 1.8f);
    ImGui::SliderFloat("Crouch speed multiplier", &settings.crouchSpeedMultiplier, .1f, 1.0f);
    ImGui::SliderFloat("Crouch transition (sec)", &settings.crouchTransitionTime, .05f, .5f);
    ImGui::SliderFloat("Jump height", &settings.jumpHeight, .15f, 1.5f);
    player_.ConfigureMovement(settings);
    ImGui::Text("Crouched: %s | Grounded: %s | Vertical speed: %.2f",player_.IsCrouched()?"yes":"no",player_.IsGrounded()?"yes":"no",player_.VerticalSpeed());
    ImGui::Text("Eye / collider height: %.2f / %.2f",player_.CurrentEyeHeight(),player_.ColliderHeight());
'@
Replace-Exact $scene 'RMB: ADS' 'Ctrl: Crouch | Space: Jump' 3
Replace-Exact $scene 'ADS Blend: %.2f | ADS FOV: %.1f' 'Crouch ADS Blend: %.2f | Crouch FOV: %.1f'
Replace-Exact $scene 'Spread Hip / ADS: %.2f / %.2f' 'Spread Stand / Crouch: %.2f / %.2f'
Replace-Exact $effects '    const Vector3 kAdsOffset{-0.073f, 0.024f, 0.0f};' '    // Crouch ADS affects spread, not the weapon view offset.'
Replace-Exact $effects '    const auto restOffset = effects.viewOffset + kAdsOffset * adsBlend_;' '    const auto restOffset = effects.viewOffset;'
Replace-Exact $muzzle @'
    const Vector3 adsDelta{-0.073f, 0.024f, 0.0f};
    return ClipMuzzleAnchor(StagePoint(hipOffset + adsDelta * adsBlend_, camera_.GetWorldMatrix()));
'@ @'
    return ClipMuzzleAnchor(StagePoint(hipOffset, camera_.GetWorldMatrix()));
'@
# Preserve formatting and all spread values. Read each field count from validated JSON.
$before = (Read-Source $weapons) | ConvertFrom-Json
$list = @($before.weapons)
if ($list.Count -lt 1 -or @($list | Where-Object { $null -eq $_.adsFov -or $null -eq $_.adsSensitivityMultiplier }).Count -gt 0) { throw 'Unexpected weapons.json schema' }
Replace-Regex $weapons '("adsFov"\s*:\s*)[-+0-9.eE]+' '${1}60.0' $list.Count
Replace-Regex $weapons '("adsSensitivityMultiplier"\s*:\s*)[-+0-9.eE]+' '${1}1.0' $list.Count
$after = $edited[$weapons] | ConvertFrom-Json
for ($i=0; $i -lt $list.Count; $i++) {
    if ($list[$i].id -ne $after.weapons[$i].id -or $list[$i].adsSpreadDegrees -ne $after.weapons[$i].adsSpreadDegrees -or $list[$i].hipSpreadDegrees -ne $after.weapons[$i].hipSpreadDegrees) { throw 'Weapon spread validation failed' }
}

$changed = @($edited.Keys | Where-Object { $edited[$_] -cne $original[$_] } | Sort-Object)
Write-Host "Validated $($changed.Count) files:" -ForegroundColor Cyan
$changed | ForEach-Object { Write-Host "  $_" }
if (!$Apply) {
    Write-Host 'Dry run only. No files were changed. Run again with -Apply to write.' -ForegroundColor Yellow
    return
}
# Confirm there have been no concurrent edits since reading the files.
foreach ($p in $changed) {
    $now = [IO.File]::ReadAllBytes((Join-Path $root $p))
    if ([Convert]::ToBase64String($now) -cne [Convert]::ToBase64String($meta[$p].Bytes)) { throw "File changed during validation: $p" }
}
$backup = Join-Path ([IO.Path]::GetTempPath()) ('anAlive-CrouchJump-' + [DateTime]::Now.ToString('yyyyMMdd-HHmmss') + '-' + [Guid]::NewGuid().ToString('N').Substring(0,8))
foreach ($p in $changed) {
    $dest = Join-Path $backup $p
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest)) | Out-Null
    [IO.File]::WriteAllBytes($dest,$meta[$p].Bytes)
}
Write-Host "Backup: $backup" -ForegroundColor Cyan
$written = New-Object 'System.Collections.Generic.List[string]'
try {
    foreach ($p in $changed) {
        $s = $edited[$p]
        if ($meta[$p].CRLF) { $s = $s.Replace("`n","`r`n") }
        $encoding = New-Object System.Text.UTF8Encoding([bool]$meta[$p].Bom)
        $written.Add($p)
        [IO.File]::WriteAllText((Join-Path $root $p),$s,$encoding)
    }
} catch {
    foreach ($p in $written) { [IO.File]::WriteAllBytes((Join-Path $root $p),$meta[$p].Bytes) }
    throw
}
Write-Host 'Patch applied. No commit or push was performed.' -ForegroundColor Green
Write-Host 'Rebuild Debug and Release in Visual Studio; inspect git diff before committing.'
