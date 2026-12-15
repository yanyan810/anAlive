#pragma once
#include "Object3d.h"
#include "FPSMotion.h"
#include "PlayerHitReaction.h"
#include "PlayerFastStatus.h"
#include "WeaponSystem.h"
#include "StageWorld.h"
namespace yanEngine { class Input; }
class GameSettings;

class Player {
public:
    void Initialize(yanEngine::Object3dCommon* common, yanEngine::DirectXCommon* dx, yanEngine::Camera* camera,
        const GameSettings* gameSettings = nullptr);
    void PrepareStance(const yanEngine::Input& input,float dt);
    void Update(const yanEngine::Input& input, float dt, bool stancePrepared=false);
    bool IsCrouched() const { return motion_.crouched; }
    float CrouchBlend() const { return motion_.crouchBlend; }
    bool IsGrounded() const { return motion_.grounded; }
    float VerticalSpeed() const { return motion_.verticalSpeed; }
    float ColliderHeight() const { return 1.8f+(settings_.crouchHeight-1.8f)*motion_.crouchBlend; }
    float CurrentEyeHeight() const { return settings_.cameraHeight*(1.0f+(settings_.crouchEyeRatio-1.0f)*motion_.crouchBlend); }
    // Prepare camera/model transforms without consuming input or moving.
    void RefreshVisuals() { SyncVisuals(0); }
    void SetMovementEnabled(bool enabled) { movementEnabled_ = enabled; }
    bool IsMovementEnabled() const { return movementEnabled_; }
    int32_t UpdateShooting(const yanEngine::Input& input, float dt, bool allowFire, bool allowReload,
        bool cancelBurst = true, WeaponShotTimes* times = nullptr);
    void SetStage(const StageWorld* world,const yanEngine::Vector3& position,const yanEngine::Vector3& rotation) {
        fastStatus_={}; stageWorld_=world; transform_.translate=position; transform_.rotate=rotation;
        motion_={}; motion_.legacyFloorY=position.y;
    }
    const yanEngine::Transform& GetTransform() const { return transform_; }
    yanEngine::Vector3 EyePosition() const { return transform_.translate+yanEngine::Vector3{0,CurrentEyeHeight(),0}; }
    const fpsMotion::Settings& Settings() const { return settings_; }
    bool ConfigureMovement(const fpsMotion::Settings& settings) {
        if (!std::isfinite(settings.cameraHeight) || settings.cameraHeight <= 0 ||
            !std::isfinite(settings.mouseSensitivity) || settings.mouseSensitivity < 0 ||
            !std::isfinite(settings.moveSpeed) || settings.moveSpeed < 0 ||
            !std::isfinite(settings.crouchEyeRatio) || settings.crouchEyeRatio<=0 || settings.crouchEyeRatio>1 ||
            !std::isfinite(settings.crouchHeight) || settings.crouchHeight<.5f || settings.crouchHeight>1.8f ||
            !std::isfinite(settings.crouchSpeedMultiplier) || settings.crouchSpeedMultiplier<=0 || settings.crouchSpeedMultiplier>1 ||
            !std::isfinite(settings.crouchTransitionTime) || settings.crouchTransitionTime<=0 ||
            !std::isfinite(settings.jumpHeight) || settings.jumpHeight<=0 || settings.jumpHeight>3) return false;
        settings_ = settings;
        return true;
    }
    const WeaponRuntime& CurrentWeapon() const { return currentWeapon_; }
    // CurrentWeapon remains the last gun while a throwable is in hand. Only one
    // runtime exists per gun slot; switching never reconstructs a definition.
    const WeaponRuntime* GunInSlot(WeaponSlot slot) const {
        for (const auto* gun:{&currentWeapon_,&holsteredWeapon_})
            if (!gun->Definition().id.empty() && gun->Definition().slot==slot) return gun;
        return nullptr;
    }
    bool IsThrowableSelected() const { return throwableSelected_; }
    void SelectThrowable();
    void ReturnToGun();
    bool CycleEquipment(int steps,bool hasThrowable);
    uint64_t WeaponEquipRevision() const { return weaponEquipRevision_; }
    bool EquipWeapon(const WeaponDefinition& definition) {
        if (!currentWeapon_.Equip(definition)) return false;
        holsteredWeapon_={};
        throwableSelected_=false;
        ++weaponEquipRevision_;
        return true;
    }
    void UnequipWeapon() { RestoreWeaponForDebug(WeaponRuntime{}); }
    void CancelWeaponBurst() { currentWeapon_.CancelBurst(); }
    void CancelWeaponReload() { currentWeapon_.CancelReload(); }
    void ApplyWeaponReloadSettings(const WeaponDefinition& saved) {
        currentWeapon_.ApplyReloadSettings(saved);
        holsteredWeapon_.ApplyReloadSettings(saved);
    }
    void SetInfiniteAmmo(bool enabled) { currentWeapon_.SetInfiniteAmmo(enabled); }
    bool TryPickupWeapon(WeaponSystem& weapons,size_t index,bool reusableDisplay=false);
    // A standalone editor fixture replaces the loadout. Rewind restores both slots below.
    void RestoreWeaponForDebug(const WeaponRuntime& weapon) {
        currentWeapon_=weapon; holsteredWeapon_={}; throwableSelected_=false; ++weaponEquipRevision_;
    }
    void ApplyDamage(float damage,const yanEngine::Vector3& direction={}) {
        if (hp_>0 && std::isfinite(damage) && damage>0) {
            hp_=std::max(0.0f,hp_-damage); lastImpactDirection_=direction; if (IsDead()) fastStatus_={};
        }
    }
    float ApplyCombatDamage(float damage, const yanEngine::Vector3& direction) {
        const float accepted=hitReaction_.AcceptHit(hp_,damage);
        ApplyDamage(accepted,direction);
        return accepted;
    }
    void AdvanceHitReaction(float dt) { hitReaction_.Advance(dt); fastStatus_.Advance(dt); }
    bool TryFastGrab(float seconds) { return !IsDead() && fastStatus_.TryGrab(seconds); }
    bool IsFastGrabbed() const { return fastStatus_.grabTime>0; }
    void ReleaseFastGrab() { fastStatus_.grabTime=0; }
    void ApplyFastFluid(float seconds,float multiplier,float obscureSeconds) { if (!IsDead()) fastStatus_.ApplyFluid(seconds,multiplier,obscureSeconds); }
    float FastFluidObscure() const { return fastStatus_.Obscure(); }
    void ClearFastStatus() { fastStatus_={}; }
    float HitCameraRoll() const { return hitReaction_.CameraRoll(); }
    const yanEngine::Vector3& LastImpactDirection() const { return lastImpactDirection_; }
    void ResetHPForDebug() { hp_ = 100.0f; hitReaction_={}; fastStatus_={}; }
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    struct DebugState {
        yanEngine::Transform transform;
        fpsMotion::Settings settings;
        WeaponRuntime weapon;
        float hp=100, sensitivity=1;
        StageWorld::PlayerMotion motion;
        yanEngine::Vector3 impactDirection{};
        PlayerHitReaction hitReaction;
        PlayerFastStatus fastStatus;
        WeaponRuntime holstered;
        bool throwableSelected=false;
    };
    void RefreshDebug() { RefreshVisuals(); }
    DebugState CaptureDebug() const { return {transform_,settings_,currentWeapon_,hp_,lookSensitivityMultiplier_,motion_,lastImpactDirection_,hitReaction_,fastStatus_,holsteredWeapon_,throwableSelected_}; }
    void RestoreDebug(const DebugState& state) {
        transform_=state.transform; settings_=state.settings; RestoreWeaponForDebug(state.weapon);
        holsteredWeapon_=state.holstered; throwableSelected_=state.throwableSelected;
        hp_=state.hp; lookSensitivityMultiplier_=state.sensitivity;
        motion_=state.motion;
        lastImpactDirection_=state.impactDirection; hitReaction_=state.hitReaction; fastStatus_=state.fastStatus; SyncVisuals(0);
    }
#if defined(_DEBUG) && defined(_M_X64) && defined(USE_IMGUI)
    void RestoreLiveCheckpoint(DebugState&& state) noexcept {
        transform_=state.transform; settings_=state.settings; currentWeapon_=std::move(state.weapon); ++weaponEquipRevision_;
        holsteredWeapon_=std::move(state.holstered); throwableSelected_=state.throwableSelected;
        hp_=state.hp; lookSensitivityMultiplier_=state.sensitivity; motion_=state.motion;
        lastImpactDirection_=state.impactDirection; hitReaction_=state.hitReaction; fastStatus_=state.fastStatus;
    }
    void ApplyLiveWeapon(WeaponRuntime&& weapon) noexcept { currentWeapon_ = std::move(weapon); ++weaponEquipRevision_; }
    void StepLiveTestWeapon(float dt, bool shot, bool reload) {
        currentWeapon_.Step(dt, shot, shot, reload);
    }
#endif
    void SetPositionForDebug(const yanEngine::Vector3& position) { transform_.translate = position; motion_={}; motion_.legacyFloorY=position.y; }
#endif
    float GetHP() const { return hp_; }
    bool IsDead() const { return hp_ <= 0; }
    bool HasFatalFall() const { return motion_.fatalFall; }

    void SetLookSensitivityMultiplier(float multiplier) {
        if (!std::isfinite(multiplier)) return;
        lookSensitivityMultiplier_ =
            std::clamp(multiplier, 0.05f, 2.0f);
    }

private:
    void SyncVisuals(float dt);
    WeaponRuntime currentWeapon_, holsteredWeapon_;
    bool throwableSelected_=false;
    uint64_t weaponEquipRevision_ = 0;
    uint64_t mouseButtonResetCount_ = 0;
    const StageWorld* stageWorld_ = nullptr;
    StageWorld::PlayerMotion motion_;
    float hp_ = 100.0f;
    yanEngine::Vector3 lastImpactDirection_{};
    PlayerHitReaction hitReaction_;
    PlayerFastStatus fastStatus_;
    yanEngine::Transform transform_{{1.0f, 1.0f, 1.0f}, {}, {3.0f, 0.0f, -6.0f}};
    fpsMotion::Settings settings_;
    const GameSettings* gameSettings_ = nullptr;
    yanEngine::Camera* camera_ = nullptr;
    yanEngine::Object3d object_;

    float lookSensitivityMultiplier_ = 1.0f;
    bool movementEnabled_ = true;

};
