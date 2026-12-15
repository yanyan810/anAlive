#pragma once
#include "Vector3.h"
#include <nlohmann/json_fwd.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
class StageWorld;
namespace yanEngine { struct  Matrix4x4; }
namespace yanEngine { struct AABB; }

enum class WeaponFireMode {
    kSemiAuto,
    kFullAuto,
    kBurst
};

struct WeaponFireModeEntry {
    WeaponFireMode mode;
    const char* name;
};
inline constexpr auto kWeaponFireModes = std::to_array<WeaponFireModeEntry>({
    {WeaponFireMode::kSemiAuto, "SemiAuto"},
    {WeaponFireMode::kFullAuto, "FullAuto"},
    {WeaponFireMode::kBurst, "Burst"},
});

inline const char* WeaponFireModeName(WeaponFireMode mode) {
    const auto row = std::ranges::find(kWeaponFireModes, mode, &WeaponFireModeEntry::mode);
    return row == kWeaponFireModes.end() ? "Unknown" : row->name;
}

inline bool WeaponWantsFire(
    WeaponFireMode mode,
    bool trigger,
    bool held) {

    return mode == WeaponFireMode::kFullAuto
        ? held
        : trigger;
}

enum class WeaponReloadMode { kMagazine, kPerRound };
enum class WeaponReloadState { kNone, kStarting, kInsertingRound, kFinishing };
inline const char* WeaponReloadModeName(WeaponReloadMode mode) {
    return mode == WeaponReloadMode::kMagazine ? "Magazine" : "PerRound";
}
inline const char* WeaponReloadStateName(WeaponReloadState state) {
    static constexpr std::array kStateNames{"None", "Starting", "InsertingRound", "Finishing"};
    static_assert(kStateNames.size() == static_cast<size_t>(WeaponReloadState::kFinishing) + 1);
    const auto index = static_cast<size_t>(state);
    return index < kStateNames.size() ? kStateNames[index] : kStateNames.front();
}

enum class WeaponSlot { kMain, kSub };
inline const char* WeaponSlotName(WeaponSlot slot) {
    return slot == WeaponSlot::kMain ? "Main" : "Sub";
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
    yanEngine::Vector3 position{};
    yanEngine::Vector3 direction{0, 0, 1};
    float sizeMultiplier = 1;
    float duration = .04f;
    float lightMultiplier = 1;
};

struct WeaponCasingSettings {
    static constexpr int32_t kCapacity = 64;
    bool enabled = false;
    bool shotgunShell = false;
    yanEngine::Vector3 position{};
    yanEngine::Vector3 direction{1, .6f, 0};
    float speed = 2.5f;
    float spinDegreesPerSecond = 720;
    float delay = .025f;
    float gravityMultiplier = 1;
    float lifetime = 2;
    int32_t maxActive = 24;
};

struct WeaponShotEffects {
    static constexpr float kMinModelScale = .001f;
    static constexpr float kMaxModelScale = 10;

    // Muzzle and casing attachments use the imported model's local coordinates.
    yanEngine::Vector3 modelRotationDegrees{};
    // First-person model origin in camera space before ADS and recoil.
    yanEngine::Vector3 viewOffset{.135f, -.102f, .42f};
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
    yanEngine::Vector3 coreColor{1.0f, .94f, .76f};
    yanEngine::Vector3 glowColor{1.0f, .28f, .065f};
};

struct WeaponCrosshairKickSettings {
    float gapPerShotPixels = 8.0f;
    float maxExtraGapPixels = 28.0f;
    float recoveryHalfLifeSeconds = 0.12f;
    float accumulationMultiplier = 1.0f;
};

struct WeaponGroundModelSettings {
    yanEngine::Vector3 positionOffset{};
    yanEngine::Vector3 rotationDegrees{0, 0, 90};
    yanEngine::Vector3 scale{.5f, .5f, .5f};
    float contactOffset = .001f;
    std::optional<yanEngine::Vector3> collisionSize; // Full extents of the weapon in its resting pose.
};

struct WeaponDropSettings {
    yanEngine::Vector3 initialVelocity{.85f, .65f, 1.25f}; // Player-local right, up, forward (m/s).
    yanEngine::Vector3 initialAngularVelocity{25, 55, 145}; // Degrees/s around the pickup axes.
    float gravityMultiplier = 1;
    float restitution = .18f;
    float friction = 7;
    float angularDamping = 8;
    float sleepLinearSpeed = .09f;
    float sleepAngularSpeed = 8;
};

struct WeaponReloadTransform {
    yanEngine::Vector3 position{}, rotationDegrees{};
};

enum class WeaponReloadInterpolation { kLinear, kSmooth };
enum class WeaponReloadKeyBoundary { kNone, kLoopStart, kLoopEnd };

struct WeaponReloadPlayback {
    float progress=0;
    WeaponReloadState state=WeaponReloadState::kNone;
    float phaseProgress=0;
};

struct WeaponReloadKey {
    float time=0; // Fraction of the authored timeline.
    WeaponReloadTransform weapon, part;
    float leftHandBlend=0;
    bool partVisible=true;
    WeaponReloadInterpolation interpolation=WeaponReloadInterpolation::kSmooth;
    std::string label;
    yanEngine::Vector3 leftHandOffset{}; // Additional offset in moving-part space.
    float leftFingerCurlOffset=0;
    WeaponReloadKeyBoundary boundary=WeaponReloadKeyBoundary::kNone;
};

struct WeaponArmFitting {
    static constexpr float kMinArmScale=.65f, kMaxArmScale=1.35f;
    WeaponReloadTransform rightGrip, leftSupport, leftReload;
    yanEngine::Vector3 rightElbow{1,-1,0}, leftElbow{-1,-1,0}; // Camera-space pole directions.
    yanEngine::Vector3 rightShoulderOffset{}, leftShoulderOffset{}; // Offsets from the player profile in view-space meters.
    float armScale=1;
    yanEngine::Vector3 rightWristCorrectionDegrees{}, leftWristCorrectionDegrees{};
    yanEngine::Vector3 leftTransitionClearance{}; // View-space meters at the midpoint of the hand transfer.
    float rightFingerGrip=.72f, leftSupportFingerGrip=.55f, leftReloadFingerGrip=.78f;
};

struct WeaponArmProfile {
    std::string id, displayName, fittingKey, path;
    bool hasFingers=false;
};

struct WeaponReloadMotion : WeaponArmFitting {
    // Scale at which the local wrist offsets were authored (legacy: current scale).
    float gripReferenceScale=0;
    // The inherited values are the original fitting and remain readable in older weapon definitions.
    std::map<std::string,WeaponArmFitting,std::less<>> armProfiles;
    std::string movingMeshPrefix;
    yanEngine::Vector3 partPivot{}; // Model-space origin for the moving part and reload hand target.
    std::vector<WeaponReloadKey> keys;

    const WeaponArmFitting& FittingFor(const std::string_view& key) const {
        const auto entry=armProfiles.find(key);
        return entry!=armProfiles.end() ? entry->second : *this;
    }
};

struct WeaponDefinition {
    std::string id;
    std::string displayName;
    // Typeは種類、Slotは装備分類。レアリティと抽選重みも性能から独立させる。
    std::string type = "Unknown";
    WeaponSlot slot = WeaponSlot::kMain;
    int32_t rarity = 1;
    double spawnWeight = 1;

    WeaponFireMode fireMode = WeaponFireMode::kSemiAuto;
    int32_t burstCount = 3;
    float burstInterval = .07f;
    int32_t ammoPerShot = 1;

    float damage = 0;
    float fireInterval = 0;
    float range = 0;
    float bulletSpeed = 120.0f;
    float bulletLifeTime = 3.0f;

    int32_t magazineSize = 0;
    int32_t reserveAmmo = 0;
    int32_t maxReserveAmmo = 0;
    bool infiniteReserveAmmo = false; // Magazine consumption and reload timing remain finite.

    float reloadTime = 0;
    WeaponReloadMode reloadMode = WeaponReloadMode::kMagazine;
    float reloadStartTime = .25f;
    float reloadPerRoundTime = .55f;
    float reloadEndTime = .30f;
    bool reloadCanInterrupt = true;
    std::optional<WeaponReloadMotion> reloadMotion;

    int32_t pelletCount = 1;

    // 通常射撃とADS射撃の拡散半角（度）
    float hipSpreadDegrees = 0.0f;
    float adsSpreadDegrees = 0.0f;
    WeaponCrosshairKickSettings crosshairKick;

    // ADS
    float adsFovDegrees = 60.0f;
    float adsTransitionTime = 0.15f;
    float adsSensitivityMultiplier = 1.0f;

    yanEngine::Vector3 pickupScale{ .3f, .15f, .15f };
    yanEngine::Vector3 pickupColor{ 1, 1, 1 };
    WeaponGroundModelSettings groundModel;
    WeaponDropSettings drop;
    std::optional<WeaponShotEffects> shotEffects;
    std::optional<WeaponTracerSettings> tracer;
};

std::string ValidateWeaponGroundSettings(const WeaponDefinition& definition);
std::string ValidateWeaponReloadMotion(const WeaponDefinition& definition);
nlohmann::json EncodeWeaponReloadMotion(const WeaponReloadMotion& motion);

// The placement anchor and authored yaw are independent of the rendered model origin.
struct WeaponGroundPose {
    yanEngine::Vector3 position{};
    yanEngine::Vector3 rotation{};
    yanEngine::Vector3 normal{0, 1, 0};
};

WeaponGroundPose PlaceWeaponOnGround(const yanEngine::Vector3& position, const yanEngine::Vector3& rotation,
    const StageWorld& world, float fallbackFloor);
yanEngine::Matrix4x4 WeaponGroundModelWorld(const yanEngine::AABB& bounds, const WeaponGroundModelSettings& settings,
    const WeaponGroundPose& pose);

struct WeaponDropMotion {
    yanEngine::Vector3 position{}; // Collision and pickup center.
    yanEngine::Vector3 rotation{};
    yanEngine::Vector3 velocity{}, angularVelocity{};
    yanEngine::Vector3 supportNormal{0, 1, 0};
    yanEngine::Vector3 recoveryGround{};
    float radius = 0, halfHeight = 0;
    std::optional<float> legacyFloor;
    double pendingTime = 0;
    bool active = false;

    static std::optional<WeaponDropMotion> Start(const WeaponDefinition& definition, const yanEngine::Vector3& player,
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
            definition.fireMode < WeaponFireMode::kSemiAuto || definition.fireMode > WeaponFireMode::kBurst ||
            definition.reloadMode < WeaponReloadMode::kMagazine || definition.reloadMode > WeaponReloadMode::kPerRound)
            return false;
        definition_ = definition;
        ResetAmmo();
        cooldown_ = 0;
        CancelReload();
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
            CancelReload();
        }
    }
    int32_t Magazine() const { return magazine_; }
    int32_t Reserve() const { return reserve_; }
    void ResetAmmo() {
        magazine_ = definition_.magazineSize;
        reserve_ = std::min(definition_.reserveAmmo, definition_.maxReserveAmmo);
    }
    bool InfiniteReserveAmmo() const { return definition_.infiniteReserveAmmo; }
    bool Reloading() const { return reloadState_ != WeaponReloadState::kNone; }
    WeaponReloadState ReloadState() const { return reloadState_; }
    int32_t BurstRemaining() const { return burstShotsRemaining_; }
    double BurstTimer() const { return burstTimer_; }
    double ReloadRemaining() const { return reloadRemaining_; }
    float ReloadMotionProgress() const {
        if (!Reloading() || reloadDuration_ <= 0) return 0;
        const double remaining=definition_.reloadMode==WeaponReloadMode::kMagazine ? reloadRemaining_ :
            reloadRemaining_+(reloadState_==WeaponReloadState::kFinishing ? 0 :
                static_cast<double>(std::max(0,ReloadRounds()-1))*definition_.reloadPerRoundTime+definition_.reloadEndTime);
        return static_cast<float>(std::clamp(1-remaining/reloadDuration_,0.0,1.0));
    }
    WeaponReloadPlayback ReloadPlayback() const {
        const float progress=ReloadMotionProgress();
        if (!Reloading() || definition_.reloadMode==WeaponReloadMode::kMagazine) return {progress};
        const float duration=reloadState_==WeaponReloadState::kStarting ? definition_.reloadStartTime :
            reloadState_==WeaponReloadState::kInsertingRound ? definition_.reloadPerRoundTime : definition_.reloadEndTime;
        const float phaseProgress=duration>0 ?
            static_cast<float>(std::clamp(1-reloadRemaining_/duration,0.0,1.0)) : 1;
        return {progress,reloadState_,phaseProgress};
    }
    double Cooldown() const { return cooldown_; }
    // Returns completed burst shots. Caller must produce one set of pellets per shot.
    int32_t Update(float dt, WeaponShotTimes* times = nullptr) {
        const double elapsed = std::isfinite(dt) ? std::max(0.0,static_cast<double>(dt)) : 0;
        cooldown_ = std::max(0.0,cooldown_-elapsed);
        UpdateReload(elapsed);
        int32_t shots = 0;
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
    int32_t Step(float dt, bool trigger, bool held, bool reloadRequested, WeaponShotTimes* times = nullptr) {
        if (times) times->count = 0;
        int32_t shots = Update(dt, times);
        if (reloadRequested) StartReload();
        if (WeaponWantsFire(definition_.fireMode,trigger,held) && TryFire()) {
            ++shots;
            const float frameEnd = std::isfinite(dt) ? std::max(0.0f, dt) : 0.0f;
            if (times) times->Add(frameEnd);
            const int32_t extra = Update(0); // permits burstInterval=0 without delaying the extra shots
            if (times) for (int32_t i = 0; i < extra; ++i) times->Add(frameEnd);
            shots += extra;
        }
        return shots;
    }
    bool TryFire() {
        if (definition_.id.empty() || burstShotsRemaining_ > 0 || cooldown_ > 1e-7 || !HasAmmo()) return false;
        if (Reloading()) {
            if (definition_.reloadMode != WeaponReloadMode::kPerRound || !definition_.reloadCanInterrupt) return false;
            CancelReload();
        }
        if (!infiniteAmmo_) magazine_ -= definition_.ammoPerShot;
        cooldown_ = definition_.fireInterval;
        if (definition_.fireMode == WeaponFireMode::kBurst && definition_.burstCount > 1 && HasAmmo()) {
            burstShotsRemaining_ = definition_.burstCount-1;
            burstTimer_ = definition_.burstInterval;
            cooldown_ = 0;
        }
        return true;
    }
    bool StartReload() {
        if (infiniteAmmo_ || definition_.id.empty() || Reloading() || magazine_ >= definition_.magazineSize || (!InfiniteReserveAmmo() && reserve_ <= 0)) return false;
        CancelBurst();
        reloadState_ = WeaponReloadState::kStarting;
        reloadRemaining_ = definition_.reloadMode == WeaponReloadMode::kMagazine ? definition_.reloadTime : definition_.reloadStartTime;
        reloadDuration_ = definition_.reloadMode == WeaponReloadMode::kMagazine ? reloadRemaining_ :
            reloadRemaining_+static_cast<double>(ReloadRounds()-1)*definition_.reloadPerRoundTime+definition_.reloadEndTime;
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
        CancelReload();
    }
    void CancelReload() {
        reloadState_=WeaponReloadState::kNone;
        reloadRemaining_=reloadDuration_=0;
    }
    void ApplyReloadSettings(const WeaponDefinition& saved) {
        if (saved.id!=definition_.id) return;
        if (saved.reloadMode!=definition_.reloadMode || saved.reloadTime!=definition_.reloadTime ||
            saved.reloadStartTime!=definition_.reloadStartTime || saved.reloadPerRoundTime!=definition_.reloadPerRoundTime ||
            saved.reloadEndTime!=definition_.reloadEndTime) CancelReload();
        definition_.reloadMode=saved.reloadMode;
        definition_.reloadTime=saved.reloadTime;
        definition_.reloadStartTime=saved.reloadStartTime;
        definition_.reloadPerRoundTime=saved.reloadPerRoundTime;
        definition_.reloadEndTime=saved.reloadEndTime;
        definition_.reloadCanInterrupt=saved.reloadCanInterrupt;
        definition_.reloadMotion=definition_.shotEffects ? saved.reloadMotion : std::nullopt;
    }
private:
    int32_t ReloadRounds() const {
        const int32_t missing=definition_.magazineSize-magazine_;
        return InfiniteReserveAmmo() ? missing : std::min(missing,reserve_);
    }
    bool HasAmmo() const { return infiniteAmmo_ || magazine_ >= definition_.ammoPerShot; }
    void UpdateReload(double elapsed) {
        if (!Reloading()) return;
        reloadRemaining_ -= elapsed;
        // Every iteration inserts one round or exits a phase; zero timings are bounded by ammo.
        while (Reloading() && reloadRemaining_ <= 1e-7) {
            if (definition_.reloadMode == WeaponReloadMode::kMagazine) {
                const int32_t amount = InfiniteReserveAmmo() ? definition_.magazineSize-magazine_ : std::min(definition_.magazineSize-magazine_,reserve_);
                magazine_ += amount;
                if (!InfiniteReserveAmmo()) reserve_ -= amount;
                reloadState_ = WeaponReloadState::kNone;
            } else if (reloadState_ == WeaponReloadState::kFinishing) {
                reloadState_ = WeaponReloadState::kNone;
            } else {
                if ((InfiniteReserveAmmo() || reserve_ > 0) && magazine_ < definition_.magazineSize) { ++magazine_; if (!InfiniteReserveAmmo()) --reserve_; }
                if (magazine_ == definition_.magazineSize || (!InfiniteReserveAmmo() && reserve_ == 0)) {
                    reloadState_ = WeaponReloadState::kFinishing;
                    reloadRemaining_ += definition_.reloadEndTime;
                } else {
                    reloadState_ = WeaponReloadState::kInsertingRound;
                    reloadRemaining_ += definition_.reloadPerRoundTime;
                }
            }
        }
        if (!Reloading()) CancelReload();
    }
    WeaponDefinition definition_;
    int32_t magazine_ = 0;
    int32_t reserve_ = 0;
    bool infiniteAmmo_ = false;
    double cooldown_ = 0;
    double reloadRemaining_ = 0;
    double reloadDuration_ = 0;
    WeaponReloadState reloadState_ = WeaponReloadState::kNone;
    int32_t burstShotsRemaining_ = 0;
    double burstTimer_ = 0;
};

struct WeaponPoolEntry { std::string id; double weight = 1; };
struct WeaponSpawnFilter {
    std::optional<WeaponSlot> slot; // 未指定なら両枠を許可する。
    int32_t minRarity = 1, maxRarity = 5;
    std::vector<std::string> types; // 空なら全Type。複数指定時はそのいずれか。
    bool Matches(const WeaponDefinition& weapon) const {
        return (!slot || weapon.slot == *slot) &&
            weapon.rarity >= minRarity && weapon.rarity <= maxRarity &&
            (types.empty() || std::find(types.begin(), types.end(), weapon.type) != types.end());
    }
};
struct WeaponSpawnPoint {
    std::string id;
    yanEngine::Vector3 position{};
    yanEngine::Vector3 rotation{};
    WeaponSpawnFilter filter;
    std::vector<WeaponPoolEntry> weaponPool; // 検証済み・条件で絞り込んだ抽選候補。
};
struct WeaponPickup {
    std::string spawnPointId;
    std::string weaponId;
    yanEngine::Vector3 position{};
    yanEngine::Vector3 rotation{};
    bool visible = true;
    bool pickedUp = false;
    std::optional<WeaponRuntime> savedWeapon; // Empty: one-time stage placement. Value: individual dropped weapon.
    std::optional<WeaponDropMotion> dropMotion;
};
struct WeaponRandomSettings { bool useFixedSeed = false; uint32_t seed = 12345; };

class WeaponSystem {
public:
    // All definition/point validation and lottery happen once at stage initialization.
    bool Load(const std::string& definitionsPath, const std::string& levelPath,
        const std::optional<WeaponRandomSettings>& settingsOverride = std::nullopt, const nlohmann::json* draft = nullptr);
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
    const std::string& ArmProfileId() const { return armProfileId_; }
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
    std::optional<size_t> Nearest(const yanEngine::Vector3& player) const {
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
    bool TryPickup(const yanEngine::Vector3& player, WeaponRuntime& weapon, const StageWorld* world=nullptr, float yaw=0,
        float releaseHeight=1.1f, std::optional<float> legacyFloor=std::nullopt);
    bool TryPickupAt(size_t index, const yanEngine::Vector3& player, WeaponRuntime& weapon, const StageWorld* world=nullptr,
        float yaw=0, float releaseHeight=1.1f, std::optional<float> legacyFloor=std::nullopt);
    void UpdateDrops(float dt, const StageWorld* world);
private:
    bool LoadDocuments(const nlohmann::json& source, const nlohmann::json& level,
        const std::optional<WeaponRandomSettings>& settingsOverride);
    std::vector<WeaponDefinition> definitions_;
    std::vector<WeaponSpawnPoint> points_;
    std::vector<WeaponPickup> pickups_;
    std::string initialWeaponId_;
    std::string armProfileId_;
    std::string error_;
    WeaponRandomSettings settings_;
    uint32_t actualSeed_ = 0;
    uint64_t nextDropId_ = 0;
};

// Camera basis avoids world-up singularities when aiming vertically.
inline yanEngine::Vector3 WeaponPelletDirection(const yanEngine::Vector3& forward, const yanEngine::Vector3& right, const yanEngine::Vector3& up,
    float spreadDegrees, std::mt19937& random) {
    if (spreadDegrees <= 0) return forward;
    std::uniform_real_distribution<float> unit(0,1);
    const float radius = std::sqrt(unit(random))*std::tan(spreadDegrees*.01745329252f);
    const float angle = unit(random)*6.28318530718f;
    const auto direction = forward + right*(radius*std::cos(angle)) + up*(radius*std::sin(angle));
    const float length = std::sqrt(direction.x*direction.x+direction.y*direction.y+direction.z*direction.z);
    return direction*(1.0f/length);
}
