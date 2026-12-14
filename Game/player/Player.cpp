#include "Player.h"
#include "Input.h"
#include "GameSettings.h"

void Player::Initialize(yanEngine::Object3dCommon* common, yanEngine::DirectXCommon* dx, yanEngine::Camera* camera,
    const GameSettings* gameSettings) {
    gameSettings_ = gameSettings;
    hp_ = 100.0f;
    lastImpactDirection_={};
    hitReaction_={};
    fastStatus_={};
    movementEnabled_ = true;
    motion_ = {};
    camera_ = camera;
    object_.Initialize(common, dx);
    object_.SetCamera(camera);
    object_.SetModel("cube/cube.obj");
    object_.SetScale({0.5f, 1.0f, 0.5f});
    object_.SetIsVisible(false);
}
void Player::PrepareStance(const yanEngine::Input& input,float dt) {
    if (!movementEnabled_ || !input.IsCameraControlEnabled() || !input.HasFocus()) return;
    const bool wantsCrouch=input.IsKeyPressed(DIK_LCONTROL);
    const bool blocked=motion_.crouchBlend>0 && stageWorld_ &&
        !stageWorld_->CanStand(transform_.translate,.4f,ColliderHeight(),1.8f);
    motion_.crouched=wantsCrouch || blocked;
    const float step=std::max(0.0f,dt)/settings_.crouchTransitionTime;
    motion_.crouchBlend=motion_.crouched ? std::min(1.0f,motion_.crouchBlend+step) :
        std::max(0.0f,motion_.crouchBlend-step);
}
void Player::Update(const yanEngine::Input& input, float dt, bool stancePrepared) {
    if (!stancePrepared) PrepareStance(input,dt);
    const auto previous=transform_.translate;
    if (input.IsCameraControlEnabled() && input.HasFocus()) {
        const POINT mouse = input.GetMouseDelta();
        auto lookSettings = settings_;
        if (gameSettings_) lookSettings.mouseSensitivity = gameSettings_->MouseSensitivity();

        fpsMotion::Look(
            transform_,
            static_cast<float>(mouse.x),
            static_cast<float>(mouse.y),
            lookSettings,
            lookSensitivityMultiplier_);

        const float forward = static_cast<float>(input.IsKeyPressed(DIK_W)) - static_cast<float>(input.IsKeyPressed(DIK_S));
        const float right = static_cast<float>(input.IsKeyPressed(DIK_D)) - static_cast<float>(input.IsKeyPressed(DIK_A));
        if (movementEnabled_ && !IsFastGrabbed()) {
            auto moveSettings=settings_;
            moveSettings.moveSpeed*=1.0f+(settings_.crouchSpeedMultiplier-1.0f)*motion_.crouchBlend;
            moveSettings.moveSpeed*=fastStatus_.MovementMultiplier();
            fpsMotion::Move(transform_,right,forward,dt,moveSettings);
            if (stageWorld_ && motion_.grounded && input.IsKeyTrigger(DIK_SPACE)) {
                motion_.verticalSpeed=std::sqrt(2.0f*20.0f*settings_.jumpHeight);
                motion_.grounded=false;
                motion_.airborneDrop=0;
            }
        }
    }
    if (movementEnabled_ && stageWorld_) transform_.translate=stageWorld_->MovePlayer(previous,transform_.translate,dt,motion_,.4f,ColliderHeight(),true);
    SyncVisuals(dt);
}
int32_t Player::UpdateShooting(const yanEngine::Input& input, float dt, bool allowFire, bool allowReload, bool cancelBurst, WeaponShotTimes* times) {
    // A burst started before opening the settings menu must not fire on resume.
    const auto mouseButtonResetCount = input.MouseButtonResetCount();
    if (mouseButtonResetCount_ != mouseButtonResetCount || (!allowFire && cancelBurst)) {
        currentWeapon_.CancelBurst();
    }
    mouseButtonResetCount_ = mouseButtonResetCount;
    const bool firePressed=allowFire && input.IsLeftMouseTrigger();
    const bool reloadOnFire=allowReload && firePressed && currentWeapon_.Magazine()==0;
    return currentWeapon_.Step(dt,
        firePressed && !reloadOnFire, allowFire && !reloadOnFire && input.IsLeftMousePressed(),
        reloadOnFire || (allowReload && input.IsKeyTrigger(DIK_R)), times);
}
void Player::SyncVisuals(float dt) {
    object_.SetTranslate(transform_.translate + yanEngine::Vector3{0.0f, 1.0f, 0.0f});
    object_.SetRotate({0.0f, transform_.rotate.y, 0.0f});
    camera_->SetTranslate(EyePosition());
    camera_->SetRotate(transform_.rotate);
    camera_->Update();
    object_.Update(dt);
}
