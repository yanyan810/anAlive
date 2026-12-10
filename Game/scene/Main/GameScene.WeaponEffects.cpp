#include "GameScene.h"
#include "GameApp.h"
#include "GeometryGenerator.h"
#include "ModelManager.h"
#include "ParticleManager.h"
#include <numbers>
#include <numeric>
#include <span>

namespace {
    constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;
    // Crouch ADS affects spread, not the weapon view offset.
    const YanEngine::Vector3 kShotgunShellScale{.0105f, .024f, .0105f};
    const YanEngine::Vector3 kRifleCasingScale{.0075f, .0175f, .0075f};

    float SmoothStep(float t) { return t * t * (3.0f - 2.0f * t); }

    YanEngine::Vector3 WorldDirection(const YanEngine::Vector3& direction, const YanEngine::Matrix4x4& world) {
        const YanEngine::Vector3 transformed{
            direction.x * world.m[0][0] + direction.y * world.m[1][0] + direction.z * world.m[2][0],
            direction.x * world.m[0][1] + direction.y * world.m[1][1] + direction.z * world.m[2][1],
            direction.x * world.m[0][2] + direction.y * world.m[1][2] + direction.z * world.m[2][2]};
        return YanEngine::Matrix4x4::Normalize(transformed);
    }

    YanEngine::Model* CasingModel() {
        auto* models = YanEngine::ModelManager::GetInstance();
        if (auto* model = models->FindModel("WeaponCasingCylinder")) return model;
        YanEngine::Model::ModelData data;
        YanEngine::Model::MeshData mesh;
        mesh.vertices = YanEngine::geometryGenerator::GenerateCylinderTriList(10, 1.0f, 2.0f);
        mesh.vertexCount = static_cast<uint32_t>(mesh.vertices.size());
        mesh.indexCount = mesh.vertexCount;
        data.indices.resize(mesh.indexCount);
        std::iota(data.indices.begin(), data.indices.end(), 0u);
        data.meshes.push_back(std::move(mesh));
        data.materials.emplace_back();
        data.rootNode.name = "WeaponCasingCylinder";
        data.rootNode.meshIndices.push_back(0);
        return models->CreatePrimitiveModel("WeaponCasingCylinder", data);
    }
}

GameScene::WeaponRecoilPose GameScene::SampleWeaponRecoil(const WeaponRecoilSettings& recoil, double time) const {
    float strength = 0, sway = 0;
    for (size_t i = 0; i < weaponRecoilCount_; ++i) {
        const auto& pulse = weaponRecoilPulses_[i];
        const float age = static_cast<float>(time - pulse.time);
        if (age < 0 || age >= recoil.kickTime + recoil.returnTime) continue;
        const float envelope = age < recoil.kickTime ?
            .6f + .4f * SmoothStep(age / recoil.kickTime) :
            1.0f - SmoothStep((age - recoil.kickTime) / recoil.returnTime);
        strength += envelope * pulse.scale;
        sway += envelope * pulse.scale * pulse.yawSign;
    }
    strength = std::min(strength, 2.35f);
    return {{-recoil.pitchDegrees * strength * kRadiansPerDegree,
        recoil.yawDegrees * std::clamp(sway, -1.25f, 1.25f) * kRadiansPerDegree, 0},
        recoil.backwardDistance * strength};
}

YanEngine::Vector3 GameScene::WeaponCameraRotation(const WeaponRecoilSettings& recoil, double time) const {
    return player_.GetTransform().rotate + SampleWeaponRecoil(recoil, time).rotation * recoil.cameraMultiplier;
}

YanEngine::Matrix4x4 GameScene::WeaponViewWorld(const WeaponShotEffects& effects, double time, const YanEngine::Matrix4x4& cameraWorld) const {
    return WeaponViewWorld(effects, SampleWeaponRecoil(effects.recoil, time), cameraWorld);
}

YanEngine::Matrix4x4 GameScene::WeaponViewWorld(const WeaponShotEffects& effects, const WeaponRecoilPose& recoil, const YanEngine::Matrix4x4& cameraWorld) {
    const float s = effects.modelScale;
    const auto model = YanEngine::Matrix4x4::MakeAffineMatrix({s, s, s}, effects.modelRotationDegrees * kRadiansPerDegree, {});
    const auto restOffset = effects.viewOffset;
    const auto local = YanEngine::Matrix4x4::Multiply(model, YanEngine::Matrix4x4::MakeAffineMatrix({1, 1, 1}, recoil.rotation,
        restOffset - YanEngine::Vector3{0, 0, recoil.backward}));
    return YanEngine::Matrix4x4::Multiply(local, cameraWorld);
}

GameScene::MuzzleAnchor GameScene::ResolveWeaponMuzzle(const WeaponShotEffects& effects, const YanEngine::Matrix4x4& world) const {
    const auto direction = WorldDirection(effects.muzzle.direction, world);
    // Center the visible glow just ahead of the muzzle face so the barrel does not cover it.
    auto anchor = ClipMuzzleAnchor(StagePoint(effects.muzzle.position, world) + direction * .048f);
    anchor.direction = direction;
    return anchor;
}

void GameScene::SyncWeaponEffects() {
    const auto revision = player_.WeaponEquipRevision();
    if (weaponEffectsEquipRevision_ == revision) return;
    if (weaponRecoilCount_ == 0 && player_.CurrentWeapon().Definition().shotEffects) {
        ClearMuzzleSmoke();
        ClearMuzzleLight();
    }
    ClearWeaponEffects();
    weaponEffectsEquipRevision_ = revision;
}

void GameScene::ClearWeaponEffects() {
    // Avoid clearing legacy smoke or a held lighting preview on a legacy-to-legacy equip.
    if (weaponRecoilCount_ != 0) {
        ClearMuzzleSmoke();
        ClearMuzzleLight();
    }
    weaponRecoilCount_ = nextWeaponRecoil_ = 0;
    weaponEffectsTime_ = 0;
    weaponCasings_.fill({});
}

void GameScene::UpdateWeaponEffects(float dt, const WeaponShotTimes& shots, const std::span<YanEngine::Vector3>& tracerMuzzles) {
    const auto& weapon = player_.CurrentWeapon().Definition();
    if (!weapon.shotEffects) return;
    const auto& effects = *weapon.shotEffects;
    const auto& casing = effects.casing;
    const double frameStart = weaponEffectsTime_;
    const double frameEnd = frameStart + dt;
    auto* particles = YanEngine::ParticleManager::GetInstance();
    const auto cameraAt = [&](double time) {
        return YanEngine::Matrix4x4::MakeAffineMatrix({1, 1, 1}, WeaponCameraRotation(effects.recoil, time), camera_.GetTranslate());
    };

    auto casingTime = frameStart;
    const auto advanceCasings = [&](double end, bool includeEjectionAtEnd) {
        for (auto& entry : weaponCasings_) {
            using State = WeaponCasing::State;
            if (entry.state == State::Inactive || entry.ejectAt > end) continue;
            if (end - entry.ejectAt >= casing.lifetime) {
                entry.state = State::Inactive;
                continue;
            }
            if (entry.state == State::Pending) {
                if (!includeEjectionAtEnd && entry.ejectAt == end) continue;
                const auto world = WeaponViewWorld(effects, entry.ejectAt, cameraAt(entry.ejectAt));
                const auto position = StagePoint(casing.position, world);
                entry.position = ClipMuzzleAnchor(position).position;
                entry.velocity = WorldDirection(casing.direction, world) * casing.speed;
                entry.state = State::Flying;
            }
            if (entry.state != State::Flying) continue;
            const float elapsed = static_cast<float>(end - std::max(casingTime, entry.ejectAt));
            if (elapsed <= 0) continue;
            const float gravity = 9.81f * casing.gravityMultiplier;
            auto next = entry.position + entry.velocity * elapsed - YanEngine::Vector3{0, .5f * gravity * elapsed * elapsed, 0};
            entry.velocity.y -= gravity * elapsed;
            entry.rotation = entry.rotation + entry.spinAxis * (casing.spinDegreesPerSecond * kRadiansPerDegree * elapsed);
            const float drop = entry.position.y - next.y;
            if (drop > 0) {
                const float radius = casing.shotgunShell ? kShotgunShellScale.x : kRifleCasingScale.x;
                const YanEngine::Vector3 from{next.x, entry.position.y + .001f, next.z};
                StageHit hit;
                if (level_.EditCollision().Raycast(from, {0, -1, 0}, drop + radius + .001f, hit) && hit.normal.y > .5f) {
                    next.y = from.y - hit.distance + radius;
                    entry.velocity = {entry.velocity.x * .52f, -entry.velocity.y * .28f, entry.velocity.z * .52f};
                    if (++entry.bounceCount >= 3 || entry.velocity.y < .35f) {
                        entry.rotation = {std::numbers::pi_v<float> * .5f, entry.rotation.y, 0};
                        entry.state = State::Resting;
                    }
                }
            }
            entry.position = next;
        }
        casingTime = end;
    };

    const auto scaleEntry = muzzleWeaponScales_.find(weapon.id);
    const auto scales = scaleEntry != muzzleWeaponScales_.end() ? scaleEntry->second : MuzzleWeaponScales{};
    for (size_t i = 0; i < shots.count; ++i) {
        const double shotTime = frameStart + shots.elapsed[i];
        if (casing.enabled) advanceCasings(shotTime, false);
        // A posture multiplier can be applied here without touching aim or weapon timing.
        weaponRecoilPulses_[nextWeaponRecoil_] = {shotTime, nextWeaponRecoil_ % 2 == 0 ? 1.0f : -1.0f, 1.0f};
        nextWeaponRecoil_ = (nextWeaponRecoil_ + 1) % weaponRecoilPulses_.size();
        weaponRecoilCount_ = std::min(weaponRecoilCount_ + 1, weaponRecoilPulses_.size());

        if (effects.muzzle.enabled || i < tracerMuzzles.size()) {
            const auto world = WeaponViewWorld(effects, shotTime, cameraAt(shotTime));
            if (i < tracerMuzzles.size())
                tracerMuzzles[i] = ClipMuzzleAnchor(StagePoint(effects.muzzle.position, world)).position;
            if (effects.muzzle.enabled) {
                const auto anchor = ResolveWeaponMuzzle(effects, world);
                particles->EmitAttachedMuzzleFlash(effects.muzzle.sizeMultiplier, effects.muzzle.duration);
                EmitMuzzleSmoke(anchor.position, anchor.direction, scales.smoke, scales.verticalSmoke, true);
            }
        }
        if (casing.enabled) {
            const auto slots = std::span(weaponCasings_).first(std::clamp(casing.maxActive, 0, casing.kCapacity));
            const auto slot = std::find_if(slots.begin(), slots.end(), [](const auto& entry) {
                return entry.state == WeaponCasing::State::Inactive;
            });
            if (slot != slots.end()) {
                const float sign = nextWeaponRecoil_ % 2 == 0 ? -1.0f : 1.0f;
                *slot = {WeaponCasing::State::Pending, shotTime + casing.delay, {}, {}, {.2f, 0, sign}, {1, .47f, sign * .68f}};
            }
        }
    }
    if (casing.enabled) advanceCasings(frameEnd, true);

    weaponEffectsTime_ = frameEnd;
    camera_.SetRotate(WeaponCameraRotation(effects.recoil, frameEnd));
    camera_.Update();
    if (effects.muzzle.enabled && shots.count != 0) {
        StartMuzzleLight(scales.light * effects.muzzle.lightMultiplier, effects.muzzle.duration);
    }
}

void GameScene::DrawWeaponEffects(YanEngine::GameApp& app) {
    const auto& effects = player_.CurrentWeapon().Definition().shotEffects;
    if (!effects) return;
    const auto world = DrawHeldWeapon(app,WeaponViewWorld(*effects, weaponEffectsTime_, camera_.GetWorldMatrix()));
    const auto anchor = ResolveWeaponMuzzle(*effects, world);
    YanEngine::ParticleManager::GetInstance()->SetMuzzleFlashAttachment(anchor.position, anchor.direction,
        StagePoint(anchor.position, camera_.GetViewMatrix()).z > .13f);

    for (size_t i = 0; i < weaponCasings_.size(); ++i) {
        const auto& entry = weaponCasings_[i];
        if (entry.state != WeaponCasing::State::Flying && entry.state != WeaponCasing::State::Resting) continue;
        auto& object = casingVisuals_[i];
        if (!object) {
            object = std::make_unique<YanEngine::Object3d>();
            object->Initialize(app.ObjCom(), app.Dx());
            object->SetCamera(&camera_);
            object->SetModel(CasingModel());
            object->SetTexture("resources/white1x1.png");
            object->SetEnableLighting(1);
            object->SetShininess(28);
        }
        const bool shell = effects->casing.shotgunShell;
        object->SetScale(shell ? kShotgunShellScale : kRifleCasingScale);
        object->SetMaterialColor(shell ? YanEngine::Vector4{.62f, .11f, .08f, 1} : YanEngine::Vector4{.75f, .53f, .22f, 1});
        object->SetTranslate(entry.position);
        object->SetRotate(entry.rotation);
        object->Update(0);
        object->Draw();
    }
}
