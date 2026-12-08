#include "BulletManager.h"
#include "ParticleManager.h"

namespace {
    BulletTrace MakeTrace(const StageWorld& world, const std::vector<Enemy*>& enemies,
        const BulletTrace& raycastTarget) {
        return [&world, &enemies, &raycastTarget](const YanEngine::Vector3& origin, const YanEngine::Vector3& direction, float distance) {
            return TraceBulletPath(origin, direction, distance, world, enemies.size(),
                [&enemies](size_t i, const YanEngine::Vector3& start, const YanEngine::Vector3& unit, float range, EnemyPartHit& hit) {
                    return enemies[i]->RaycastBullet(start, unit, range, hit);
                }, raycastTarget);
        };
    }
}

void BulletManager::Initialize(YanEngine::Object3dCommon* common, YanEngine::DirectXCommon* dx, YanEngine::Camera* camera) {
    common_ = common; dx_ = dx; camera_ = camera;
    Clear();
    finishedTracers_.reserve(kMaxFinishedTracers);
    EnsureVisuals(32); // Prepare common firing loads before the first shot.
}

void BulletManager::Spawn(const WeaponDefinition& weapon, const YanEngine::Matrix4x4& cameraWorld,
    float adsBlend, std::mt19937& random, const StageWorld& world,
    const std::vector<Enemy*>& enemies, const BulletTrace& raycastTarget, BulletShotPose* shotPose,
    const std::optional<YanEngine::Vector3>& visualMuzzle) {
    simulation_.SpawnShot(weapon, cameraWorld, adsBlend, random, MakeTrace(world, enemies, raycastTarget),
        shotPose, visualMuzzle);
}

void BulletManager::Update(float dt, const StageWorld& world,
    const std::vector<Enemy*>& enemies,
    const std::function<void(const BulletEnemyImpact&)>& onImpact,
    const BulletTrace& raycastTarget, const BulletImpact& onTargetImpact, const BulletImpact& onWallImpact) {
    if (std::isfinite(dt) && dt > 0) {
        for (auto& tracer : finishedTracers_) tracer.elapsed += dt;
        std::erase_if(finishedTracers_, [](const FinishedBulletTracer& tracer) {
            return !HasBulletTracer(tracer.bullet, tracer.elapsed);
        });
    }
    simulation_.Update(dt, MakeTrace(world, enemies, raycastTarget), [&](const Bullet& bullet, const BulletHit& hit) {
        if (hit.targetIndex != std::numeric_limits<size_t>::max()) {
            if (onTargetImpact) onTargetImpact(bullet, hit);
            return;
        }
        if (hit.wall) {
            if (onWallImpact) onWallImpact(bullet, hit);
            return;
        }
        auto& enemy = *enemies[hit.enemyIndex];
        auto result = enemy.ApplyBulletDamage(hit.partIndex, bullet.damage, bullet.direction);
        enemy.ShowHitFeedback(hit.partIndex);
        if (onImpact) onImpact({hit.enemyIndex, hit.part, result, enemy.PartName(hit.partIndex)});
    }, [&](const Bullet& bullet) {
        if (!HasBulletTracer(bullet)) return;
        if (finishedTracers_.size() == kMaxFinishedTracers) finishedTracers_.erase(finishedTracers_.begin());
        finishedTracers_.push_back({bullet});
    });
}

void BulletManager::EnsureVisuals(size_t count) {
    // 描画オブジェクトは不足分だけ追加し、弾が消えた後も保持して連射時のGPUリソース生成を減らす。
    while (visuals_.size() < count) {
        auto visual = std::make_unique<YanEngine::Object3d>();
        visual->Initialize(common_, dx_);
        visual->SetCamera(camera_);
        visual->SetModel("cube/cube.obj");
        visual->SetTexture("resources/white1x1.png");
        visual->SetEnableLighting(0);
        visual->SetMaterialColor({1,1,0,1});
        visuals_.push_back(std::move(visual));
    }
}

void BulletManager::Draw(VisualStyle style) {
    const auto& bullets = simulation_.Bullets();
    const bool firstPerson = style == VisualStyle::FirstPerson;
    size_t visualIndex = 0;
    for (const auto& bullet : bullets) {
        if (firstPerson) {
            const auto displacement = bullet.position - bullet.previousPosition;
            if (bullet.hideSimpleVisual || StageDot(displacement, displacement) == 0.0f) continue;
        }
        EnsureVisuals(visualIndex + 1);
        auto& visual = *visuals_[visualIndex++];
        visual.SetTranslate(bullet.position);
        visual.SetRotate({-std::asin(std::clamp(bullet.direction.y,-1.0f,1.0f)),
            std::atan2(bullet.direction.x,bullet.direction.z),0});
        visual.SetScale(firstPerson ? YanEngine::Vector3{.0022f,.0022f,.085f} : YanEngine::Vector3{.035f,.035f,.12f});
        visual.SetMaterialColor(firstPerson ? YanEngine::Vector4{1,.83f,.36f,1} : YanEngine::Vector4{1,1,0,1});
        visual.Update(0);
        visual.Draw();
    }
}

bool BulletManager::HasTracers() const {
    return !finishedTracers_.empty() ||
        std::any_of(simulation_.Bullets().begin(), simulation_.Bullets().end(),
            [](const Bullet& bullet) { return HasBulletTracer(bullet); });
}

void BulletManager::DrawTracers(const StageWorld& world) {
    std::array<YanEngine::Particles, YanEngine::ParticleManager::kMaxStreakInstances> instances;
    size_t count = 0;
    const auto append = [&](const Bullet& bullet, float elapsed) {
        BulletTracerSegment segment;
        if (!BuildBulletTracerSegments(bullet, elapsed, world, std::span{&segment, 1})) return;
        const auto& style = bullet.tracer->settings;
        const auto axis = segment.head - segment.tail;
        YanEngine::Particles instance{};
        instance.translate = segment.tail + axis * .5f;
        instance.velocity = axis;
        instance.scale = {style.glowWidth, StageLength(axis), 1};
        // World streaks use the shared particle slots for glow RGB and the core/halo width ratio.
        instance.emissionDirection = style.glowColor * style.brightness;
        instance.currentTime = style.width / style.glowWidth;
        const auto core = style.coreColor * style.brightness;
        instance.color = {core.x, core.y, core.z, segment.opacity};
        instances[count++] = instance;
    };
    for (auto it = finishedTracers_.rbegin(); it != finishedTracers_.rend() && count < instances.size(); ++it)
        append(it->bullet, it->elapsed);
    const auto& active = simulation_.Bullets();
    for (auto it = active.rbegin(); it != active.rend() && count < instances.size(); ++it)
        append(*it, 0);
    YanEngine::ParticleManager::GetInstance()->DrawWorldStreaks(dx_->GetCommandList(), std::span(instances).first(count));
}
