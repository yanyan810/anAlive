#pragma once
#include "WeaponSystem.h"
#include "StageWorld.h"
#include "EnemyParts.h"
#include <functional>
#include <span>

struct BulletTracer {
    WeaponTracerSettings settings;
    yanEngine::Vector3 origin, muzzle;
    // Fixed at firing time. Drawing stays on a single straight path even when the bullet moves.
    std::optional<yanEngine::Vector3> visualTarget;
    float age = 0;
    float launchDelay = 0;
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    yanEngine::Vector3 aimOrigin{}, aimPoint{};
    bool hit = false;
#endif
};

struct Bullet {
    yanEngine::Vector3 position{}, previousPosition{}, direction{0,0,1};
    float speed = 120, damage = 0, remainingLife = 3, remainingRange = 100;
    bool active = true;
    bool hideSimpleVisual = false;
    std::optional<BulletTracer> tracer;
};

struct FinishedBulletTracer {
    Bullet bullet;
    float elapsed = 0;
};

struct BulletTracerSegment {
    yanEngine::Vector3 tail, head;
    float opacity = 0;
};

bool HasBulletTracer(const Bullet& bullet, float timeAfterStop = 0);
size_t BuildBulletTracerSegments(const Bullet& bullet, float timeAfterStop, const StageWorld& world,
    const std::span<BulletTracerSegment>& output);

struct BulletHit {
    float distance = 0;
    yanEngine::Vector3 position{};
    EnemyPartType part = EnemyPartType::None;
    size_t enemyIndex = 0;
    bool wall = true;
    size_t partIndex=kNoEnemyPart;
    size_t targetIndex=std::numeric_limits<size_t>::max(); // Optional scene-owned shootable.
    size_t colliderIndex=std::numeric_limits<size_t>::max();
};
using BulletTrace = std::function<std::optional<BulletHit>(const yanEngine::Vector3&, const yanEngine::Vector3&, float)>;
using BulletImpact = std::function<void(const Bullet&, const BulletHit&)>;
using BulletFinished = std::function<void(const Bullet&)>;
using BulletEnemyRaycast = std::function<bool(size_t, const yanEngine::Vector3&, const yanEngine::Vector3&, float, EnemyPartHit&)>;

struct BulletShotPose {
    yanEngine::Vector3 muzzle;
    yanEngine::Vector3 direction;
};

// Shared by aiming and movement sweeps. Walls win equal-distance ties.
std::optional<BulletHit> TraceBulletPath(const yanEngine::Vector3& origin, const yanEngine::Vector3& direction,
    float distance, const StageWorld& world, size_t enemyCount, const BulletEnemyRaycast& raycastEnemy,
    const BulletTrace& raycastTarget = {});

// CPU-only simulation; rendering and game-specific impact reactions live in BulletManager.
// Copying this state also supports Debug timeline rewind without copying GPU resources.
class BulletSimulation {
public:
    static constexpr size_t kMaxBullets = 1024;
    bool Spawn(const Bullet& bullet);
    size_t SpawnShot(const WeaponDefinition& weapon, const yanEngine::Matrix4x4& cameraWorld,
        float adsBlend, std::mt19937& random, const BulletTrace& trace, BulletShotPose* shotPose = nullptr,
        const std::optional<yanEngine::Vector3>& visualMuzzle = std::nullopt);
    void Update(float dt, const BulletTrace& trace, const BulletImpact& impact, const BulletFinished& finished = {});
    void Clear() { bullets_.clear(); }
    const std::vector<Bullet>& Bullets() const { return bullets_; }
private:
    std::vector<Bullet> bullets_;
};
