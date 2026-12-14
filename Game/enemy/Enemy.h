#pragma once
#include <string_view>
#include <cstdint>
#include "Object3d.h"
#include "EnemyParts.h"
#include "EnemyProceduralAnimation.h"
#include "EnemyAI.h"
#include "EnemyDefinition.h"
#include "EnemyExplosion.h"
#include "DetachedEnemyPart.h"
#include <limits>
#include <random>

struct EnemyRenderAsset {
    std::shared_ptr<const EnemyAsset> source;
    std::vector<std::unique_ptr<yanEngine::Model>> ownedModels;
    std::vector<yanEngine::Model*> models;
    std::vector<std::vector<yanEngine::Model*>> chunks;
};
struct EnemyPartVisual {
    EnemyPartType type = EnemyPartType::None;
    std::unique_ptr<yanEngine::Object3d> object;
    bool visible = true;
};

struct DetachedEnemyPart {
    std::unique_ptr<yanEngine::Object3d> object;
    DetachedPartMotion motion;
    uint64_t spawnOrder = 0;
};

enum class FragmentMode { Chunk, Face };
struct FaceShard {
    std::array<yanEngine::Vector3,3> vertices{}; // world-oriented offsets from triangle centroid
    DetachedPartMotion motion;
    uint64_t spawnOrder = 0;
};
using DetachedEnemyFragment = DetachedEnemyPart; // Same object ownership and physics.

// Uses only the Boss model resource; no legacy AI, attacks or animation playback.
class Enemy {
public:
    // Call on the main thread after ModelManager/TextureManager initialization.
    static void PreloadAssets();
    static void ReleasePreloadedAssets();
    ~Enemy();
    void Initialize(yanEngine::Object3dCommon* common, yanEngine::DirectXCommon* dx, yanEngine::Camera* camera, bool useSplitAssets = false);
    void PrepareForPool(yanEngine::Object3dCommon* common,yanEngine::DirectXCommon* dx,yanEngine::Camera* camera,const EnemyDefinition& definition,
        const std::shared_ptr<const EnemyRenderAsset>& renderAsset={});
    // Owns instance constants only; meshes are shared through the existing asset cache.
    // This object is never registered in EnemyPool or advanced through Enemy::Update.
    void PreparePlacementPreview(yanEngine::Object3dCommon* common,yanEngine::DirectXCommon* dx,yanEngine::Camera* camera,const EnemyDefinition& definition) {
        placementPreview_=true; PrepareForPool(common,dx,camera,definition); SetAIPaused(true);
    }
    void HighlightPlacement(bool selected) {
        const auto apply=[&](yanEngine::Object3d* object) { if (object) { object->SetEnableOutline(selected); object->SetOutlineColor({1,.8f,.05f,1}); object->SetOutlineThickness(.025f); } };
        apply(&object_); apply(fallbackVisual_.get());
        for (auto& visual:visuals_) apply(visual.object.get());
    }
    // Definition-specific slots retain their prepared GPU resources for their lifetime.
    void ResetForSpawn(uint64_t spawnId,const std::string& trigger,const yanEngine::Vector3& position,const yanEngine::Vector3& rotation);
    void RetireFromPool();
    bool CanReturnToPool() const { return IsDead() && detachedParts_.empty() && faceShards_.empty() && explosionTime_<=0; }
    using RaycastHit = EnemyPartHit;
    bool Raycast(const yanEngine::Vector3& origin, const yanEngine::Vector3& direction, float maxDistance, RaycastHit& hit) const;
    bool RaycastBullet(const yanEngine::Vector3& origin,const yanEngine::Vector3& direction,float maxDistance,RaycastHit& hit) const;
    void ShowHitFeedback(EnemyPartType part);
    void ShowHitFeedback(size_t part);
    const std::string& PartName(size_t index) const { static const std::string none="None"; return index<parts_.size()?parts_[index].name:none; }
    float ApplyDamage(size_t part,float damage,const yanEngine::Vector3& shotDirection);
    EnemyBulletHitResult ApplyBulletDamage(size_t part,float damage,const yanEngine::Vector3& direction);
    float ApplyDamage(EnemyPartType part, float damage, const yanEngine::Vector3& shotDirection);
    EnemyBulletHitResult ApplyBulletDamage(EnemyPartType part, float damage, const yanEngine::Vector3& direction);
    void ApplyExplosionDamage(const EnemyExplosion& explosion);
    struct AreaDamage { yanEngine::Vector3 center; float radius, local, shared; };
    struct PartDamage { size_t index=kNoEnemyPart; float local=0, shared=0; };
    void ApplyThrowableBlast(const AreaDamage& blast,const EnemyPartDamageMultipliers& blastMultipliers,
        const PartDamage& direct,const EnemyPartDamageMultipliers& directMultipliers);
    void ApplyCorrosionDamage(float legLocal,float legShared,float fallback,const EnemyPartDamageMultipliers& multipliers);
    void Die(const yanEngine::Vector3& direction = {0,1,0});
    void BreakForImpact(const yanEngine::Vector3& direction, float launchPower, float groundHeight);
    void DrawPartDebug(const yanEngine::Matrix4x4& viewProjection, const yanEngine::Vector2& screenMin, const yanEngine::Vector2& screenMax, bool forceParts=false, bool forceMovement=false, bool rangeOnly=false) const;
    void DrawImGui();
    const EnemyDefinition& Definition() const { return definition_; }
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    yanEngine::Vector3 HeadCenterForDebug() const {
        for (size_t i=0;i<parts_.size();++i) if (parts_[i].role==EnemyPartRole::Head && !parts_[i].Destroyed())
            return EnemyPartTransformPoint((parts_[i].bounds.min+parts_[i].bounds.max)*.5f,PartWorldMatrix(i));
        return position_;
    }
    struct DebugDetached { yanEngine::Model* model=nullptr; DetachedPartMotion motion; uint64_t order=0; };
    struct DebugState {
        EnemyDefinition definition;
        EnemyAI ai;
        std::optional<EnemyNavigation> attractionNavigation;
        EnemyProceduralAnimation animation;
        EnemyKnockdown knockdown;
        bool specialGuard=false;
        float specialLift=0,specialMotion=0,specialTint=0,specialScale=1;
        EnemyParts parts;
        yanEngine::Vector3 position{},rotation{},scale{};
        uint64_t spawnId=0,nextOrder=0;
        std::string trigger;
        unsigned long long attacks=0;
        float damage=0,flash=0;
        float explosionTime=0;
        bool exploded=false,splitVisuals=false,hasHitBox=false;
        float blastHitTime=0, lastBlastDamage=0;
        yanEngine::Vector3 explosionCenter{};
        std::mt19937 random;
        std::vector<yanEngine::Model*> models;
        std::shared_ptr<const EnemyRenderAsset> asset;
        std::vector<bool> visible;
        std::vector<yanEngine::Transform> visualTransforms; // Diagnostics; restored from animation + bind pose.
        std::vector<DebugDetached> detached;
        std::vector<FaceShard> faces;
        FragmentMode breakMode=FragmentMode::Face;
        DetachedPartSettings detachedSettings;
        int maxFaces=256,facesPerBreak=64;
        float faceLifetime=5,spread=1.5f,outward=1.5f;
    };
    DebugState CaptureDebug() const;
    void RestoreDebug(const DebugState& state);
#if defined(_DEBUG) && defined(_M_X64) && defined(USE_IMGUI)
    struct LiveCheckpoint {
        struct Part { std::string name; float hp, flash; bool detached, visible; };
        struct HpGroup { std::string id; float hp; };
        std::string definitionId;
        uint64_t spawnId, nextOrder;
        yanEngine::Vector3 position, rotation, explosionCenter;
        EnemyAI ai;
        EnemyProceduralAnimation animation;
        EnemyKnockdown knockdown;
        std::vector<Part> parts;
        std::vector<HpGroup> groups;
        std::vector<FaceShard> faces;
        std::mt19937 random;
        unsigned long long attacks;
        float damage, flash, explosionTime, blastHitTime, lastBlastDamage;
        bool dead, exploded;
    };
    std::optional<LiveCheckpoint> CaptureLiveCheckpoint() const;
    bool CanRestoreLiveCheckpoint(const LiveCheckpoint& state) const;
    void RestoreLiveCheckpoint(LiveCheckpoint&& state) noexcept;
    std::pair<float, float> LiveHealth() const noexcept;
#endif
#endif
    float Update(float dt, const yanEngine::Vector3& playerPosition,const StageWorld* world=nullptr,float playerEyeHeight=1.65f,
        int32_t navigationBudget=std::numeric_limits<int32_t>::max(),float speedMultiplier=1.0f,
        const std::optional<yanEngine::Vector3>& attraction=std::nullopt);
    bool IsAttracted() const { return attractionNavigation_.has_value(); }
    const EnemyAI& AI() const { return ai_; }
    const EnemySenses& Senses() const { return ai_.settings.senses; }
    bool ConfigureSenses(const EnemySenses& senses) {
        if (!senses.IsValid()) return false;
        ai_.settings.senses = senses;
        return true;
    }
    void SetAIPaused(bool paused) { ai_.paused=paused; ai_.attacksThisUpdate=0; }
    bool HearSound(const yanEngine::Vector3& source) {
        return !IsDead() && ai_.HearSound(position_,source,HearingCapability());
    }
    // Future ear destruction can supply a part-derived factor at this single boundary.
    float HearingCapability() const;
    bool SpecialPartAlive(std::string_view name) const;
    bool SpecialRemovePart(std::string_view name);
    bool SpecialRestorePart(std::string_view name);
    yanEngine::Vector3 SpecialPartCenter(std::string_view name) const;
    float SpecialRemainingHp() const;
    float SpecialVisionMultiplier() const;
    void SpecialPresentation(bool guard,float lift,float motion=0,float tint=0,float scale=1) {
        specialGuard_=guard; specialLift_=lift; specialMotion_=motion;
        specialTint_=tint; specialScale_=scale;
    }
    bool TryKnockdown(float impact,const yanEngine::Vector3& direction,uint32_t chainDepth=0);
    bool TryChainKnockdown(Enemy& target,const yanEngine::Vector3& direction);
    bool IsKnockedDown() const { return !IsDead() && knockdown_.Active(); }
    float ContactKnockdownImpact() const { return definition_.knockdown.contactImpact; }
    float MoveSpeedMultiplier() const;
    float AttackDamageMultiplier() const;
    void PursuePlayer(const yanEngine::Vector3& target) { if (!IsDead()) ai_.OrderPursuit(target); }
    void ResetAI() {
        const auto settings=ai_.settings; ai_={}; ai_.settings=settings;
        ai_.random=static_cast<uint32_t>(spawnId_)^0x9e3779b9u;
        attractionNavigation_.reset();
        knockdown_={};
    }
    void UpdateVisuals(float dt); // Includes fragment lifetime/physics, but no AI or attacks.
    const yanEngine::Vector3& GetPosition() const { return position_; }
    const yanEngine::Vector3& GetRotation() const { return rotation_; }
    void SetPosition(const yanEngine::Vector3& position) { position_ = position; }
    void SetRotation(const yanEngine::Vector3& rotation) { rotation_ = rotation; }
    uint64_t GetSpawnId() const { return spawnId_; }
    const std::string& GetId() const { return id_; }
    const std::string& GetSpawnTriggerId() const { return spawnTriggerId_; }
    uint32_t PendingAttackCount() const { return ai_.attacksThisUpdate; }
    void ConfirmAttack(float actualDamage) { attackCount_ += ai_.attacksThisUpdate; lastAttackDamage_ = actualDamage; attackFlash_ = .35f; }
    bool IsDead() const { return exploded_ || EnemyPartsDead(parts_); }
    EnemyState GetState() const { return IsDead() ? EnemyState::Dead : ai_.state; }
    void Draw(bool showMarker=true,float cameraClearance=0);
    void DrawDirectionalShadow(yanEngine::DirectionalShadowMap& shadow);
    void SetSceneLight(const yanEngine::Object3dLight* light) { sceneLight_ = light; }
    void DrawExplosion();
    void SetPartVisible(EnemyPartType type, bool visible);
    void SetPartVisible(size_t index,bool visible) { if (index<visuals_.size()) visuals_[index].visible=visible; }
private:
    void BreakLivingPart(size_t index,const yanEngine::Vector3& shotDirection);
    void ApplyPartHits(const std::vector<PartDamage>& hits,const yanEngine::Vector3& direction,bool blast);
    const yanEngine::Matrix4x4* HittablePartWorld(size_t index) const;
    bool RaycastParts(const yanEngine::Vector3& origin,const yanEngine::Vector3& direction,float maxDistance,RaycastHit& hit,bool bullet) const;
    void ApplyDefinition(const EnemyDefinition& definition,const std::shared_ptr<const EnemyRenderAsset>& renderAsset={});
    void SetSpawnIdentity(uint64_t id, const std::string& trigger) {
        spawnId_ = id;
        id_ = "Enemy_" + std::string(id < 10 ? 2 : id < 100 ? 1 : 0, '0') + std::to_string(id);
        spawnTriggerId_ = trigger;
    }
    bool placementPreview_=false;
    const yanEngine::Object3dLight* sceneLight_ = nullptr;
    void ApplySceneLight(yanEngine::Object3d& object);
    EnemyDefinition spawnDefinition_;
    EnemyParts spawnParts_;
    EnemyAI spawnAI_;
    std::vector<yanEngine::Model*> spawnModels_;
    void DetachPart(size_t index,const yanEngine::Vector3& direction,bool forceFaces=false);
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    std::string dimensionFileStatus_;
#endif
    void PrepareExplosionVisual();
    void PrepareFaceBatch();
    static std::shared_ptr<const EnemyRenderAsset> PrepareAssetModels(const std::shared_ptr<const EnemyAsset>& asset);
    static std::shared_ptr<const EnemyRenderAsset> BuildAssetModels(const std::shared_ptr<const EnemyAsset>& asset);
    friend class EnemyPool;
    inline static std::map<std::string,std::shared_ptr<const EnemyRenderAsset>> assetModels_;
    std::shared_ptr<const EnemyRenderAsset> asset_;
    size_t FindLegacyPart(EnemyPartType type) const {
        if (type==EnemyPartType::None) return kNoEnemyPart;
        for (size_t i=0;i<parts_.size();++i) if (parts_[i].type==type) return i;
        return kNoEnemyPart;
    }
    yanEngine::Vector3 ExplosionCenter() const;
    const yanEngine::Matrix4x4& PartWorldMatrix(size_t index) const;
    void ConfigureLegacyPartCollision();
    void RebuildTypeMarker();
    uint64_t spawnId_ = 0;
    std::string id_;
    std::string spawnTriggerId_;
    EnemyDefinition definition_{};
    EnemyAI ai_{};
    std::optional<EnemyNavigation> attractionNavigation_;
    EnemyProceduralAnimation animation_{};
    EnemyKnockdown knockdown_{};
    unsigned long long attackCount_ = 0;
    float lastAttackDamage_ = 0;
    float attackFlash_ = 0;
    yanEngine::Object3d object_;
    std::unique_ptr<yanEngine::Object3d> fallbackVisual_; // Whole-model drawing, independent of collision object_.
    yanEngine::ModelCommon explosionModelCommon_;
    std::unique_ptr<yanEngine::Model> explosionModel_;
    std::unique_ptr<yanEngine::Object3d> explosionVisual_;
    float explosionTime_ = 0;
    bool exploded_=false;
    float blastHitTime_ = 0, lastBlastDamage_ = 0;
    yanEngine::Vector3 explosionCenter_{};
    static constexpr float kExplosionDuration = .7f;
    std::unique_ptr<yanEngine::Object3d> typeMarker_; // Visual only: never included in EnemyParts or fragments.
    FragmentMode breakMode_ = FragmentMode::Face;
    // Immutable between startup preload and shutdown; shared by every enemy.
    inline static bool assetsPreloaded_ = false;
    inline static bool splitAssetsAvailable_ = false;
    inline static std::array<std::vector<std::array<yanEngine::Vector3,3>>,6> faceData_{};
    inline static std::array<std::shared_ptr<const EnemyPartGeometry>,6> legacyPartGeometry_{};
    std::vector<FaceShard> faceShards_;
    yanEngine::ModelCommon faceModelCommon_;
    std::unique_ptr<yanEngine::Model> faceModel_;
    std::unique_ptr<yanEngine::Object3d> faceBatch_;
    inline static int maxActiveFaces_ = 256;
    int maxFacesPerBreak_ = 64;
    float faceLifetime_ = 5.0f;
    static constexpr size_t kFaceCapacity = 1024;
    void TrimFacePool(size_t reserve);
    bool SpawnFaces(size_t part, const yanEngine::Vector3& direction,bool deathBurst=false);
    void DrawFaces(float cameraClearance=0);
    yanEngine::Object3dCommon* common_ = nullptr;
    yanEngine::DirectXCommon* dx_ = nullptr;
    yanEngine::Camera* camera_ = nullptr;
    inline static std::array<std::vector<std::string>, 6> fragmentFiles_{};
    float spreadPower_ = 1.5f;
    float outwardPower_ = 1.5f;
    static constexpr size_t kMaxFragments = 128;
    inline static std::vector<Enemy*> fragmentOwners_{};
    inline static uint64_t nextSpawnOrder_ = 0;
    static void MakeFragmentRoom();
    std::vector<DetachedEnemyPart> detachedParts_;
    DetachedPartSettings detachedSettings_{};
    std::mt19937 random_{std::random_device{}()};
    std::vector<EnemyPartVisual> visuals_;
    bool splitVisuals_ = false;
    EnemyParts parts_{};
    bool specialGuard_=false;
    float specialLift_=0,specialMotion_=0,specialTint_=0,specialScale_=1;
    bool showPartColliders_ = false;
    bool showMovementCollider_ = false;
    bool showHearingRange_ = false;
    bool showExplosionRange_ = true;
    yanEngine::Vector3 position_{3.0f,0.0f,18.0f};
    yanEngine::Vector3 rotation_{0.0f,1.5707963f,0.0f};
    yanEngine::Vector3 scale_{2.0f,2.0f,2.0f};
    bool hasHitBox_ = false;
};
