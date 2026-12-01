#include "Bullet.h"

namespace {
    Vector3 Cross(const Vector3& a, const Vector3& b) {
        return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
    }
    Vector3 Unit(const Vector3& value, const Vector3& fallback) {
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
        const float timeToHead = std::max(0.0f, distance / tracer.settings.speed - tracer.age);
        const float fadeTime = std::clamp(tracer.settings.trailLength / tracer.settings.speed, .05f, .11f);
        return std::clamp((timeAfterStop - timeToHead) / fadeTime, 0.0f, 1.0f);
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
    std::span<BulletTracerSegment> output) {
    if (output.empty() || !HasBulletTracer(bullet, timeAfterStop)) return 0;
    const auto& tracer = *bullet.tracer;
    const auto& settings = tracer.settings;
    const auto travelled = bullet.position - tracer.origin;
    const float distance = StageLength(travelled);
    const auto ahead = travelled * (1.0f / distance);
    const float age = tracer.age + timeAfterStop;
    const float stopFade = TracerStopFade(bullet, distance, timeAfterStop);
    const float head = std::min(distance, settings.speed * age);
    const float tail = std::max(0.0f, head - settings.trailLength * (1 - Ease(stopFade)));
    if (head - tail <= .001f) return 0;
    const float launch = .72f + .28f * Ease(age / .035f);
    const float opacity = launch * (1 - Ease(stopFade)) * (1 - Ease((age / settings.lifetime - .8f) / .2f));

    // At close impacts the visual muzzle joins the exact contact point. For longer
    // shots it joins the confirmed flight path within the first 1.8 world units.
    constexpr float mergeDistance = 1.8f;
    const float join = bullet.active ? mergeDistance : std::min(mergeDistance, distance);
    const auto muzzle = tracer.muzzle;
    const auto onPath = [&](float at) { return at >= distance ? bullet.position : tracer.origin + ahead * at; };
    const auto joinPoint = join == distance ? bullet.position : tracer.origin + ahead * join;
    const auto beforeJoin = [&](float at) { return muzzle + (joinPoint - muzzle) * (at / join); };
    const bool needsBridge = tail < join && StageLength(muzzle - tracer.origin) > .001f;
    bool useBridge = needsBridge;
    if (needsBridge) {
        // Inspect the muzzle correction only. It has no say in collision or damage.
        const auto bridge = beforeJoin(std::min(head, join)) - muzzle;
        const float length = StageLength(bridge);
        StageHit obstruction;
        if (length > .001f && world.Raycast(muzzle, bridge, length, obstruction) &&
            obstruction.distance < length - .002f) useBridge = false;
    }
    size_t count = 0;
    const auto append = [&](const Vector3& start, const Vector3& end, float from, float to) {
        if (count == output.size() || StageLength(end - start) <= .001f) return;
        output[count++] = {start, end, settings.width, settings.brightness, opacity,
            (from - tail) / (head - tail), (to - tail) / (head - tail)};
    };
    if (useBridge) {
        const float bridgeEnd = std::min(head, join);
        append(beforeJoin(tail), beforeJoin(bridgeEnd), tail, bridgeEnd);
        if (head > join) append(onPath(join), onPath(head), join, head);
    } else {
        append(onPath(tail), onPath(head), tail, head);
    }
    return count;
}

std::optional<BulletHit> TraceBulletPath(const Vector3& origin, const Vector3& direction,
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

size_t BulletSimulation::SpawnShot(const WeaponDefinition& weapon, const Matrix4x4& cameraWorld,
    float adsBlend, std::mt19937& random, const BulletTrace& trace, BulletShotPose* shotPose,
    std::optional<Vector3> visualMuzzle) {
    // 上限付近で散弾の一部だけが生成されないよう、1発分の空きを先に確認する。
    const bool canSpawn = weapon.pelletCount > 0 && weapon.pelletCount <= 64 &&
        bullets_.size()+static_cast<size_t>(weapon.pelletCount) <= kMaxBullets;
    if (!canSpawn && !shotPose) return 0;
    const Vector3 eye{cameraWorld.m[3][0], cameraWorld.m[3][1], cameraWorld.m[3][2]};
    const Vector3 forward{cameraWorld.m[2][0], cameraWorld.m[2][1], cameraWorld.m[2][2]};
    const Vector3 right{cameraWorld.m[0][0], cameraWorld.m[0][1], cameraWorld.m[0][2]};
    const Vector3 up{cameraWorld.m[1][0], cameraWorld.m[1][1], cameraWorld.m[1][2]};
    // Temporary muzzle until a first-person weapon model supplies a socket transform.
    constexpr float muzzleRight=.20f, muzzleDown=.15f, muzzleForward=.50f;
    Vector3 muzzle = eye+right*muzzleRight-up*muzzleDown+forward*muzzleForward;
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
    const float spread = weapon.hipSpreadDegrees+
        (weapon.adsSpreadDegrees-weapon.hipSpreadDegrees)*std::clamp(adsBlend, 0.0f, 1.0f);
    size_t spawned = 0;
    for (int pellet=0; pellet<weapon.pelletCount; ++pellet) {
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
        if (bullet.tracer) bullet.tracer->age += dt;
        // 移動先の点だけでなく区間全体を調べ、高速な弾が薄い壁や敵をすり抜けるのを防ぐ。
        // Trace even the final partial interval before expiring the bullet.
        const auto hit = trace(bullet.previousPosition, bullet.direction, distance);
        if (hit) {
            bullet.position = hit->position;
            bullet.active = false;
        } else if (bullet.remainingLife <= 0 || bullet.remainingRange <= 0) bullet.active = false;
        if (!bullet.active && finished) finished(bullet);
        if (hit) impact(bullet, *hit);
    }
    std::erase_if(bullets_, [](const Bullet& bullet) { return !bullet.active; });
}
