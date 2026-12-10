#pragma once
#include "IScene.h"
#include "Camera.h"
#include "Object3d.h"
#include "LocalLight.h"
#include "Player.h"
#include "Enemy.h"
#include "EnemyPool.h"
#include "EnemySpawnSystem.h"
#include "EnemyProjectile.h"
#include "StageLoader.h"
#include "StageLighting.h"
#include "DirectionalShadowMap.h"
#include "StageProjectile.h"
#include "Sprite.h"
#include "StageProgress.h"
#include "StageClearOverlay.h"
#include "GameHUD.h"
#include "PickupAim.h"
#include "ThrowableSystem.h"
#include "WeaponViewRig.h"
#include "BulletManager.h"
#include "AudioSystem.h"
#include "StartPlayerVisual.h"
#include "GameOverSequence.h"
#include "GameOverOverlay.h"
#include "GameOverVisionOverlay.h"
#include <array>
#include <chrono>
#include <map>
#include <vector>
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
#include "DebugTimeline.h"
#include "DebugJsonEditor.h"
#ifdef USE_IMGUI
#include "EnemyEditor.h"
#include "WeaponEditorUI.h"
#endif
#endif

class TemporarySceneTransitionCheck;
class GameScene : public YanEngine::IScene {
public:
    explicit GameScene(bool showroom=false,std::string stageId="stage01")
        : showroom_(showroom), stageId_(std::move(stageId)) {}
    void OnEnter(YanEngine::GameApp& app) override;
    void OnExit(YanEngine::GameApp& app) override;
    bool IsReadyForTransition() const override { return stageLoaded_; }
    std::string InitializationError() const override {
        return stageLoaded_ ? std::string{} : "GameScene stage initialization failed";
    }
    void Update(YanEngine::GameApp& app, float dt) override;
    void DrawRender(YanEngine::GameApp& app) override;
    bool HasObjectBloomTargets() const override;
    void DrawPostEffectTargets(YanEngine::GameApp& app) override;
    void DrawShadow(YanEngine::GameApp& app) override;
    void Draw(YanEngine::GameApp&) override {}
    void DrawImGui(YanEngine::GameApp& app) override;
    void DrawOverlay2D(YanEngine::GameApp& app) override;
    bool ShowTransitionDebugUI() const override { return !showroom_; }
    // Future event -> SpawnGroup wiring belongs here; it never gates shutter motion.
    void SetShutterEventHandler(std::function<void(const ShutterEvent&)> handler) { shutterEventHandler_=std::move(handler); }
    // Event-facing API, independent of any specific switch/shutter implementation.
    bool ActivateEnemySpawn(const std::string& id) { return spawnSystem_.ActivateSpawn(id); }
    void ConfigurePlacementTest(const EnemyPlacements& placements) { placementTest_=placements; }
    void ConfigureStagePlacementTest(const nlohmann::json& stage) { placementTestStage_=stage; }
    void SetStartSequenceEnabled(bool enabled) { startSequenceEnabled_=enabled; }
    bool PlacementTestFinished() const { return player_.IsDead() || !stage_.IsPlaying(); }
private:
    friend void RunTitleGameOverDemoTests(YanEngine::GameApp& app);
    bool IsGameOverDemo() const { return !showroom_ && stageId_=="gameover_demo"; }
    friend void RunGameOverSequenceRuntimeTests(YanEngine::GameApp& app);
    void BeginGameOver(YanEngine::GameApp& app);
    void UpdateGameOver(YanEngine::GameApp& app,float dt);
    bool LeaveGameOver(YanEngine::GameApp& app,bool retry);
    GameOverSequence gameOver_;
    GameOverOverlay gameOverOverlay_;
    GameOverVisionOverlay gameOverVision_;
    float gameOverMenuTime_=0;
    friend void RunCameraSequenceRuntimeTests(YanEngine::GameApp& app);
    void BeginStartSequence(YanEngine::GameApp& app,bool force=false);
    void FinishStartSequence(YanEngine::GameApp& app);
    void RefreshSequenceVisuals();
    void ApplySequenceCamera();
    CameraSequence startSequence_;
    std::unique_ptr<StartPlayerVisual> startPlayerVisual_;
    CameraPose sequenceEye_;
    bool startSequenceEnabled_=true, sequenceOwnsCamera_=false, sequenceWaiting_=false, sequenceInputGuard_=false;
    int sequenceDebugCommand_=0; // queued by ImGui, applied before the next simulation frame
    enum class EscapeMode { Idle, Preview, Clear, Results };
    bool EscapePlaying() const { return escapeMode_==EscapeMode::Preview || escapeMode_==EscapeMode::Clear; }
    void InitializeHotelEscape(YanEngine::GameApp& app);
    bool BeginHotelEscape(YanEngine::GameApp& app, bool preview);
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    bool HandleHotelEscapeKey(YanEngine::GameApp& app);
#endif
    void UpdateHotelEscape(YanEngine::GameApp& app, float dt);
    void PositionEscapeCar(double elapsed);
    void RefreshEscapeCarVisuals();
    void DrawEscapeFade(const YanEngine::Matrix4x4& view, const YanEngine::Matrix4x4& projection);
    EscapeMode escapeMode_=EscapeMode::Idle;
    CameraSequence escapeIntroCamera_;
    std::optional<CameraSequence> escapeLaunchCamera_;

#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)

    struct EscapeDiagnosticSample {
        double time = 0;
        double frameMs = 0;
        double simulationMs = 0;
        float carSpeed = 0;
        float cameraSpeed = 0;
        int impact = 0;
        bool cameraCut = false;
    };

    std::vector<EscapeDiagnosticSample> escapeDiagnosticSamples_;
    std::chrono::steady_clock::time_point escapeDiagnosticLastTick_{};
    bool escapeDiagnosticHasTick_ = false;

    bool debugFixedEscapeCamera_ = false;
#endif

    CameraPose escapeReturnCamera_;
    std::unique_ptr<YanEngine::Object3d> escapeCar_;
    struct EscapeWheel { std::unique_ptr<YanEngine::Object3d> visual; YanEngine::Vector3 center; float radius; };
    std::vector<EscapeWheel> escapeCarWheels_;
    std::optional<YanEngine::AABB> escapeUnsplitCarBounds_;
    std::vector<std::unique_ptr<YanEngine::Object3d>> escapeRoad_;
    std::vector<uint32_t> escapeHiddenMeshes_;
    struct EscapeEnemy { Enemy* enemy; size_t placement; double impactTime=-1; };
    std::vector<EscapeEnemy> escapeEnemies_;
    YanEngine::Sprite escapeFade_;
    double escapeTime_=0;
    bool escapeWasCaptured_=false;
    friend void RunEnemyPlacementEditorTests(YanEngine::GameApp&);
    std::optional<EnemyPlacements> placementTest_;
    std::optional<nlohmann::json> placementTestStage_;
    friend class TemporarySceneTransitionCheck;
    friend void RunTemporarySceneTransitionCheckTests(YanEngine::GameApp&, TemporarySceneTransitionCheck&);
    friend void RunScreenTransitionTests(YanEngine::GameApp& app);
    friend void RunHotelStageRuntimeTests(YanEngine::GameApp& app);
    friend void RunUpperHotelRuntimeTests(YanEngine::GameApp& app);
    friend void RunHotelCombatPlacementTests(YanEngine::GameApp& app);
    friend void RunWeaponReloadRuntimeTests(YanEngine::GameApp& app);
    friend void RunHotelEnemyStairTests(YanEngine::GameApp& app);
    friend void RunEnemyAIStageSmokeTests(YanEngine::GameApp& app,const std::string& stage);
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    friend void RunEnemyPoolTests(YanEngine::GameApp& app);
#ifdef USE_IMGUI
    friend void RunMuzzleLightRuntimeTests(YanEngine::GameApp& app);
    friend void RunMuzzleDirectionStudy(YanEngine::GameApp& app);
    friend void RunStageLightingRuntimeTests(YanEngine::GameApp& app);
#endif
    friend void RunThrowableRuntimeTests(YanEngine::GameApp& app);
    friend void RunTitleSceneTests(YanEngine::GameApp& app);
#endif
    void UpdateCombat(YanEngine::GameApp& app, float dt, bool wasCaptured);
    float CrosshairTargetGap() const;
    void UpdateCrosshairGap(float dt);
    float CrosshairShotGap() const;
    void UpdateCrosshairKick(float dt, const WeaponShotTimes& shots);
    float ApplyPlayerCombatHit(float damage, const YanEngine::Vector3& direction);

    struct MuzzleAnchor {
        YanEngine::Vector3 position{};
        bool obstructed = false;
        YanEngine::Vector3 direction{0, 0, 1};
    };
    void SyncWeaponEffects();
    void ClearWeaponEffects();
    void UpdateWeaponEffects(float dt, const WeaponShotTimes& shots, const std::span<YanEngine::Vector3>& tracerMuzzles = {});
    void DrawWeaponEffects(YanEngine::GameApp& app);
    YanEngine::Matrix4x4 DrawHeldWeapon(YanEngine::GameApp& app, const YanEngine::Matrix4x4& world);
    struct WeaponRecoilPose { YanEngine::Vector3 rotation{}; float backward = 0; };
    static YanEngine::Matrix4x4 WeaponViewWorld(const WeaponShotEffects& effects, const WeaponRecoilPose& recoil, const YanEngine::Matrix4x4& cameraWorld);
    YanEngine::Matrix4x4 WeaponViewWorld(const WeaponShotEffects& effects, double time, const YanEngine::Matrix4x4& cameraWorld) const;
    WeaponRecoilPose SampleWeaponRecoil(const WeaponRecoilSettings& recoil, double time) const;
    YanEngine::Vector3 WeaponCameraRotation(const WeaponRecoilSettings& recoil, double time) const;
    MuzzleAnchor ClipMuzzleAnchor(const YanEngine::Vector3& intended) const;
    MuzzleAnchor ResolveWeaponMuzzle(const WeaponShotEffects& effects, const YanEngine::Matrix4x4& weaponWorld) const;

    void LoadMuzzleLightSettings();
    void StartMuzzleLight(float weaponScale, std::optional<float> weaponDuration = std::nullopt);
    void ClearMuzzleLight();
    D3D12_GPU_VIRTUAL_ADDRESS PrepareMuzzleLight();
    MuzzleAnchor ResolveMuzzleAnchor(const YanEngine::Vector3& hipOffset) const;
    void ApplyMuzzleSmokeToggles();

    void EmitMuzzleSmoke(const YanEngine::Vector3& position, const YanEngine::Vector3& direction, float smokeScale, float verticalSmokeScale,
        bool skipMuzzleGlow = false);
    void AdvanceMuzzleSmoke(float dt);
    void ClearMuzzleSmoke();
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    void DrawMuzzleEffectSettings(const WeaponDefinition& weapon);
    void DrawMuzzleLightingDebug(YanEngine::GameApp& app) const;
    void DrawMuzzleLightingDebug(const RECT& rect) const;
#endif
    void UpdatePlayerBullets(float dt);
    void UpdateEnemySpawns(float dt, bool processTriggers = true);
    void ShareEnemyAlerts();
    bool AllowThrowableInteraction() const;
    std::optional<AimedPickup> FindAimedPickup(bool allowThrowables) const;
    std::string RefreshPickupPrompt(bool allowThrowables);
    bool HandleInteraction(bool pressed,bool allowThrowables);
    void OnBulletImpact(const BulletEnemyImpact& impact);
    void OnStageClear(YanEngine::GameApp& app);
    void UpdateClearMenu(YanEngine::GameApp& app);
    bool ReturnToTitle(YanEngine::GameApp& app);

    void SyncProjectileVisuals(YanEngine::GameApp& app);
    void SyncWeaponVisuals(YanEngine::GameApp& app);
    void SyncThrowableVisuals(YanEngine::GameApp& app);
    const char* SceneName() const {
        if (showroom_) return "Showroom";
        if (stageId_=="stage03") return "Stage03";
        return stageId_=="stage04" ? "Stage04" : "Game";
    }
    std::string LevelPath() const { return showroom_ ? "resources/levels/showroom/showroom.json" :
        stageLoaded_ ? StagePath() : "resources/levels/fps_spawns.json"; }
    std::string StagePath() const { return "resources/levels/"+stageId_+"/"+stageId_+".json"; }
    void ResetShowroomEnemies(YanEngine::GameApp& app);
    bool LoadShowroomTestConfig(YanEngine::GameApp& app,const std::filesystem::path& config);
    bool ApplyShowroomTestAsset(YanEngine::GameApp& app,const std::filesystem::path& path);
    void ReplaceShowroomTest(YanEngine::GameApp& app,const std::shared_ptr<const EnemyAsset>& asset,const std::string& behavior);
    std::filesystem::path showroomTestAsset_;
    std::string showroomTestBehavior_,showroomTestAssetError_;
    std::shared_ptr<const EnemyAsset> showroomSavedAsset_;
    bool showroomDraftApplied_=false;
    void RecycleEnemies();
    void DrawEnemyPoolStats();
    void DrawShowroomTools(YanEngine::GameApp& app);
    bool showroom_=false, freezeEnemies_=true;
    std::string stageId_;
    bool showEnemyLabels_=true, showWeaponLabels_=true, showEnemyMarkers_=true;
    bool showEnemyCollision_=false, showEnemyParts_=false, resetEnemiesPending_=false;
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    struct DebugFrame {
        Player::DebugState player;
        std::vector<Enemy::DebugState> enemies;
        EnemyProjectileSystem projectiles;
        BulletSimulation bullets;
        std::vector<FinishedBulletTracer> finishedTracers;
        EnemySpawnSystem spawns;
        WeaponSystem weapons;
        ThrowableSystem::State throwables;
        StageProgress stage;
        StageShutterSystem shutters;
        StageDoorSystem doors;
        std::vector<bool> meshesIntact;
        bool transferUsed=false;
        std::mt19937 pelletRandom;
        uint64_t nextEnemy=0,frame=0;
        unsigned long long shots=0,hits=0,attacks=0;
        int selectedEnemy=0,lastHitEnemy=-1;
        EnemyPartType lastHitPart=EnemyPartType::None;
        std::string lastHitPartName="None";
        float ads=0,fov=0,lastDamage=0,lastEnemyDamage=0,playerFlash=0;
        float crosshairGap=0;
        float crosshairShotGap=0;
        bool freezeEnemies=true;
    };
    DebugFrame CaptureDebug() const;
    void RestoreDebug(YanEngine::GameApp& app,const DebugFrame& state);
    void DrawDebugTools(YanEngine::GameApp& app);
    DebugTimeline<DebugFrame> debugHistory_;
    DebugJsonEditor debugJson_;
#ifdef USE_IMGUI
    WeaponEditorUI weaponEditor_;
    std::unique_ptr<YanEngine::Object3d> weaponPreview_;
    std::unique_ptr<YanEngine::Object3d> weaponPreviewFloor_;
    std::string weaponPreviewId_;
    std::optional<YanEngine::AABB> weaponPreviewBounds_;
    std::optional<WeaponDropMotion> weaponPreviewDrop_;
    WeaponDropSettings weaponPreviewDropSettings_;
    std::optional<WeaponRuntime> beforeWeaponTest_;
    float weaponPreviewAspect_=1.0f;
    bool showTestAssetPanel_=false;
    EnemyEditor enemyEditor_;
    bool showEnemyEditor_=false,enemyEditorTest_=false,showroomConfigPending_=false;
    std::optional<std::filesystem::path> pendingShowroomTestAsset_;
    std::vector<std::filesystem::path> showroomTestAssets_;
    void DrawShowroomTestAssetControls();
    void OpenShowroomEnemyEditor();
    void DrawWeaponWorkspace(YanEngine::GameApp& app);
    bool BindWeaponPreview(const std::string& id);
    void UpdateWeaponPreview(float dt);
    void DrawWeaponTestModel();
#endif
    void EquipWeaponForDebug(const WeaponDefinition& definition);
    bool debugPaused_=false;
    int debugStep_=0,debugJsonSelection_=0;
    uint64_t debugFrame_=0;
    inline static bool debugPauseOnEnter_=false;
#endif
    StageLoader level_;
    bool HasFatalStageFall() const {
        return player_.HasFatalFall() ||
            (level_.EditFallDeathY() && player_.GetTransform().translate.y<*level_.EditFallDeathY());
    }
    void UpdateStageTransfer();
    bool transferUsed_=false;
    void BindRemovableMeshes();
    void SyncRemovableMeshVisuals();
    std::vector<std::vector<uint32_t>> removableMeshBindings_;
    void InitializeDoors(YanEngine::GameApp& app);
    void UpdateDoors(float dt);
    void SyncDoorVisuals();
    std::vector<std::unique_ptr<YanEngine::Object3d>> doorVisuals_;
    void InitializeShutters(YanEngine::GameApp& app);
    void SyncShutterVisuals();
    void ProcessShutterEvents();
    void UpdateShutterAudio(bool running);
    struct ShutterVisual {
        std::unique_ptr<YanEngine::Object3d> model, lamp;
        std::array<int,4> sounds{}; // switch, start, motor (loop), complete
        bool motorPlaying=false;
    };
    std::vector<ShutterVisual> shutterVisuals_;
    std::unique_ptr<YanEngine::AudioSystem> shutterAudio_;
    YanEngine::Sprite shutterPrompt_;
    std::function<void(const ShutterEvent&)> shutterEventHandler_;
    bool stageLoaded_=false, showStageColliders_=false;
    void UpdateADS(const YanEngine::Input& input, float dt);

    StageProgress stage_;
    StageClearOverlay clearOverlay_;
    bool showGoalDebug_ = true;
    EnemyPartType lastHitPart_ = EnemyPartType::None;
    std::string lastHitPartName_="None";
    unsigned long long shotCount_ = 0;
    unsigned long long hitCount_ = 0;
    float lastDamage_ = 0.0f;
    WeaponSystem weapons_;
    ThrowableSystem throwables_;
    float pickupRange_ = PickupAim::kDefaultRange;
    std::optional<AimedPickup> shownPickup_;
    YanEngine::ModelCommon throwableModelCommon_;
    std::unique_ptr<YanEngine::Model> throwableModel_;
    std::vector<std::unique_ptr<YanEngine::Object3d>> throwableVisuals_;
    std::vector<ThrowableSystem::Visual> throwableDrawList_;
    GameHUD gameHUD_;
    struct WeaponPickupVisual {
        std::unique_ptr<YanEngine::Object3d> object;
        std::string weaponId;
        std::optional<YanEngine::AABB> bounds;
        std::optional<WeaponGroundPose> spawnPose;
    };
    std::vector<WeaponPickupVisual> weaponVisuals_;
    YanEngine::Matrix4x4 WeaponPickupWorld(size_t index, const WeaponDefinition& definition) const;
    std::unique_ptr<YanEngine::Object3d> heldWeaponVisual_;
    std::string heldWeaponVisualId_;
    WeaponViewRig reloadRig_;
    uint64_t weaponEffectsEquipRevision_ = 0;
    double weaponEffectsTime_ = 0;
    struct WeaponRecoilPulse {
        double time = 0;
        float yawSign = 1;
        float scale = 1;
    };
    std::array<WeaponRecoilPulse, 128> weaponRecoilPulses_{};
    size_t weaponRecoilCount_ = 0, nextWeaponRecoil_ = 0;
    struct WeaponCasing {
        enum class State { Inactive, Pending, Flying, Resting };
        State state = State::Inactive;
        double ejectAt = 0;
        YanEngine::Vector3 position{}, velocity{}, rotation{}, spinAxis{};
        int bounceCount = 0;
    };
    std::array<WeaponCasing, WeaponCasingSettings::kCapacity> weaponCasings_{};
    std::array<std::unique_ptr<YanEngine::Object3d>, WeaponCasingSettings::kCapacity> casingVisuals_{};
    std::mt19937 pelletRandom_{std::random_device{}()};
    inline static std::optional<WeaponRandomSettings> weaponSeedOverride_;
    bool initialCapturePending_ = true;
    int savedMouseFlags_ = 0;
    YanEngine::Camera camera_;
    Player player_;
    EnemyPool enemyPool_;
    std::vector<Enemy*> enemies_; // Active, non-owning; stable until removed from this list.
    EnemyDefinitions enemyDefinitions_;
    EnemyProjectileSystem enemyProjectiles_;
    BulletManager bullets_;
    std::vector<std::unique_ptr<YanEngine::Object3d>> projectileVisuals_;
    EnemySpawnSystem spawnSystem_;
    uint64_t nextEnemyId_ = 0;
    bool showSpawnDebug_ = true;
    int selectedEnemy_ = 0;
    int lastHitEnemy_ = -1;
    unsigned long long enemyAttackCount_ = 0;
    float playerDamagedFlash_ = 0;
    float lastEnemyDamage_ = 0;
    YanEngine::Object3d ground_;
    void LoadStageLighting();
    void PrepareStageLighting();
    StageLighting stageLighting_;
    YanEngine::Object3dLight stageLight_;
    std::unique_ptr<YanEngine::DirectionalShadowMap> stageShadowMap_;
    bool stageShadowReady_ = false;
    std::filesystem::path stageLightingPath_;
    std::string stageLightingError_;
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    void DrawLightingEditorButton();
    void DrawLightingEditor();
    bool SaveStageLighting();
    DebugJsonEditor stageLightingEditor_;
    bool showLightingEditor_ = false;
    bool focusLightingEditor_ = false;
#endif
    YanEngine::Sprite crosshairLeft_;
    YanEngine::Sprite crosshairRight_;
    YanEngine::Sprite crosshairUp_;
    YanEngine::Sprite crosshairDown_;
    // Gaps are measured between opposite inner edges of the reticle.
    struct CrosshairSettings {
        float minGapPixels = 4.0f;
        float maxGapPixels = 96.0f;
        float spreadScale = 1.0f;
        float responseHalfLifeSeconds = 0.035f;
        float armLengthPixels = 6.0f;
        float thicknessPixels = 2.0f;
        float unarmedGapPixels = 9.0f;
        static CrosshairSettings Load();
    };
    CrosshairSettings crosshairSettings_;
    float crosshairGap_ = 0.0f;
    float crosshairShotGap_ = 0.0f;
    uint64_t crosshairShotEquipRevision_ = 0;

    float adsBlend_ = 0.0f;

    // SceneをクリックしてFPS操作へ戻した時、
    // そのクリック長押しでFullAutoが始まるのを防止
    bool suppressFireUntilRelease_ = false;
    float particleDeltaTime_ = 0.0f;
    inline static const std::string kMuzzleFlashFile = "muzzle_flash.json";
    inline static const std::string kMuzzleVerticalSmokeFile = "muzzle_vertical_smoke.json";

    inline static const YanEngine::Vector3 kSmokeHipOffset{0.135f, -0.072f, 0.64f};
    static constexpr int kMaxBounceRays = 64;
    struct MuzzleBounceSettings {
        bool enabled = true;
        bool occlusionEnabled = true;
        float intensity = 0.25f;
        float range = 4.0f;
        int rayCount = 16;
        float rayDistance = 6.0f;
        int maxLights = static_cast<int>(YanEngine::localLighting::kMaxBounceLights);
        float surfaceOffset = 0.03f;
        float decay = 2.0f;
    };
    struct MuzzleLightSettings {
        YanEngine::localLighting::Mode mode = YanEngine::localLighting::Mode::Point;
        bool directEnabled = true;
        bool indirectEnabled = true;
        bool normalSmokeEnabled = true;
        bool verticalSmokeEnabled = true;
        YanEngine::Vector3 color{1.0f, 0.96f, 0.83f};
        YanEngine::Vector3 offset = kSmokeHipOffset;
        YanEngine::Vector3 areaRotationDegrees{};
        float intensity = 1.35f;
        float duration = 0.04f;
        float range = 4.0f;
        float decay = 2.0f;
        float specularStrength = 0.04f;
        float areaWidth = 0.20f;
        float areaHeight = 0.15f;
        float forwardBias = 0.45f;
        float indirectIntensity = 0.16f;
        float indirectRange = 4.0f;
        MuzzleBounceSettings bounce;
    };
    struct MuzzleWeaponScales {
        float light = 1.0f;
        float smoke = 1.0f;
        float verticalSmoke = 0.0f;
    };
    struct PendingMuzzleSmoke {
        YanEngine::Vector3 position;
        YanEngine::Vector3 direction;
        float countScale;
        float remaining;
    };
    struct MuzzleBouncePoint {
        YanEngine::Vector3 position{};
        YanEngine::Vector3 normal{};
        YanEngine::Vector3 reflectance{1.0f, 1.0f, 1.0f};
        float weight = 0.0f;
        size_t colliderIndex = 0;
        YanEngine::Matrix4x4 colliderWorld{};
    };
    struct MuzzleBounceSample {
        YanEngine::Vector3 origin{};
        std::array<MuzzleBouncePoint, YanEngine::localLighting::kMaxBounceLights> points{};
        size_t count = 0;
        float emissionScale = 1.0f;
        float calculationMs = 0.0f;
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
        struct Ray {
            YanEngine::Vector3 end;
            bool hit;
            YanEngine::Vector3 normal;
            float weight;
            size_t colliderIndex;
        };
        std::array<Ray, kMaxBounceRays> rays{};
        size_t rayCount = 0;
#endif
    };
    MuzzleBounceSample FindMuzzleBouncePoints(bool weaponAnchored = false) const;
    uint32_t PrepareMuzzleBounceLights(const MuzzleBounceSample& sample, float envelope,
        YanEngine::localLighting::Parameters& light) const;
    YanEngine::localLighting::Parameters BuildMuzzleLightParameters(float envelope, const MuzzleBounceSample* sample,
        bool weaponAnchored = false) const;
    struct MuzzleLightPulse {
        std::chrono::steady_clock::time_point started;
        float weaponScale = 1.0f;
        std::optional<float> weaponDuration;
        bool firstFrame = true;
        MuzzleBounceSample bounce{};
    };
    MuzzleLightSettings muzzleLightSettings_;
    YanEngine::localLighting::Buffer muzzleLightBuffer_;
    std::map<std::string, MuzzleWeaponScales> muzzleWeaponScales_;
    std::optional<MuzzleLightPulse> muzzleLightPulse_;
    std::vector<PendingMuzzleSmoke> pendingVerticalSmoke_;
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    DebugJsonEditor muzzleLightEditor_;
    std::optional<float> heldMuzzleLightScale_;
    std::optional<MuzzleBounceSample> heldMuzzleBounce_;
    MuzzleBounceSample muzzleBounceDebug_;
    uint32_t activeMuzzleBounceLights_ = 0;
    bool showMuzzleAnchor_ = false;
    bool showMuzzleDirections_ = false;
    bool showBulletTracerDebug_ = false;
    std::optional<BulletShotPose> muzzleShotPoseDebug_;
    bool showBounceRays_ = false;
    bool showBouncePoints_ = false;
    bool showBounceNormals_ = false;
#endif

};

