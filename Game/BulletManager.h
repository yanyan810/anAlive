#pragma once
#include "Bullet.h"
#include "Enemy.h"

struct BulletEnemyImpact {
    size_t enemyIndex = 0;
    EnemyPartType part = EnemyPartType::None;
    EnemyBulletHitResult result;
    std::string partName;
};

class BulletManager {
public:
    enum class VisualStyle { Standard, FirstPerson };
    void Initialize(Object3dCommon* common, DirectXCommon* dx, Camera* camera);
    void Spawn(const WeaponDefinition& weapon, const Matrix4x4& cameraWorld, float adsBlend,
        std::mt19937& random, const StageWorld& world, const std::vector<Enemy*>& enemies,
        const BulletTrace& raycastTarget = {}, BulletShotPose* shotPose = nullptr,
        std::optional<Vector3> visualMuzzle = std::nullopt);
    void Update(float dt, const StageWorld& world, const std::vector<Enemy*>& enemies,
        const std::function<void(const BulletEnemyImpact&)>& onImpact,
        const BulletTrace& raycastTarget = {}, const BulletImpact& onTargetImpact = {},
        const BulletImpact& onWallImpact = {});
    void Draw(VisualStyle style = VisualStyle::Standard);
    bool HasTracers() const;
    void DrawTracers(const StageWorld& world);
    void Clear() { simulation_.Clear(); finishedTracers_.clear(); }
    size_t Count() const { return simulation_.Bullets().size(); }
    const BulletSimulation& Capture() const { return simulation_; }
    const std::vector<FinishedBulletTracer>& CaptureFinishedTracers() const { return finishedTracers_; }
    void Restore(const BulletSimulation& state, std::span<const FinishedBulletTracer> tracers = {}) {
        simulation_ = state;
        finishedTracers_.assign(tracers.begin(), tracers.end());
    }
private:
    static constexpr size_t kMaxFinishedTracers = 128;
    void EnsureVisuals(size_t count);
    BulletSimulation simulation_;
    std::vector<FinishedBulletTracer> finishedTracers_;
    // Reuse renderer slots instead of allocating/deleting GPU buffers on every shot.
    std::vector<std::unique_ptr<Object3d>> visuals_;
    Object3dCommon* common_ = nullptr;
    DirectXCommon* dx_ = nullptr;
    Camera* camera_ = nullptr;
};
