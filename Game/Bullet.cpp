#include "Bullet.h"
#include <cstdint>

namespace {
    yanEngine::Vector3 Cross(const yanEngine::Vector3& a, const yanEngine::Vector3& b) {
        return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
    }
    yanEngine::Vector3 Unit(const yanEngine::Vector3& value, const yanEngine::Vector3& fallback) {
        const float length = StageLength(value);
        return length > 1e-6f && std::isfinite(length) ? value*(1/length) : fallback;
    }

    float Ease(float value) {
        const float t = std::clamp(value, 0.0f, 1.0f);
        return t * t * (3 - 2 * t);
    }

    float TracerStopFade(const Bullet& bullet, float distance, float timeAfterStop) {
        if (bullet.active) return 0;
        const auto& tracer = *bullet.tracer;
        const float timeToHead = std::max(0.0f, distance / tracer.settings.speed + tracer.launchDelay - tracer.age);
        return std::clamp((timeAfterStop - timeToHead) / tracer.settings.fadeOutTime, 0.0f, 1.0f);
    }

    void AdvanceTracer(BulletTracer& tracer, const yanEngine::Vector3& direction, float dt) {
        if (tracer.age == 0) {
            // Use the same gameplay-to-visible distance ratio as the segment builder.
            // This keeps every pellet's first visible trail attached to the muzzle.
            const auto target = tracer.visualTarget.value_or(tracer.origin + direction * 100.0f);
            const float visualLength = StageLength(target - tracer.muzzle);
            const float gameplayLength = StageLength(target - tracer.origin);
            if (visualLength > .001f && gameplayLength > .001f) {
                const float initialDistance = .9f * tracer.settings.trailLength * gameplayLength / visualLength;
                tracer.launchDelay = std::max(0.0f, dt - initialDistance / tracer.settings.speed);
            }
        }
        tracer.age += dt;
    }
}

bool HasBulletTracer(const Bullet& bullet, float timeAfterStop) {
    if (!bullet.tracer) return false;
    const auto& tracer = *bullet.tracer;
    const float age = tracer.age + timeAfterStop;
    if (age <= 0 || age >= tracer.settings.lifetime) return false;
    const float distance = StageLength(bullet.position - tracer.origin);
    return distance > .001f && TracerStopFade(bullet, distance, timeAfterStop) < 1;
}

size_t BuildBulletTracerSegments(const Bullet& bullet, float timeAfterStop, const StageWorld& world,
    const std::span<BulletTracerSegment>& output) {
    if (output.empty() || !HasBulletTracer(bullet, timeAfterStop)) return 0;
    const auto& tracer = *bullet.tracer;
    const auto& settings = tracer.settings;
    const auto travelled = bullet.position - tracer.origin;
    const float distance = StageLength(travelled);
    const float age = tracer.age + timeAfterStop;
    const float stopFade = TracerStopFade(bullet, distance, timeAfterStop);
    const float head = std::min(distance, settings.speed * (age - tracer.launchDelay));
    const float launch = .72f + .28f * Ease(age / .035f);
    const float opacity = launch * (1 - Ease(stopFade)) * (1 - Ease((age / settings.lifetime - .8f) / .2f));

    // Never steer the visible tracer towards the gameplay ray after launch.
    // The single fixed target is chosen at firing time (a predicted hit or range end).
    // That makes every displayed point collinear for the entire life of the shot.
    const yanEngine::Vector3 target = tracer.visualTarget.value_or(
        tracer.origin + bullet.direction * 100.0f);
    const yanEngine::Vector3 muzzleToTarget = target - tracer.muzzle;
    const float visibleLength = StageLength(muzzleToTarget);
    const float gameplayLength = StageLength(target - tracer.origin);
    if (visibleLength <= .001f || gameplayLength <= .001f ||
        StageDot(muzzleToTarget, bullet.direction) <= .001f) return 0;

    const yanEngine::Vector3 visualDirection = muzzleToTarget * (1.0f / visibleLength);
    // Map the simulated flight fraction onto the *same* straight visible ray.
    // At a predicted hit the final head position agrees with the contact point.
    float visibleHead = std::clamp(head * (visibleLength / gameplayLength), 0.0f, visibleLength);
    const float visibleTail = std::max(0.0f, visibleHead - settings.trailLength);

    // Clip the full shot ray, not a bent connector. Never continue drawing
    // on the far side of an intervening stage wall.
    StageHit obstruction;
    if (visibleHead > .001f && world.Raycast(tracer.muzzle, visualDirection, visibleHead, obstruction) &&
        obstruction.distance < visibleHead - .002f) {
        visibleHead = std::max(0.0f, obstruction.distance - .0001f);
    }
    if (visibleHead <= visibleTail + .001f) return 0;

    output[0] = {
        tracer.muzzle + visualDirection * visibleTail,
        tracer.muzzle + visualDirection * visibleHead,
        opacity
    };
    return 1;
}

std::optional<BulletHit> TraceBulletPath(const yanEngine::Vector3& origin, const yanEngine::Vector3& direction,
    float distance, const StageWorld& world, size_t enemyCount, const BulletEnemyRaycast& raycastEnemy,
    const BulletTrace& raycastTarget) {
    std::optional<BulletHit> closest;
    // 壁までに探索範囲を絞り、壁と同距離の敵より壁を優先して遮蔽物越しの命中を防ぐ。
    StageHit wall;
    if (world.Raycast(origin, direction, distance, wall)) {
        distance = wall.distance;
        closest = BulletHit{distance, origin+direction*distance, EnemyPartType::None, 0, true};
        closest->colliderIndex = wall.colliderIndex;
    }
    for (size_t i=0; i<enemyCount; ++i) {
        EnemyPartHit part;
        if (raycastEnemy(i, origin, direction, distance, part) &&
            (!closest || part.distance < distance)) {
            distance = part.distance;
            closest = BulletHit{distance, origin+direction*distance, part.part, i, false, part.partIndex};
        }
    }
    if (raycastTarget) {
        const auto target = raycastTarget(origin, direction, distance);
        if (target && (!closest || target->distance < distance)) closest = target;
    }
    return closest;
}

bool BulletSimulation::Spawn(const Bullet& source) {
    if (bullets_.size() >= kMaxBullets || !source.active ||
        !std::isfinite(source.speed) || source.speed <= 0 ||
        !std::isfinite(source.remainingLife) || source.remainingLife <= 0 ||
        !std::isfinite(source.remainingRange) || source.remainingRange <= 0 ||
        !std::isfinite(source.damage) || source.damage < 0 ||
        !std::isfinite(StageLength(source.position))) return false;
    const float length = StageLength(source.direction);
    if (!std::isfinite(length) || length <= 1e-6f) return false;
    Bullet bullet = source;
    // 方向ベクトルの長さが弾速や射程に影響しないよう、生成時に単位化する。
    bullet.direction *= 1/length;
    bullet.previousPosition = bullet.position;
    bullets_.push_back(bullet);
    return true;
}

size_t BulletSimulation::SpawnShot(const WeaponDefinition& weapon, const yanEngine::Matrix4x4& cameraWorld,
    float adsBlend, std::mt19937& random, const BulletTrace& trace, BulletShotPose* shotPose,
    const std::optional<yanEngine::Vector3>& visualMuzzle) {
    // 上限付近で散弾の一部だけが生成されないよう、1発分の空きを先に確認する。
    const bool canSpawn = weapon.pelletCount > 0 && weapon.pelletCount <= 64 &&
        bullets_.size()+static_cast<size_t>(weapon.pelletCount) <= kMaxBullets;
    if (!canSpawn && !shotPose) return 0;
    const yanEngine::Vector3 eye{cameraWorld.m[3][0], cameraWorld.m[3][1], cameraWorld.m[3][2]};
    const yanEngine::Vector3 forward{cameraWorld.m[2][0], cameraWorld.m[2][1], cameraWorld.m[2][2]};
    const yanEngine::Vector3 right{cameraWorld.m[0][0], cameraWorld.m[0][1], cameraWorld.m[0][2]};
    const yanEngine::Vector3 up{cameraWorld.m[1][0], cameraWorld.m[1][1], cameraWorld.m[1][2]};
    // Gameplay origin. The first-person model socket is used only by the tracer.
    constexpr float muzzleRight=.20f, muzzleDown=.15f, muzzleForward=.50f;
    yanEngine::Vector3 muzzle = eye+right*muzzleRight-up*muzzleDown+forward*muzzleForward;
    const auto offset = muzzle-eye;
    const float offsetLength = StageLength(offset);
    const auto offsetDirection = offset*(1/offsetLength);
    // Never spawn through a thin wall or an enemy touching the muzzle.
    if (const auto blocked = trace(eye, offsetDirection, offsetLength))
        muzzle = eye+offsetDirection*std::max(0.0f, blocked->distance-.001f);
    // 視点と銃口の位置の差を補正し、銃口から照準先へ飛ばす。ここでは照準だけを求め、ダメージは移動時に判定する。
    const auto aimedHit = trace(eye, forward, weapon.range);
    const auto aim = eye+forward*(aimedHit ? aimedHit->distance : weapon.range);
    const auto aimForward = Unit(aim-muzzle, forward);
    if (shotPose) *shotPose = {muzzle, aimForward};
    if (!canSpawn) return 0;
    const auto aimRight = Unit(Cross(up, aimForward), right);
    const auto aimUp = Unit(Cross(aimForward, aimRight), up);
    const float spread = WeaponSpreadHalfAngleDegrees(weapon, adsBlend);
    size_t spawned = 0;
    for (int32_t pellet=0; pellet<weapon.pelletCount; ++pellet) {
        Bullet bullet;
        bullet.position = muzzle;
        bullet.direction = WeaponPelletDirection(aimForward, aimRight, aimUp, spread, random);
        bullet.speed = weapon.bulletSpeed;
        bullet.remainingLife = weapon.bulletLifeTime;
        bullet.remainingRange = weapon.range;
        bullet.damage = weapon.damage;
        bullet.hideSimpleVisual = weapon.tracer.has_value();
        if (weapon.tracer && weapon.tracer->enabled) {
            bullet.tracer = BulletTracer{*weapon.tracer, muzzle, visualMuzzle.value_or(muzzle)};
            // Predict the end of this pellet's gameplay ray once. This is ONLY
            // for visuals; the real collision/damage still happens during Update.
            const auto expectedHit = trace(muzzle, bullet.direction, weapon.range);
            bullet.tracer->visualTarget = expectedHit ? expectedHit->position :
                muzzle + bullet.direction * weapon.range;
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
            bullet.tracer->aimOrigin = eye;
            bullet.tracer->aimPoint = aim;
#endif
        }
        spawned += Spawn(bullet) ? 1 : 0;
    }
    return spawned;
}

void BulletSimulation::Update(float dt, const BulletTrace& trace, const BulletImpact& impact, const BulletFinished& finished) {
    if (!std::isfinite(dt) || dt <= 0) return;
    for (auto& bullet : bullets_) {
        if (!bullet.active) continue;
        // 寿命・射程を超えて進まないよう、最終フレームでは移動区間を短くする。
        const float elapsed = std::min(dt, bullet.remainingLife);
        const float distance = std::min(bullet.speed*elapsed, bullet.remainingRange);
        bullet.previousPosition = bullet.position;
        bullet.position += bullet.direction*distance;
        bullet.remainingLife = std::max(0.0f, bullet.remainingLife-elapsed);
        bullet.remainingRange = std::max(0.0f, bullet.remainingRange-distance);
        if (bullet.tracer) AdvanceTracer(*bullet.tracer, bullet.direction, dt);
        // 移動先の点だけでなく区間全体を調べ、高速な弾が薄い壁や敵をすり抜けるのを防ぐ。
        // Trace even the final partial interval before expiring the bullet.
        const auto hit = trace(bullet.previousPosition, bullet.direction, distance);
        if (hit) {
            bullet.position = hit->position;
            bullet.active = false;
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
            if (bullet.tracer) bullet.tracer->hit = true;
#endif
        } else if (bullet.remainingLife <= 0 || bullet.remainingRange <= 0) bullet.active = false;
        if (!bullet.active && finished) finished(bullet);
        if (hit) impact(bullet, *hit);
    }
    std::erase_if(bullets_, [](const Bullet& bullet) { return !bullet.active; });
}
