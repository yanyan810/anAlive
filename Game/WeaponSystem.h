#pragma once
#include "Vector3.h"
#include <nlohmann/json_fwd.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <vector>
class StageWorld;
class Matrix4x4;
struct AABB;

enum class WeaponFireMode {
    SemiAuto,
    FullAuto,
    Burst
};

inline const char* WeaponFireModeName(WeaponFireMode mode) {
    switch (mode) {
    case WeaponFireMode::SemiAuto:
        return "SemiAuto";

    case WeaponFireMode::FullAuto:
        return "FullAuto";
    case WeaponFireMode::Burst:
        return "Burst";
    }

    return "Unknown";
}

inline bool WeaponWantsFire(
    WeaponFireMode mode,
    bool trigger,
    bool held) {

    return mode == WeaponFireMode::FullAuto
        ? held
        : trigger;
}

enum class WeaponReloadMode { Magazine, PerRound };
enum class WeaponReloadState { None, Starting, InsertingRound, Finishing };
inline const char* WeaponReloadModeName(WeaponReloadMode mode) {
    return mode == WeaponReloadMode::Magazine ? "Magazine" : "PerRound";
}
inline const char* WeaponReloadStateName(WeaponReloadState state) {
    switch (state) {
    case WeaponReloadState::Starting: return "Starting";
    case WeaponReloadState::InsertingRound: return "InsertingRound";
    case WeaponReloadState::Finishing: return "Finishing";
    default: return "None";
    }
}

enum class WeaponSlot { Main, Sub };
inline const char* WeaponSlotName(WeaponSlot slot) {
    return slot == WeaponSlot::Main ? "Main" : "Sub";
}

struct WeaponRecoilSettings {
    float backwardDistance = 0;
    float pitchDegrees = 0;
    float yawDegrees = 0;
    float kickTime = .015f;
    float returnTime = .2f;
    float cameraMultiplier = 0;
};

struct WeaponMuzzleSettings {
    bool enabled = true;
    Vector3 position{};
    Vector3 direction{0, 0, 1};
    float sizeMultiplier = 1;
    float duration = .04f;
    float lightMultiplier = 1;
};

struct WeaponCasingSettings {
    static constexpr int kCapacity = 64;
    bool enabled = false;
    bool shotgunShell = false;
    Vector3 position{};
    Vector3 direction{1, .6f, 0};
    float speed = 2.5f;
    float spinDegreesPerSecond = 720;
    float delay = .025f;
    float gravityMultiplier = 1;
    float lifetime = 2;
    int maxActive = 24;
};

struct WeaponShotEffects {
    static constexpr float kMinModelScale = .001f;
    static constexpr float kMaxModelScale = 10;

    // Muzzle and casing attachments use the imported model's local coordinates.
    Vector3 modelRotationDegrees{};
    // First-person model origin in camera space before ADS and recoil.
    Vector3 viewOffset{.135f, -.102f, .42f};
    float modelScale = 1;
    WeaponRecoilSettings recoil;
    WeaponMuzzleSettings muzzle;
    WeaponCasingSettings casing;
};

std::string ValidateWeaponViewModel(const WeaponShotEffects& effects);

struct WeaponTracerSettings {
    bool enabled = true;
    float speed = 100;
    float width = .008f;
    float brightness = 1.5f;
    float trailLength = 2.5f;
    float lifetime = 1.5f;
    float glowWidth = .032f;
    float fadeOutTime = .05f;
    Vector3 coreColor{1.0f, .94f, .76f};
    Vector3 glowColor{1.0f, .28f, .065f};
};

struct WeaponCrosshairKickSettings {
    float gapPerShotPixels = 8.0f;
    float maxExtraGapPixels = 28.0f;
    float recoveryHalfLifeSeconds = 0.12f;
    float accumulationMultiplier = 1.0f;
};

struct WeaponGroundModelSettings {
    Vector3 positionOffset{};
    Vector3 rotationDegrees{0, 0, 90};
    Vector3 scale{.5f, .5f, .5f};
    float contactOffset = .001f;
    std::optional<Vector3> collisionSize; // Full extents of the weapon in its resting pose.
};

struct WeaponDropSettings {
    Vector3 initialVelocity{.85f, .65f, 1.25f}; // Player-local right, up, forward (m/s).
    Vector3 initialAngularVelocity{25, 55, 145}; // Degrees/s around the pickup axes.
    float gravityMultiplier = 1;
    float restitution = .18f;
    float friction = 7;
    float angularDamping = 8;
    float sleepLinearSpeed = .09f;
    float sleepAngularSpeed = 8;
};

struct WeaponDefinition {
    std::string id;
    std::string displayName;
    // Typeは種類、Slotは装備分類。レアリティと抽選重みも性能から独立させる。
    std::string type = "Unknown";
    WeaponSlot slot = WeaponSlot::Main;
    int rarity = 1;
    double spawnWeight = 1;

    WeaponFireMode fireMode = WeaponFireMode::SemiAuto;
    int burstCount = 3;
    float burstInterval = .07f;
    int ammoPerShot = 1;

    float damage = 0;
    float fireInterval = 0;
    float range = 0;
    float bulletSpeed = 120.0f;
    float bulletLifeTime = 3.0f;

    int magazineSize = 0;
    int reserveAmmo = 0;
    int maxReserveAmmo = 0;
    bool infiniteReserveAmmo = false; // Magazine consumption and reload timing remain finite.

    float reloadTime = 0;
    WeaponReloadMode reloadMode = WeaponReloadMode::Magazine;
    float reloadStartTime = .25f;
    float reloadPerRoundTime = .55f;
    float reloadEndTime = .30f;
    bool reloadCanInterrupt = true;

    int pelletCount = 1;

    // 通常射撃とADS射撃の拡散半角（度）
    float hipSpreadDegrees = 0.0f;
    float adsSpreadDegrees = 0.0f;
    WeaponCrosshairKickSettings crosshairKick;

    // ADS
    float adsFovDegrees = 60.0f;
    float adsTransitionTime = 0.15f;
    float adsSensitivityMultiplier = 1.0f;

    Vector3 pickupScale{ .3f, .15f, .15f };
    Vector3 pickupColor{ 1, 1, 1 };
    WeaponGroundModelSettings groundModel;
    WeaponDropSettings drop;
    std::optional<WeaponShotEffects> shotEffects;
    std::optional<WeaponTracerSettings> tracer;
};

std::string ValidateWeaponGroundSettings(const WeaponDefinition& definition);

// The placement anchor and authored yaw are independent of the rendered model origin.
struct WeaponGroundPose {
    Vector3 position{};
    Vector3 rotation{};
    Vector3 normal{0, 1, 0};
};

WeaponGroundPose PlaceWeaponOnGround(const Vector3& position, const Vector3& rotation,
    const StageWorld& world, float fallbackFloor);
Matrix4x4 WeaponGroundModelWorld(const AABB& bounds, const WeaponGroundModelSettings& settings,
    const WeaponGroundPose& pose);

struct WeaponDropMotion {
    Vector3 position{}; // Collision and pickup center.
    Vector3 rotation{};
    Vector3 velocity{}, angularVelocity{};
    Vector3 supportNormal{0, 1, 0};
    Vector3 recoveryGround{};
    float radius = 0, halfHeight = 0;
    std::optional<float> legacyFloor;
    double pendingTime = 0;
    bool active = false;

    static std::optional<WeaponDropMotion> Start(const WeaponDefinition& definition, const Vector3& player,
        float yaw, float releaseHeight, const StageWorld* world, std::optional<float> legacyFloor = std::nullopt);
    void Update(float dt, const WeaponDropSettings& settings, const StageWorld* world);
    WeaponGroundPose GroundPose() const;
};

inline float WeaponSpreadHalfAngleDegrees(const WeaponDefinition& weapon, float adsBlend) {
    return weapon.hipSpreadDegrees +
        (weapon.adsSpreadDegrees - weapon.hipSpreadDegrees) * std::clamp(adsBlend, 0.0f, 1.0f);
}

// A step can finish an old burst and accept a new trigger in the same frame.
struct WeaponShotTimes {
    std::array<float, 128> elapsed{};
    size_t count = 0;
    void Add(float time) { elapsed[count++] = time; }
};

float AdvanceWeaponCrosshairKick(float extraGap, const WeaponCrosshairKickSettings& settings,
    float dt, const WeaponShotTimes& shots);

// Each player owns mutable ammo/timers; definitions are copied only on equip.
class WeaponRuntime {
public:
    bool Equip(const WeaponDefinition& definition) {
        // Definitions are public data. Validate again at the runtime boundary because
        // editor/tests can construct them without going through the JSON loader.
        const auto duration = [](float value) { return std::isfinite(value) && value >= 0; };
        if (definition.id.empty() || definition.magazineSize <= 0 || definition.reserveAmmo < 0 ||
            definition.maxReserveAmmo < 0 || definition.ammoPerShot <= 0 || definition.burstCount <= 0 || definition.burstCount > 64 ||
            !duration(definition.fireInterval) || !duration(definition.burstInterval) ||
            !duration(definition.reloadTime) || !duration(definition.reloadStartTime) ||
            !duration(definition.reloadPerRoundTime) || !duration(definition.reloadEndTime) ||
            definition.fireMode < WeaponFireMode::SemiAuto || definition.fireMode > WeaponFireMode::Burst ||
            definition.reloadMode < WeaponReloadMode::Magazine || definition.reloadMode > WeaponReloadMode::PerRound)
            return false;
        definition_ = definition;
        ResetAmmo();
        cooldown_ = reloadRemaining_ = 0;
        reloadState_ = WeaponReloadState::None;
        burstShotsRemaining_ = 0;
        burstTimer_ = 0;
        infiniteAmmo_ = false;
        return true;
    }
    const WeaponDefinition& Definition() const { return definition_; }
#if defined(_DEBUG) && defined(_M_X64) && defined(USE_IMGUI)
    bool ApplyLiveDefinition(const WeaponDefinition& definition);
#endif
    bool InfiniteAmmo() const { return infiniteAmmo_; }
    void SetInfiniteAmmo(bool enabled) {
        infiniteAmmo_ = enabled;
        if (enabled) {
            magazine_ = definition_.magazineSize;
            reloadState_ = WeaponReloadState::None;
            reloadRemaining_ = 0;
        }
    }
    int Magazine() const { return magazine_; }
    int Reserve() const { return reserve_; }
    void ResetAmmo() {
        magazine_ = definition_.magazineSize;
        reserve_ = std::min(definition_.reserveAmmo, definition_.maxReserveAmmo);
    }
    bool InfiniteReserveAmmo() const { return definition_.infiniteReserveAmmo; }
    bool Reloading() const { return reloadState_ != WeaponReloadState::None; }
    WeaponReloadState ReloadState() const { return reloadState_; }
    int BurstRemaining() const { return burstShotsRemaining_; }
    double BurstTimer() const { return burstTimer_; }
    double ReloadRemaining() const { return reloadRemaining_; }
    double Cooldown() const { return cooldown_; }
    // Returns completed burst shots. Caller must produce one set of pellets per shot.
    int Update(float dt, WeaponShotTimes* times = nullptr) {
        const double elapsed = std::isfinite(dt) ? std::max(0.0,static_cast<double>(dt)) : 0;
        cooldown_ = std::max(0.0,cooldown_-elapsed);
        UpdateReload(elapsed);
        int shots = 0;
        if (burstShotsRemaining_ > 0) {
            burstTimer_ -= elapsed;
            while (burstShotsRemaining_ > 0 && burstTimer_ <= 1e-7) {
                if (HasAmmo()) {
                    if (!infiniteAmmo_) magazine_ -= definition_.ammoPerShot;
                    ++shots;
                    if (times) times->Add(static_cast<float>(std::clamp(elapsed + burstTimer_, 0.0, elapsed)));
                    --burstShotsRemaining_;
                }
                if (burstShotsRemaining_ == 0 || !HasAmmo()) {
                    burstShotsRemaining_ = 0;
                    // Preserve frame overshoot: cooldown starts at the final shot's time.
                    cooldown_ = std::max(0.0,definition_.fireInterval+burstTimer_);
                    burstTimer_ = 0;
                } else burstTimer_ += definition_.burstInterval;
            }
        }
        return shots;
    }
    int Step(float dt, bool trigger, bool held, bool reloadRequested, WeaponShotTimes* times = nullptr) {
        if (times) times->count = 0;
        int shots = Update(dt, times);
        if (reloadRequested) StartReload();
        if (WeaponWantsFire(definition_.fireMode,trigger,held) && TryFire()) {
            ++shots;
            const float frameEnd = std::isfinite(dt) ? std::max(0.0f, dt) : 0.0f;
            if (times) times->Add(frameEnd);
            const int extra = Update(0); // permits burstInterval=0 without delaying the extra shots
            if (times) for (int i = 0; i < extra; ++i) times->Add(frameEnd);
            shots += extra;
        }
        return shots;
    }
    bool TryFire() {
        if (definition_.id.empty() || burstShotsRemaining_ > 0 || cooldown_ > 1e-7 || !HasAmmo()) return false;
        if (Reloading()) {
            if (definition_.reloadMode != WeaponReloadMode::PerRound || !definition_.reloadCanInterrupt) return false;
            reloadState_ = WeaponReloadState::None;
            reloadRemaining_ = 0;
        }
        if (!infiniteAmmo_) magazine_ -= definition_.ammoPerShot;
        cooldown_ = definition_.fireInterval;
        if (definition_.fireMode == WeaponFireMode::Burst && definition_.burstCount > 1 && HasAmmo()) {
            burstShotsRemaining_ = definition_.burstCount-1;
            burstTimer_ = definition_.burstInterval;
            cooldown_ = 0;
        }
        return true;
    }
    bool StartReload() {
        if (infiniteAmmo_ || definition_.id.empty() || Reloading() || magazine_ >= definition_.magazineSize || (!InfiniteReserveAmmo() && reserve_ <= 0)) return false;
        CancelBurst();
        reloadState_ = WeaponReloadState::Starting;
        reloadRemaining_ = definition_.reloadMode == WeaponReloadMode::Magazine ? definition_.reloadTime : definition_.reloadStartTime;
        UpdateReload(0);
        return true;
    }
    void CancelBurst() {
        if (burstShotsRemaining_ > 0) cooldown_ = definition_.fireInterval;
        burstShotsRemaining_ = 0;
        burstTimer_ = 0;
    }
    // Dropping interrupts actions without refilling ammunition or clearing cadence.
    void PrepareForDrop() {
        CancelBurst();
        reloadState_=WeaponReloadState::None;
        reloadRemaining_=0;
    }
private:
    bool HasAmmo() const { return infiniteAmmo_ || magazine_ >= definition_.ammoPerShot; }
    void UpdateReload(double elapsed) {
        if (!Reloading()) return;
        reloadRemaining_ -= elapsed;
        // Every iteration inserts one round or exits a phase; zero timings are bounded by ammo.
        while (Reloading() && reloadRemaining_ <= 1e-7) {
            if (definition_.reloadMode == WeaponReloadMode::Magazine) {
                const int amount = InfiniteReserveAmmo() ? definition_.magazineSize-magazine_ : std::min(definition_.magazineSize-magazine_,reserve_);
                magazine_ += amount;
                if (!InfiniteReserveAmmo()) reserve_ -= amount;
                reloadState_ = WeaponReloadState::None;
            } else if (reloadState_ == WeaponReloadState::Finishing) {
                reloadState_ = WeaponReloadState::None;
            } else {
                if ((InfiniteReserveAmmo() || reserve_ > 0) && magazine_ < definition_.magazineSize) { ++magazine_; if (!InfiniteReserveAmmo()) --reserve_; }
                if (magazine_ == definition_.magazineSize || (!InfiniteReserveAmmo() && reserve_ == 0)) {
                    reloadState_ = WeaponReloadState::Finishing;
                    reloadRemaining_ += definition_.reloadEndTime;
                } else {
                    reloadState_ = WeaponReloadState::InsertingRound;
                    reloadRemaining_ += definition_.reloadPerRoundTime;
                }
            }
        }
        if (!Reloading()) reloadRemaining_ = 0;
    }
    WeaponDefinition definition_;
    int magazine_ = 0;
    int reserve_ = 0;
    bool infiniteAmmo_ = false;
    double cooldown_ = 0;
    double reloadRemaining_ = 0;
    WeaponReloadState reloadState_ = WeaponReloadState::None;
    int burstShotsRemaining_ = 0;
    double burstTimer_ = 0;
};

struct WeaponPoolEntry { std::string id; double weight = 1; };
struct WeaponSpawnFilter {
    std::optional<WeaponSlot> slot; // 未指定なら両枠を許可する。
    int minRarity = 1, maxRarity = 5;
    std::vector<std::string> types; // 空なら全Type。複数指定時はそのいずれか。
    bool Matches(const WeaponDefinition& weapon) const {
        return (!slot || weapon.slot == *slot) &&
            weapon.rarity >= minRarity && weapon.rarity <= maxRarity &&
            (types.empty() || std::find(types.begin(), types.end(), weapon.type) != types.end());
    }
};
struct WeaponSpawnPoint {
    std::string id;
    Vector3 position{};
    Vector3 rotation{};
    WeaponSpawnFilter filter;
    std::vector<WeaponPoolEntry> weaponPool; // 検証済み・条件で絞り込んだ抽選候補。
};
struct WeaponPickup {
    std::string spawnPointId;
    std::string weaponId;
    Vector3 position{};
    Vector3 rotation{};
    bool visible = true;
    bool pickedUp = false;
    std::optional<WeaponRuntime> savedWeapon; // Empty: reusable stage source. Value: individual dropped weapon.
    std::optional<WeaponDropMotion> dropMotion;
};
struct WeaponRandomSettings { bool useFixedSeed = false; uint32_t seed = 12345; };

class WeaponSystem {
public:
    // All definition/point validation and lottery happen once at stage initialization.
    bool Load(const std::string& definitionsPath, const std::string& levelPath,
        std::optional<WeaponRandomSettings> settingsOverride = std::nullopt, const nlohmann::json* draft = nullptr);
#if defined(_DEBUG) && defined(_M_X64) && defined(USE_IMGUI)
    bool LoadLiveDefinitions(const nlohmann::json& definitions);
#endif
    // Editor reload is transactional and does not reroll or respawn existing pickups.
    bool ReloadForEditor(const std::string& definitionsPath, const std::string& levelPath);
    const WeaponDefinition* Find(const std::string& id) const {
        for (const auto& definition : definitions_) if (definition.id == id) return &definition;
        return nullptr;
    }
    const WeaponDefinition* InitialWeapon() const { return Find(initialWeaponId_); }
    const std::vector<WeaponDefinition>& Definitions() const { return definitions_; }
    const std::vector<WeaponSpawnPoint>& Points() const { return points_; }
    const std::vector<WeaponPickup>& Pickups() const { return pickups_; }
    const WeaponDefinition* PickupDefinition(const WeaponPickup& pickup) const {
        return pickup.savedWeapon ? &pickup.savedWeapon->Definition() : Find(pickup.weaponId);
    }
    const std::string& Error() const { return error_; }
    WeaponRandomSettings Settings() const { return settings_; }
    uint32_t ActualSeed() const { return actualSeed_; }
    static constexpr float kPickupRadius = 2.2f;
    std::optional<size_t> Nearest(const Vector3& player) const {
        std::optional<size_t> nearest;
        float best = kPickupRadius*kPickupRadius;
        for (size_t i=0; i<pickups_.size(); ++i) {
            const auto& pickup = pickups_[i];
            if (!pickup.visible || pickup.pickedUp) continue;
            const auto delta = player-pickup.position;
            const float distance = delta.x*delta.x+delta.y*delta.y+delta.z*delta.z;
            if (distance <= best && (!nearest || distance < best)) { nearest = i; best = distance; }
        }
        return nearest; // ties use JSON order
    }
    void ResetPickups() {
        pickups_.resize(points_.size());
        for (auto& pickup : pickups_) { pickup.pickedUp=false; pickup.visible=true; }
        nextDropId_=0;
    }
    bool TryPickup(const Vector3& player, WeaponRuntime& weapon, const StageWorld* world=nullptr, float yaw=0,
        float releaseHeight=1.1f, std::optional<float> legacyFloor=std::nullopt);
    void UpdateDrops(float dt, const StageWorld* world);
private:
    bool LoadDocuments(const nlohmann::json& source, const nlohmann::json& level,
        std::optional<WeaponRandomSettings> settingsOverride);
    std::vector<WeaponDefinition> definitions_;
    std::vector<WeaponSpawnPoint> points_;
    std::vector<WeaponPickup> pickups_;
    std::string initialWeaponId_;
    std::string error_;
    WeaponRandomSettings settings_;
    uint32_t actualSeed_ = 0;
    uint64_t nextDropId_ = 0;
};

// Camera basis avoids world-up singularities when aiming vertically.
inline Vector3 WeaponPelletDirection(const Vector3& forward, const Vector3& right, const Vector3& up,
    float spreadDegrees, std::mt19937& random) {
    if (spreadDegrees <= 0) return forward;
    std::uniform_real_distribution<float> unit(0,1);
    const float radius = std::sqrt(unit(random))*std::tan(spreadDegrees*.01745329252f);
    const float angle = unit(random)*6.28318530718f;
    const auto direction = forward + right*(radius*std::cos(angle)) + up*(radius*std::sin(angle));
    const float length = std::sqrt(direction.x*direction.x+direction.y*direction.y+direction.z*direction.z);
    return direction*(1.0f/length);
}
