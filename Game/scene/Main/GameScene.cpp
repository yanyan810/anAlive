#include "Core/EditorLanguage.h"
#include <cstdint>
#include "GameScene.h"
#include "GameOverMenuInput.h"
#include "GameApp.h"
#include "Object3dCommon.h"
#include "ImGuiManager.h"
#include "WinApp.h"
#include "EnemySpawnDebug.h"
#include "GeometryGenerator.h"
#include "ModelManager.h"
#include "EnemyModelSource.h"
#include "ParticleManager.h"
#include "Utility/StoragePanel.h"
#include <cmath>
#include <fstream>
#include <string>
#include <numbers>
#include <utility>
#ifdef USE_IMGUI
#include "imgui.h"
namespace { constexpr int kCapturedMouseFlags = ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoMouseCursorChange; }
#endif

namespace {
    constexpr float kNormalFovDegrees = 60.0f;
    constexpr float kDegreesToRadians =
        std::numbers::pi_v<float> / 180.0f;
    constexpr auto kShowroomTestEnemy="normal_test";
    constexpr auto kShowroomTestConfig="resources/Data/showroom_enemy_test.json";
    const yanEngine::AABB kPickupCubeBounds{{-1, -1, -1}, {1, 1, 1}};
    std::string WeaponAssetFolder(const std::string& id) {
        if (id.empty() || id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=std::string::npos)
            return {};
        return "resources/weapons/"+id+"/";
    }

    bool WeaponVisualFileExists(const std::string& path) {
        std::error_code error;
        return std::filesystem::is_regular_file(path,error);
    }

    std::string WeaponModelPath(const std::string& id) {
        const auto folder = WeaponAssetFolder(id);
        if (folder.empty()) return {};
        const auto path = folder + id + ".gltf";
        return WeaponVisualFileExists(path) ? path : std::string{};
    }

    std::optional<yanEngine::AABB> BindPickupModel(yanEngine::Object3d& object, const std::string& id) {
        if (const auto path = WeaponModelPath(id); !path.empty()) {
            object.SetModel(path);
            yanEngine::AABB bounds{};
            const auto* model = object.GetModel();
            if (model && model->GetLocalAABB(bounds) && StageLength(bounds.max - bounds.min) > .01f) {
                object.ClearTextureOverride();
                object.SetShininess(36);
                object.SetMaterialColor({1, 1, 1, 1});
                return bounds;
            }
        }
        object.SetModel("cube/cube.obj");
        object.SetTexture("resources/white1x1.png");
        return std::nullopt;
    }

    yanEngine::Matrix4x4 PickupModelWorld(const WeaponDefinition& definition, const std::optional<yanEngine::AABB>& bounds,
        const WeaponGroundPose& pose) {
        if (bounds) return WeaponGroundModelWorld(*bounds, definition.groundModel, pose);
        WeaponGroundModelSettings cube;
        cube.rotationDegrees = {};
        cube.scale = definition.pickupScale;
        return WeaponGroundModelWorld(kPickupCubeBounds, cube, pose);
    }

#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    void DrawWeaponAssetThumbnail(const WeaponDefinition& weapon) {
        const auto folder=WeaponAssetFolder(weapon.id);
        if (folder.empty() || !WeaponVisualFileExists(folder+weapon.id+".gltf")) return;
        const auto file=folder+"preview.png";
        auto* textures=yanEngine::TextureManager::GetInstance();
        if (!textures->HasTexture(file) && WeaponVisualFileExists(file)) textures->LoadTexture(file);
        if (!textures->HasTexture(file)) return;
        const auto& metadata=textures->GetMetaData(file);
        const auto aspect=static_cast<float>(metadata.width)/static_cast<float>(metadata.height);
        const float width=std::min(ImGui::GetContentRegionAvail().x,150.f*aspect);
        if (width>0)
            ImGui::Image(static_cast<ImTextureID>(textures->GetSrvHandleGPU(file).ptr),{width,width/aspect});
    }
#endif
}

void GameScene::ApplySequenceCamera() {
    const auto& pose=startSequence_.Pose();
    camera_.SetTranslate(pose.position); camera_.SetRotate(pose.rotation); camera_.SetFovY(pose.fov); camera_.Update();
}

void GameScene::RefreshSequenceVisuals() {
    ground_.Update(0); SyncShutterVisuals(); SyncDoorVisuals();
    RefreshEscapeCarVisuals();
    for (auto& visual:weaponVisuals_) visual.object->Update(0);
    for (auto* enemy:enemies_) enemy->UpdateVisuals(0);
    for (auto& visual:projectileVisuals_) visual->Update(0);
    for (size_t i=0;i<activeFluidVisuals_;++i) fluidVisuals_[i]->Update(0);
    if (startPlayerVisual_) startPlayerVisual_->Update(player_.GetTransform(),level_.EditPlayerVisual());
}

void GameScene::BeginStartSequence(yanEngine::GameApp& app,bool force) {
    if (IsGameOverDemo() || !startSequenceEnabled_ || showroom_ || placementTest_ || !stage_.IsPlaying()) return;
    const auto it=std::find_if(level_.EditCameraSequences().begin(),level_.EditCameraSequences().end(),[force](const auto& d){return d.id=="start" && (force || d.enabled);});
    if (it==level_.EditCameraSequences().end()) return;
    sequenceEye_={player_.EyePosition(),player_.GetTransform().rotate,kNormalFovDegrees*kDegreesToRadians};
    auto definition=*it; definition.enabled=true;
    if (!startSequence_.Start(definition,sequenceEye_,player_.GetTransform().translate)) return;
    if (!startPlayerVisual_) {
        startPlayerVisual_=std::make_unique<StartPlayerVisual>();
        startPlayerVisual_->Initialize(app.ObjCom(),app.Dx(),&camera_,enemyDefinitions_.Find("normal"),player_.Settings().cameraHeight);
    }
    sequenceOwnsCamera_=true; sequenceWaiting_=true;
    player_.CancelWeaponBurst();
    adsBlend_=0; player_.SetLookSensitivityMultiplier(1);
    app.GetInput()->SetCameraControlEnabled(false);
#ifdef USE_IMGUI
    ImGui::GetIO().ConfigFlags=(ImGui::GetIO().ConfigFlags & ~kCapturedMouseFlags) | savedMouseFlags_;
#endif
    initialCapturePending_=false;
    ApplySequenceCamera(); RefreshSequenceVisuals(); UpdateShutterAudio(false);
}

void GameScene::FinishStartSequence(yanEngine::GameApp& app) {
    if (!sequenceOwnsCamera_) return;
    startSequence_.Skip(); startSequence_.Stop();
    sequenceOwnsCamera_=false; sequenceWaiting_=false;
    // Player has not moved while the sequence owned the camera. Its own refresh
    // is the authoritative handoff, including the exact original Euler angles.
    player_.RefreshVisuals(); camera_.SetFovY(sequenceEye_.fov); camera_.Update();
    player_.CancelWeaponBurst();
    sequenceInputGuard_=true; suppressFireUntilRelease_=true; initialCapturePending_=true;
    app.GetInput()->SetCameraControlEnabled(false);
    RefreshSequenceVisuals();
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    debugHistory_.Clear(); debugHistory_.Push(CaptureDebug());
#endif
}

void GameScene::InitializeShutters(yanEngine::GameApp& app) {
    shutterVisuals_.clear(); shutterAudio_.reset();
    level_.EditShutters().Reset(level_.EditCollision());
    if (level_.EditShutters().shutters.empty()) return;
    shutterPrompt_.Initialize(app.SpriteCom(),app.Dx(),"resources/ui/shutter_prompt.png");
    shutterPrompt_.SetTextureCutSize({640,64});
    shutterPrompt_.SetScale({1,1.0f/3,1});
    shutterPrompt_.SetPosition({yanEngine::WinApp::kClientWidth*.5f-320,yanEngine::WinApp::kClientHeight*.5f+48});
    for (const auto& shutter : level_.EditShutters().shutters) {
        const auto& def=shutter.definition;
        ShutterVisual visual;
        visual.model=std::make_unique<yanEngine::Object3d>(); visual.lamp=std::make_unique<yanEngine::Object3d>();
        for (auto* object : {visual.model.get(),visual.lamp.get()}) {
            object->Initialize(app.ObjCom(),app.Dx()); object->SetCamera(&camera_);
        }
        visual.model->SetModel(def.model); visual.model->StopAnimation();
        visual.model->SetMaterialColor({1,1,1,1});
        visual.model->SetEnableLighting(1);
        visual.lamp->SetModel("cube/cube.obj"); visual.lamp->SetTexture("resources/white1x1.png");
        visual.lamp->SetEnableLighting(0); visual.lamp->SetScale({.12f,.08f,.14f});
        visual.lamp->SetTranslate(def.buttonPosition+yanEngine::Vector3{.2f,.38f,0});
        const std::array<std::string,4> paths{def.switchSound,def.startSound,def.motorSound,def.completeSound};
        for (size_t i=0;i<paths.size();++i) {
            // AudioSystem's legacy WAV loader asserts for absent files. Guard it here.
            if (paths[i].empty() || !std::filesystem::is_regular_file(paths[i])) continue;
            if (!shutterAudio_) {
                shutterAudio_=std::make_unique<yanEngine::AudioSystem>();
                if (!shutterAudio_->Initialize()) { shutterAudio_.reset(); break; }
            }
            visual.sounds[i]=shutterAudio_->LoadWave(paths[i],i==2);
        }
        shutterVisuals_.push_back(std::move(visual));
    }
    SyncShutterVisuals();
}

void GameScene::InitializeDoors(yanEngine::GameApp& app) {
    doorVisuals_.clear();
    for (const auto& door : level_.EditDoors().doors) {
        auto visual=std::make_unique<yanEngine::Object3d>();
        visual->Initialize(app.ObjCom(),app.Dx());
        visual->SetCamera(&camera_);
        visual->SetModel("cube/cube.obj");
        visual->SetTexture("resources/white1x1.png");
        visual->SetScale(StageDoor::HalfSize(door.closed));
        visual->SetMaterialColor({.36f,.21f,.12f,1});
        visual->SetEnableLighting(1);
        doorVisuals_.push_back(std::move(visual));
    }
    SyncDoorVisuals();
}

void GameScene::UpdateDoors(float dt) {
    level_.EditDoors().Update(dt,level_.EditCollision(),[&](const StageCollider& box) {
        if (StageDoor::Occupied(box,player_.GetTransform().translate,.4f,1.8f)) return true;
        return std::any_of(enemies_.begin(),enemies_.end(),[&](const Enemy* enemy) {
            const auto& definition=enemy->Definition();
            return !enemy->IsDead() && StageDoor::Occupied(box,enemy->GetPosition(),
                definition.collisionRadius,definition.collisionHeight);
        });
    });
}

void GameScene::SyncDoorVisuals() {
    for (size_t i=0;i<doorVisuals_.size();++i) {
        const auto& box=level_.EditCollision().colliders[level_.EditDoors().doors[i].colliderIndex];
        auto& visual=*doorVisuals_[i];
        visual.SetRotate(box.rotation);
        visual.SetTranslate(StageDoor::Center(box));
        visual.Update(0);
    }
}

void GameScene::BindRemovableMeshes() {
    removableMeshBindings_.assign(level_.EditRemovableMeshes().size(),{});
    if (removableMeshBindings_.empty()) return;
    const auto* model=ground_.GetModel();
    for (uint32_t mesh=0;mesh<model->GetMeshCount();++mesh) {
        const auto name=model->GetNodeName(model->GetMeshOwnerNodeIndex(mesh));
        for (size_t i=0;i<level_.EditRemovableMeshes().size();++i)
            if (name==level_.EditRemovableMeshes()[i].meshNode) removableMeshBindings_[i].push_back(mesh);
    }
    SyncRemovableMeshVisuals();
}

void GameScene::SyncRemovableMeshVisuals() {
    std::vector<uint32_t> hidden;
    for (size_t i=0;i<level_.EditRemovableMeshes().size();++i) {
        if (level_.EditCollision().colliders[level_.EditRemovableMeshes()[i].colliderIndex].enabled) continue;
        hidden.insert(hidden.end(),removableMeshBindings_[i].begin(),removableMeshBindings_[i].end());
    }
    if (EscapePlaying()) hidden.insert(hidden.end(),escapeHiddenMeshes_.begin(),escapeHiddenMeshes_.end());
    ground_.SetHiddenMeshes(std::move(hidden));
}

void GameScene::SyncShutterVisuals() {
    for (size_t i=0;i<shutterVisuals_.size();++i) {
        const auto& shutter=level_.EditShutters().shutters[i]; auto& visual=shutterVisuals_[i];
        visual.model->SetTranslate(shutter.Position()); visual.model->Update(0);
        const bool blink=std::fmod(shutter.elapsedTime,1.0)<.5;
        const yanEngine::Vector4 color=shutter.state==ShutterState::Closed ? yanEngine::Vector4{.1f,.6f,.15f,1} :
            shutter.state==ShutterState::Open ? yanEngine::Vector4{.1f,.5f,1,1} :
            blink ? yanEngine::Vector4{1,.35f,.02f,1} : yanEngine::Vector4{.25f,.08f,.01f,1};
        visual.lamp->SetMaterialColor(color); visual.lamp->Update(0);
    }
}

void GameScene::ProcessShutterEvents() {
    bool meshesChanged=false;
    for (const auto& event : level_.EditShutters().TakeEvents()) {
        for (size_t i=0;i<shutterVisuals_.size();++i) {
            if (level_.EditShutters().shutters[i].definition.id!=event.shutterId || !shutterAudio_) continue;
            const auto& sounds=shutterVisuals_[i].sounds;
            if (event.type==ShutterEventType::Started) { shutterAudio_->Play(sounds[0]); shutterAudio_->Play(sounds[1]); }
            if (event.type==ShutterEventType::Completed) shutterAudio_->Play(sounds[3]);
        }
        meshesChanged|=event.openCollider.has_value();
        const auto& group=event.type==ShutterEventType::EnemyWave ? event.event : event.spawnGroup;
        if (!group.empty() && stage_.IsPlaying() && !player_.IsDead()) {
            spawnSystem_.ActivateManualGroup(group);
            // Drain each event separately: large dt may cross several wave boundaries.
            UpdateEnemySpawns(0,false);
        }
        if (shutterEventHandler_) shutterEventHandler_(event);
    }
    if (meshesChanged) SyncRemovableMeshVisuals();
}

void GameScene::UpdateStageTransfer() {
    if (transferUsed_ || !level_.EditTransfer() || !level_.EditTransfer()->Contains(player_.GetTransform().translate)) return;
    const auto& transfer=*level_.EditTransfer();
    const float departureY=player_.GetTransform().translate.y;
    transferUsed_=true;
    player_.SetStage(&level_.EditCollision(),transfer.arrivalPosition,transfer.arrivalRotation);
    player_.CancelWeaponBurst();
    player_.RefreshVisuals();
    suppressFireUntilRelease_=true;
    bullets_.Clear();
    enemyProjectiles_.Clear(); ClearEnemySpecial();
    for (auto* enemy : enemies_) {
        const float y=enemy->GetPosition().y;
        if (std::abs(y-departureY)<std::abs(y-transfer.arrivalPosition.y)) enemy->SetAIPaused(true);
    }
    if (!transfer.spawnGroup.empty()) {
        spawnSystem_.ActivateManualGroup(transfer.spawnGroup);
        UpdateEnemySpawns(0,false);
    }
}

void GameScene::UpdateShutterAudio(bool running) {
    if (!shutterAudio_) return;
    for (size_t i=0;i<shutterVisuals_.size();++i) {
        auto& visual=shutterVisuals_[i];
        const bool motor=running && level_.EditShutters().shutters[i].state==ShutterState::Opening;
        if (motor && !visual.motorPlaying) shutterAudio_->Play(visual.sounds[2],.45f);
        if (!motor && visual.motorPlaying) shutterAudio_->Stop(visual.sounds[2]);
        visual.motorPlaying=motor;
    }
    shutterAudio_->Update();
}

GameScene::CrosshairSettings GameScene::CrosshairSettings::Load() {
    constexpr auto kPath = "resources/Data/crosshair.json";
    std::ifstream file(kPath);
    if (!file) return {};

    try {
        const auto data = nlohmann::json::parse(file);
        CrosshairSettings settings;
        const auto read = [&](const char* key, float& field) {
            field = data.value(key, field);
            if (!std::isfinite(field) || field < 0.0f)
                throw std::runtime_error(std::string("Invalid crosshair setting: ") + key);
        };
        read("minGapPixels", settings.minGapPixels);
        read("maxGapPixels", settings.maxGapPixels);
        read("spreadScale", settings.spreadScale);
        read("responseHalfLifeSeconds", settings.responseHalfLifeSeconds);
        read("armLengthPixels", settings.armLengthPixels);
        read("thicknessPixels", settings.thicknessPixels);
        read("unarmedGapPixels", settings.unarmedGapPixels);
        if (settings.maxGapPixels < settings.minGapPixels || settings.responseHalfLifeSeconds <= 0.0f ||
            settings.armLengthPixels <= 0.0f || settings.thicknessPixels <= 0.0f) {
            throw std::runtime_error("Invalid crosshair dimensions or response");
        }
        return settings;
    } catch (const std::exception& error) {
        OutputDebugStringA((std::string("Crosshair settings: ") + error.what() + "\n").c_str());
        return {};
    }
}

void GameScene::OnEnter(yanEngine::GameApp& app) {
    crosshairSettings_ = CrosshairSettings::Load();
    transferUsed_=false;
    app.Render()->ResetDeathPostEffect();
    app.Render()->ResetViewPostPreview();
    SetWindowTextW(app.Win()->GetHwnd(),L"アンアライブ");
    gameOver_.Reset(); gameOverMenuTime_=0;
    startSequence_=CameraSequence{}; sequenceOwnsCamera_=false; sequenceWaiting_=false; sequenceInputGuard_=false; sequenceDebugCommand_=0;
    initialCapturePending_=true;
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    debugHistory_.Clear(); debugFrame_=0; debugStep_=0; debugJson_=DebugJsonEditor{};
    debugPaused_=debugPauseOnEnter_; debugPauseOnEnter_=false;
#endif
    app.GetInput()->SetCameraToggleKeyEnabled(false);
#ifdef USE_IMGUI
    savedMouseFlags_ = ImGui::GetIO().ConfigFlags & kCapturedMouseFlags;
#endif
    camera_.SetFovY(
        kNormalFovDegrees * kDegreesToRadians);

    camera_.Update();
    auto* particles = yanEngine::ParticleManager::GetInstance();
    for (const auto* file : {&kMuzzleFlashFile, &kMuzzleVerticalSmokeFile}) {
        if (particles->GetGroupNamesLoadedFromFile(*file).empty()) {
            particles->LoadAdditional(*file, "");
        }
    }
    LoadMuzzleLightSettings();
    muzzleLightBuffer_.Initialize(*app.Dx());
    ClearMuzzleLight();
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    showMuzzleAnchor_ = false;
#endif
    particleDeltaTime_ = 0.0f;
    app.ObjCom()->SetDefaultCamera(&camera_);
    player_.Initialize(app.ObjCom(), app.Dx(), &camera_, &app.Settings());
    adsBlend_ = 0.0f;
    suppressFireUntilRelease_ = false;
    player_.SetLookSensitivityMultiplier(1.0f);

    enemyDefinitions_=EnemyDefinitions{};
    const bool enemiesLoaded=enemyDefinitions_.Load("resources/Data/enemies.json",ReadEnemyModel);
    if (!enemiesLoaded) OutputDebugStringA(("Enemy configuration error: " + enemyDefinitions_.Error() + "\n").c_str());
    StageLoader nextLevel;
    WeaponSystem nextWeapons;
    EnemySpawnSystem nextSpawns;
    StageProgress nextProgress;
    const std::string levelPath=showroom_ ? "resources/levels/showroom/showroom.json" : StagePath();
    stageLightingPath_ = StageLighting::PathFor(levelPath);
    stageLighting_ = {};
    stageShadowReady_ = false;
    stageLight_.Initialize(app.Dx());
    stageLight_.SetPointLightIntensity(0);
    stageLight_.SetSpotLightIntensity(0);
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    stageLightingEditor_ = {};
    showLightingEditor_ = false;
    focusLightingEditor_ = false;
#endif
    LoadStageLighting();
    const auto* stageDraft=placementTestStage_ ? &*placementTestStage_ : nullptr;
    stageLoaded_=enemiesLoaded && nextLevel.Load(levelPath,stageDraft) && nextLevel.ValidateAssets() &&
        nextWeapons.Load("resources/Data/weapons.json",levelPath,weaponSeedOverride_,stageDraft) &&
        nextSpawns.Load(levelPath,enemyDefinitions_,stageDraft) && nextProgress.LoadGoals(levelPath);
    if (stageLoaded_) {
        level_=std::move(nextLevel); weapons_=std::move(nextWeapons);
        spawnSystem_=std::move(nextSpawns); stage_=std::move(nextProgress);
    } else {
        OutputDebugStringA(("Stage fallback: " + nextLevel.Error()+" "+nextWeapons.Error()+" "+nextSpawns.Error()+" "+nextProgress.Error()+"\n").c_str());
        level_=StageLoader{}; weapons_=WeaponSystem{}; spawnSystem_=EnemySpawnSystem{}; stage_=StageProgress{};
        const std::string fallback="resources/levels/fps_spawns.json";
        if (!showroom_ && !weapons_.Load("resources/Data/weapons.json",fallback,weaponSeedOverride_)) OutputDebugStringA(weapons_.Error().c_str());
        if (!showroom_ && enemiesLoaded && !spawnSystem_.Load(fallback,enemyDefinitions_)) OutputDebugStringA(spawnSystem_.Error().c_str());
        if (!showroom_ && !stage_.LoadGoals(fallback)) OutputDebugStringA(stage_.Error().c_str());
    }
    player_.SetStage(&level_.EditCollision(),level_.EditPlayerPosition(),level_.EditPlayerRotation());
    throwables_={};
    if (stageLoaded_ && !IsGameOverDemo() && !throwables_.Load("resources/Data/throwables.json",levelPath,stageDraft))
        OutputDebugStringA(("Throwable configuration error: "+throwables_.Error()+"\n").c_str());
    throwables_.GroundPickups(level_.EditCollision());
    if (placementTest_) spawnSystem_.SetPlacements(*placementTest_);
    InitializeShutters(app);
    InitializeDoors(app);
    weaponVisuals_.clear();
    shownPickup_.reset();
    player_.UnequipWeapon();
    if (IsGameOverDemo()) {
        // Scene-local policy: no weapon, pickups or movement needed to show death.
        player_.ApplyDamage(player_.GetHP()-20.0f);
        player_.SetMovementEnabled(false);
        // StageStart enemies build their first WVP before FadeIn simulation runs.
        // Bind the spawn camera now so they are correctly placed in that first view.
        player_.RefreshVisuals();
    } else if (const auto* initial = weapons_.InitialWeapon()) player_.EquipWeapon(*initial);
    pelletRandom_.seed(weapons_.ActualSeed() ^ 0x9e3779b9u); // independent of placement lottery
    gameHUD_.Initialize(app.SpriteCom(),app.Dx(),throwables_.Enabled());
    bullets_.Initialize(app.ObjCom(),app.Dx(),&camera_);
    SyncWeaponVisuals(app);
    enemies_.clear();
    EnemyPoolSettings poolSettings;
    try { poolSettings=EnemyPoolSettings::Load("resources/Data/enemy_pool.json"); }
    catch (const std::exception& error) { OutputDebugStringA((std::string("Enemy Pool config: ")+error.what()+"; using defaults\n").c_str()); }
    enemyPool_.Initialize(app.ObjCom(),app.Dx(),&camera_,enemyDefinitions_,poolSettings);
    enemies_.reserve(enemyPool_.Capacity());
    // Build immediate Stage Start waves before player controls / incoming FadeIn.
    UpdateEnemySpawns(0, false);
    for (auto* enemy : enemies_) enemy->UpdateVisuals(0);
    enemyProjectiles_.Clear(); ClearEnemySpecial(); projectileVisuals_.clear(); bullets_.Clear();
    clearOverlay_.Initialize(app.SpriteCom(), app.Dx());
    gameOverOverlay_.Initialize(app.SpriteCom(),app.Dx());
    gameOverVision_.Initialize(app.SpriteCom(),app.Dx());
    selectedEnemy_ = 0; lastHitEnemy_ = -1;
    enemyAttackCount_ = 0; playerDamagedFlash_ = 0; lastEnemyDamage_ = 0;
    ground_.Initialize(app.ObjCom(), app.Dx());
    ground_.SetCamera(&camera_);
    if (stageLoaded_) {
        ground_.SetModel(level_.EditModel()); ground_.StopAnimation();
        ground_.SetScale({1,1,1}); ground_.SetTranslate({}); ground_.SetRotate({});
        ground_.SetMaterialColor({1,1,1,1});
    } else {
        ground_.SetModel("cube/cube.obj"); ground_.SetTexture("resources/white1x1.png");
        ground_.SetScale({32,.25f,60}); ground_.SetTranslate({0,-.25f,24});
        ground_.SetMaterialColor({.45f,.48f,.52f,1});
    }
    ground_.SetEnableLighting(1);
    BindRemovableMeshes();
    InitializeHotelEscape(app);
    for (yanEngine::Sprite* sprite : {&crosshairLeft_, &crosshairRight_, &crosshairUp_, &crosshairDown_}) {
        sprite->Initialize(app.SpriteCom(), app.Dx(), "resources/white1x1.png");
        sprite->SetAnchorPoint({0.5f, 0.5f});
        sprite->SetColor({1.0f, 1.0f, 1.0f, 1.0f});
    }
    const auto& texture = yanEngine::TextureManager::GetInstance()->GetMetaData("resources/white1x1.png");
    const float width = static_cast<float>(texture.width);
    const float height = static_cast<float>(texture.height);
    const yanEngine::Vector3 horizontalScale{crosshairSettings_.armLengthPixels / width, crosshairSettings_.thicknessPixels / height, 1.0f};
    const yanEngine::Vector3 verticalScale{crosshairSettings_.thicknessPixels / width, crosshairSettings_.armLengthPixels / height, 1.0f};
    crosshairLeft_.SetScale(horizontalScale);
    crosshairRight_.SetScale(horizontalScale);
    crosshairUp_.SetScale(verticalScale);
    crosshairDown_.SetScale(verticalScale);
    if (showroom_) {
        freezeEnemies_=true;
        showroomTestBehavior_=kShowroomTestEnemy;
        showroomTestAsset_.clear(); showroomSavedAsset_.reset(); showroomDraftApplied_=false;
        if (const auto* test=enemyDefinitions_.Find(kShowroomTestEnemy);test && test->partAsset) {
            showroomSavedAsset_=test->partAsset;
            showroomTestAsset_=EnemyUtf8Path(test->partAsset->path);
        }
        if (!LoadShowroomTestConfig(app,kShowroomTestConfig))
            OutputDebugStringA(("Showroom Enemy Asset: "+showroomTestAssetError_+"\n").c_str());
        ResetShowroomEnemies(app);
    }
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    weaponEditor_.SetArmProfiles(FirstPersonArmModel::Profiles());
    if (showroom_) {
        weaponEditor_.visible=true; weaponEditor_.returnToGame=false;
        beforeWeaponTest_.reset();
        weaponEditor_.mode=WeaponEditorMode::Edit;
        showTestAssetPanel_=false;
        showEnemyEditor_=enemyEditorTest_=showroomConfigPending_=false;
        app.ImGui()->SetWeaponWorkspace(true);
        debugPaused_=false;
        weaponPreview_=std::make_unique<yanEngine::Object3d>();
        weaponPreview_->Initialize(app.ObjCom(),app.Dx());
        weaponPreview_->SetCamera(&camera_);
        weaponPreview_->SetEnableLighting(1);
        weaponPreviewFloor_=std::make_unique<yanEngine::Object3d>();
        weaponPreviewFloor_->Initialize(app.ObjCom(),app.Dx());
        weaponPreviewFloor_->SetCamera(&camera_);
        weaponPreviewFloor_->SetModel("cube/cube.obj");
        weaponPreviewFloor_->SetTexture("resources/white1x1.png");
        weaponPreviewFloor_->SetScale({2.6f, .035f, 3});
        weaponPreviewFloor_->SetTranslate({.35f, -.035f, .7f});
        weaponPreviewFloor_->SetMaterialColor({.32f, .35f, .40f, 1});
        weaponPreviewFloor_->SetEnableLighting(0);
        weaponPreviewId_.clear();
        weaponPreviewBounds_.reset();
        weaponPreviewDrop_.reset();
    }
#endif
    player_.RefreshVisuals();
    crosshairGap_ = CrosshairTargetGap();
    crosshairShotGap_ = 0.0f;
    if (!level_.EditCameraWarning().empty()) OutputDebugStringA(("Camera sequence disabled: "+level_.EditCameraWarning()+"\n").c_str());
    if (!level_.EditCameraOverrideWarning().empty()) OutputDebugStringA(("Camera override ignored: "+level_.EditCameraOverrideWarning()+"\n").c_str());
    if (!level_.EditPlayerVisualWarning().empty()) OutputDebugStringA(("Player Visual defaults used: "+level_.EditPlayerVisualWarning()+"\n").c_str());
    // Test launchers retain legacy timing; the dedicated camera test opts in.
    const auto command=std::wstring(GetCommandLineW());
    const bool legacyTest=command.find(L"-test")!=std::wstring::npos || command.find(L"-smoke")!=std::wstring::npos;
    if (command.find(L"--no-start-camera")==std::wstring::npos &&
        (!legacyTest || command.find(L"--camera-sequence-test")!=std::wstring::npos)) BeginStartSequence(app);
    if (sequenceOwnsCamera_) {
        ApplySequenceCamera(); RefreshSequenceVisuals();
    } else if (app.Scenes().IsTransitioning()) {
        // Prepare a drawable first frame without processing the outgoing shot,
        // mouse delta, spawn triggers or goals while the incoming view is black.
        player_.RefreshVisuals(); ground_.Update(0);
        RefreshEscapeCarVisuals();
        SyncShutterVisuals(); SyncDoorVisuals();
        // Pickup WVPs were created before the camera moved to the spawn point.
        // Refresh them now; simulation remains frozen throughout FadeIn.
        for (auto& visual : weaponVisuals_) visual.object->Update(0);
        suppressFireUntilRelease_ = true;
    } else {
        if (placementTest_) initialCapturePending_=false;
        Update(app, 0.0f);
    }
    if (placementTest_) suppressFireUntilRelease_=true;
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    if (debugHistory_.Size()==0) debugHistory_.Push(CaptureDebug());
#endif
}
void GameScene::OnExit(yanEngine::GameApp& app) {
    // Large reinforcement pools must finish GPU work before their instance buffers are released.
    app.Dx()->WaitForGPU();
    stageShadowMap_.reset();
    stageShadowReady_ = false;
    ClearWeaponEffects();
    heldWeaponVisual_.reset();
    heldWeaponVisualId_.clear();
    for (auto& visual : casingVisuals_) visual.reset();
    ClearMuzzleSmoke();
    ClearMuzzleLight();
    app.Render()->ResetDeathPostEffect();
    app.Render()->ResetViewPostPreview();
    gameOver_.Reset(); gameOverMenuTime_=0;
    player_.SetMovementEnabled(true); player_.CancelWeaponBurst();
    camera_.SetNearZ(.1f); camera_.SetFovY(kNormalFovDegrees*kDegreesToRadians);
    startSequence_.Stop(); sequenceOwnsCamera_=false; startPlayerVisual_.reset();
    escapeMode_=EscapeMode::Idle; escapeEnemies_.clear();
    escapeCar_.reset(); escapeCarWheels_.clear(); escapeUnsplitCarBounds_.reset();
    escapeRoad_.clear(); escapeHiddenMeshes_.clear();
    if (shutterAudio_) shutterAudio_->StopAll();
    shutterAudio_.reset(); shutterVisuals_.clear();
    doorVisuals_.clear();
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    if (showroom_) app.ImGui()->SetWeaponWorkspace(false);
    beforeWeaponTest_.reset(); weaponPreview_.reset();
    weaponPreviewFloor_.reset();
    enemyEditor_=EnemyEditor{};
#endif
    showroomSavedAsset_.reset();
    app.GetInput()->SetCameraControlEnabled(false);
    app.GetInput()->SetMouseCaptureRect(nullptr);
    app.GetInput()->SetCameraToggleKeyEnabled(true);
#ifdef USE_IMGUI
    ImGui::GetIO().ConfigFlags = (ImGui::GetIO().ConfigFlags & ~kCapturedMouseFlags) | savedMouseFlags_;
#endif
    enemies_.clear();
    enemyPool_.Clear();
    enemyProjectiles_.Clear(); ClearEnemySpecial(); projectileVisuals_.clear(); bullets_.Clear();
    fluidVisuals_.clear(); specialAudio_.reset(); alarmSound_=0;
    throwables_={}; throwableDrawList_.clear(); throwableVisuals_.clear(); throwableModel_.reset();
    // Reuse retired skin descriptors before the destination scene allocates its pool.
    app.Srv()->CollectRetired();
    app.ObjCom()->SetDefaultCamera(nullptr);
}
void GameScene::Update(yanEngine::GameApp& app, float dt) {
    // SceneManager consumes this request after Update, safely outside ImGui drawing.
    if (!NextScene().empty()) return;
    if (std::isfinite(dt) && dt > 0.0f) particleDeltaTime_ += dt;
    yanEngine::Input& input = *app.GetInput();
    if (EscapePlaying()) { UpdateHotelEscape(app,dt); return; }
    if (gameOver_.Active()) { UpdateGameOver(app,dt); return; }
    if (placementTest_ && player_.IsDead() && HasFatalStageFall()) return;
    if (player_.IsDead() && stage_.IsPlaying() && !placementTest_) {
        BeginGameOver(app); UpdateGameOver(app,0); return;
    }
    if (sequenceDebugCommand_!=0) {
        const int command=sequenceDebugCommand_; sequenceDebugCommand_=0;
        FinishStartSequence(app);
        if (command==1) BeginStartSequence(app,true);
    }
    if (sequenceOwnsCamera_) {
        input.SetCameraControlEnabled(false);
        if (!startSequenceEnabled_) { FinishStartSequence(app); return; }
        // SceneManager normally suppresses this Update during fades. This guard
        // also protects direct debug/test callers and standalone fade previews.
        if (!app.Scenes().IsTransitioning() && !app.Scenes().Fade().IsActive()) {
            if (sequenceWaiting_) sequenceWaiting_=false; // discard the loading/fade delta
            else {
                bool typing=false;
#ifdef USE_IMGUI
                typing=ImGui::GetIO().WantTextInput || ImGui::IsAnyItemActive();
#endif
                if (input.HasFocus() && !typing && input.IsKeyTrigger(DIK_SPACE)) startSequence_.Skip();
                else startSequence_.Update(dt);
                if (!startSequence_.Active()) { FinishStartSequence(app); return; }
            }
        }
        ApplySequenceCamera(); RefreshSequenceVisuals(); UpdateShutterAudio(false);
        return; // Player, combat, triggers, pickups, weapon timers and game clock stay frozen.
    }
    bool sequenceControlsBlocked=false;
    if (sequenceInputGuard_) {
        // Do not carry the skip/held fire/reload/interaction into gameplay.
        // Simulation resumes immediately; only input waits for a release frame.
        sequenceControlsBlocked=true;
        if (!input.IsKeyPressed(DIK_SPACE) && !input.IsKeyPressed(DIK_R) && !input.IsKeyPressed(DIK_E) &&
            !input.IsLeftMousePressed() && !input.IsKeyPressed(DIK_LCONTROL)) sequenceInputGuard_=false;
    }
    if (!stage_.IsPlaying()) {
        UpdateClearMenu(app);
        if (app.Scenes().IsTransitioning()) return;
    }
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    if (showroom_ && std::exchange(showroomConfigPending_,false)) LoadShowroomTestConfig(app,kShowroomTestConfig);
    if (showroom_ && pendingShowroomTestAsset_) {
        const auto path=std::move(*pendingShowroomTestAsset_);
        pendingShowroomTestAsset_.reset();
        ApplyShowroomTestAsset(app,path);
    }
#endif
#ifdef USE_IMGUI
    if (showroom_ && input.HasFocus() && input.IsKeyTrigger(DIK_F5) && !ImGui::GetIO().WantTextInput)
#else
    if (showroom_ && input.HasFocus() && input.IsKeyTrigger(DIK_F5))
#endif
        resetEnemiesPending_=true;
    if (showroom_ && resetEnemiesPending_) {
        if (showroomDraftApplied_) {
            try {
                ReplaceShowroomTest(app,showroomSavedAsset_,showroomTestBehavior_);
                showroomDraftApplied_=false;
                showroomTestAssetError_.clear();
            } catch (const std::exception& error) { showroomTestAssetError_=error.what(); }
        }
        app.Dx()->WaitForGPU();
        ResetShowroomEnemies(app); resetEnemiesPending_=false;
        weapons_.ResetPickups();
        throwables_.Reset();
        const auto equipped=player_.CurrentWeapon().Definition();
        player_.EquipWeapon(equipped);
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
        if (weaponEditor_.mode==WeaponEditorMode::TestThrowables && throwables_.Count()>0) player_.SelectThrowable();
#endif
        shotCount_=0; hitCount_=0; lastDamage_=0;
        suppressFireUntilRelease_=true;
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
        debugHistory_.Clear(); debugHistory_.Push(CaptureDebug());
#endif
    }
    dt = std::isfinite(dt) ? std::max(dt, 0.0f) : 0.0f;
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    if (showroom_) {
        if (const auto draft=enemyEditor_.TakeTestRequest()) {
            try {
                ReplaceShowroomTest(app,draft,showroomTestBehavior_);
                showroomDraftApplied_=true; showroomTestAssetError_.clear();
                showEnemyEditor_=false; enemyEditorTest_=true; showTestAssetPanel_=false;
                beforeWeaponTest_=player_.CurrentWeapon();
                if (player_.CurrentWeapon().Definition().id.empty()) {
                    const auto* selection=weaponEditor_.Selected();
                    const auto* weapon=selection ? weapons_.Find(selection->id) : nullptr;
                    if (!weapon) weapon=weapons_.InitialWeapon();
                    if (!weapon && !weapons_.Definitions().empty()) weapon=&weapons_.Definitions().front();
                    if (weapon) EquipWeaponForDebug(*weapon);
                }
                weaponEditor_.mode=WeaponEditorMode::Test;
                camera_.SetAspect(1280.f/720.f);
                for (const auto& point:spawnSystem_.Points()) {
                    if (point.enemyPool.empty() || point.enemyPool.front().id!=kShowroomTestEnemy) continue;
                    const auto start=point.position+yanEngine::Vector3{-5,0,0};
                    const auto* test=enemyDefinitions_.Find(kShowroomTestEnemy);
                    const auto scale=test ? test->VisualScale({2,2,2}) : yanEngine::Vector3{2,2,2};
                    const auto world=yanEngine::Matrix4x4::MakeAffineMatrix(scale,point.rotation,point.position);
                    const auto& bounds=draft->defaults.front().bounds;
                    const auto aim=EnemyPartTransformPoint((bounds.min+bounds.max)*.5f,world);
                    const auto look=aim-start-yanEngine::Vector3{0,player_.Settings().cameraHeight,0};
                    player_.SetStage(&level_.EditCollision(),start,{-std::atan2(look.y,std::hypot(look.x,look.z)),
                        std::atan2(look.x,look.z),0});
                    break;
                }
                player_.RefreshDebug();
                initialCapturePending_=true;
                suppressFireUntilRelease_=true;
                debugPaused_=false;
            } catch (const std::exception& error) { enemyEditor_.ReportError(error.what()); }
        }
        if (weaponEditor_.mode!=WeaponEditorMode::Edit && input.IsKeyTrigger(DIK_ESCAPE)) {
            ClearWeaponEffects();
            if (weaponEditor_.mode==WeaponEditorMode::TestThrowables) {
                throwables_.Reset();
                player_.ReturnToGun();
            }
            weaponEditor_.mode=WeaponEditorMode::Edit;
            showTestAssetPanel_=false;
            if (std::exchange(enemyEditorTest_,false)) showEnemyEditor_=true;
            if (beforeWeaponTest_) player_.RestoreWeaponForDebug(*beforeWeaponTest_);
            beforeWeaponTest_.reset();
            bullets_.Clear(); enemyProjectiles_.Clear(); ClearEnemySpecial(); projectileVisuals_.clear();
            adsBlend_=0; player_.SetLookSensitivityMultiplier(1);
        }
        if (weaponEditor_.mode==WeaponEditorMode::Edit) {
            input.SetCameraControlEnabled(false);
            initialCapturePending_=false;
            ImGui::GetIO().ConfigFlags=(ImGui::GetIO().ConfigFlags & ~kCapturedMouseFlags) | savedMouseFlags_;
            if (showEnemyEditor_) { enemyEditor_.Update(app); return; }
            UpdateWeaponPreview(dt);
            ground_.Update(0);
            return;
        }
        if (weaponEditor_.mode==WeaponEditorMode::Test && input.HasFocus() && input.IsKeyTrigger(DIK_F10) && !ImGui::GetIO().WantTextInput) {
            showTestAssetPanel_=!showTestAssetPanel_;
            initialCapturePending_=!showTestAssetPanel_;
            suppressFireUntilRelease_=true;
        }
        if (showTestAssetPanel_) {
            input.SetCameraControlEnabled(false);
            ImGui::GetIO().ConfigFlags=(ImGui::GetIO().ConfigFlags & ~kCapturedMouseFlags) | savedMouseFlags_;
            return;
        }
    }
#endif
    const bool wasCaptured = input.IsCameraControlEnabled();
    bool viewReady = true;
    bool clickedView = false;
#ifdef USE_IMGUI
    RECT sceneRect{};
    viewReady = app.ImGui()->GetSceneImageRect(sceneRect);
    if (viewReady) input.SetMouseCaptureRect(&sceneRect);
    clickedView = viewReady && app.ImGui()->IsSceneImageHovered() && input.IsLeftMouseTrigger();
#else
    input.SetMouseCaptureRect(nullptr);
    POINT cursor{};
    RECT client{};
    GetCursorPos(&cursor);
    ScreenToClient(app.Win()->GetHwnd(), &cursor);
    GetClientRect(app.Win()->GetHwnd(), &client);
    clickedView = PtInRect(&client, cursor) && input.IsLeftMouseTrigger();
#endif
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    bool typing=false;
#ifdef USE_IMGUI
    typing=ImGui::GetIO().WantTextInput || ImGui::IsAnyItemActive();
#endif
    if (!typing && input.HasFocus() && HandleHotelEscapeKey(app)) return;
    if (!showroom_ && input.HasFocus() && input.IsKeyTrigger(DIK_F1)) {
        debugPaused_=!debugPaused_;
        initialCapturePending_=!debugPaused_;
        suppressFireUntilRelease_=true;
    }
    if (debugPaused_) {
        input.SetCameraControlEnabled(false); initialCapturePending_=false;
#ifdef USE_IMGUI
        ImGui::GetIO().ConfigFlags=(ImGui::GetIO().ConfigFlags & ~kCapturedMouseFlags) | savedMouseFlags_;
#endif
        if (input.HasFocus() && !typing) {
            if (input.IsKeyTrigger(DIK_COMMA)) debugStep_=-1;
            else if (input.IsKeyTrigger(DIK_PERIOD)) debugStep_=1;
        }
        const int step=debugStep_; debugStep_=0;
        if (step<0) {
            if (const auto* state=debugHistory_.Back()) RestoreDebug(app,*state);
            return;
        }
        if (step>0) {
            if (const auto* state=debugHistory_.Forward()) { RestoreDebug(app,*state); return; }
            dt=1.0f/60.0f;
        } else {
            UpdateShutterAudio(false);
            player_.RefreshDebug();
            if (stage_.IsPlaying() && !player_.IsDead()) camera_.UpdateWithLocalRoll(player_.HitCameraRoll());
            ground_.Update(0);
            RefreshEscapeCarVisuals();
            SyncShutterVisuals();
            SyncDoorVisuals();
            for (auto& visual : weaponVisuals_) visual.object->Update(0);
            for (auto& enemy : enemies_) enemy->UpdateVisuals(0);
            SyncProjectileVisuals(app);
            UpdateCrosshairGap(dt);
            return;
        }
    }
#endif
    if (sequenceControlsBlocked || !stage_.IsPlaying() || !viewReady || input.IsKeyTrigger(DIK_ESCAPE)) {
        input.SetCameraControlEnabled(false);
        if (input.IsKeyTrigger(DIK_ESCAPE)) initialCapturePending_ = false;
    }
    else if (initialCapturePending_ || clickedView) {
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
        if (!debugPaused_)
#endif
        {

        input.SetCameraControlEnabled(true);

        if (clickedView && !wasCaptured) {
            suppressFireUntilRelease_ = true;
        }

        initialCapturePending_ = false;
        }
    }
#ifdef USE_IMGUI
    ImGui::GetIO().ConfigFlags = (ImGui::GetIO().ConfigFlags & ~kCapturedMouseFlags) |
        (input.IsCameraControlEnabled() ? kCapturedMouseFlags : savedMouseFlags_);
#endif

    if (!input.IsLeftMousePressed()) {
        suppressFireUntilRelease_ = false;
    }

    // Once started, motion also finishes if the player reaches the Goal early.
    // Debug pause / scene transitions still suspend the entire simulation.
    level_.EditShutters().Update(dt,level_.EditCollision());
    if (stage_.IsPlaying()) {
        UpdateDoors(dt);

        for (const auto& enemy : enemies_) {
            stage_.ObserveEnemy(
                enemy->GetSpawnId(),
                enemy->IsDead());
        }

        player_.PrepareStance(input,dt);
        UpdateADS(input, dt);

        player_.Update(input, dt, true);
        if (HasFatalStageFall()) {
            player_.ApplyDamage(player_.GetHP());
            if (placementTest_) {
                input.SetCameraControlEnabled(false);
                ground_.Update(0);
                SyncDoorVisuals();
                SyncShutterVisuals();
            } else {
                BeginGameOver(app);
                UpdateGameOver(app,0);
            }
            return;
        }

        UpdateStageTransfer();
        if (!showroom_ && stage_.Update(
            dt,
            player_.GetTransform().translate)) {

            if (BeginHotelEscape(app,false)) return;
            OnStageClear(app);
        }
    }

    if (stage_.IsPlaying()) {
        UpdateCombat(app, dt, wasCaptured);
        UpdateCrosshairGap(dt);
    }
    else for (auto& enemy : enemies_) enemy->UpdateVisuals(dt);
    RecycleEnemies();
    // Enter once after combat; subsequent frames bypass combat and goal updates.
    if (player_.IsDead() && !placementTest_) { BeginGameOver(app); UpdateGameOver(app,0); return; }
    ground_.Update(dt);
    RefreshEscapeCarVisuals();
    SyncShutterVisuals();
    SyncDoorVisuals();
    ProcessShutterEvents();
    UpdateShutterAudio(true);

    SyncWeaponVisuals(app);
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    if (dt>0) { ++debugFrame_; debugHistory_.Push(CaptureDebug()); }
#endif
}

bool GameScene::ReturnToTitle(yanEngine::GameApp& app) {
    if (placementTest_ || EscapePlaying()) return false;
    return !stage_.IsPlaying() && app.Scenes().TransitionTo("Title", .5f, .5f);
}

void GameScene::BeginGameOver(yanEngine::GameApp& app) {
    if (gameOver_.Active() || !stage_.IsPlaying() || placementTest_) return;
    ClearWeaponEffects();
    ClearMuzzleLight();
    const auto rotation = player_.CurrentWeapon().Definition().shotEffects ? player_.GetTransform().rotate : camera_.GetRotate();
    const GameOverSequence::DeathContext death{player_.GetTransform(),
        {camera_.GetTranslate(),rotation,camera_.GetFovY()},player_.LastImpactDirection(),player_.Settings().cameraHeight};
    startSequence_.Stop(); sequenceOwnsCamera_=false; sequenceDebugCommand_=0;
    player_.SetMovementEnabled(false); player_.CancelWeaponBurst(); player_.CancelWeaponReload();
    initialCapturePending_=false; suppressFireUntilRelease_=true; adsBlend_=0;
    app.GetInput()->SetCameraControlEnabled(false); app.GetInput()->SetMouseCaptureRect(nullptr);
#ifdef USE_IMGUI
    ImGui::GetIO().ConfigFlags=(ImGui::GetIO().ConfigFlags & ~kCapturedMouseFlags) | savedMouseFlags_;
#endif
    gameOver_.Begin(app.ObjCom(),app.Dx(),&camera_,enemyDefinitions_.Find("normal"),level_.EditPlayerVisual(),death);
    // No more damage, shots, spawn triggers, pickups, stage clock or goal evaluation.
    enemyProjectiles_.Clear(); ClearEnemySpecial(); projectileVisuals_.clear(); bullets_.Clear();
    UpdateShutterAudio(false);
}

bool GameScene::LeaveGameOver(yanEngine::GameApp& app,bool retry) {
    if (!gameOver_.MenuReady() || placementTest_ || app.Scenes().IsTransitioning()) return false;
    if (retry) {
        // Capture the actual stage ID, including editor/test-launched stage02.
        // A fresh scene reloads the saved start position, HP, pool and stage data.
        app.Scenes().Register("GameOverRetry",[id=stageId_,showroom=showroom_] {
            return std::make_unique<GameScene>(showroom,id);
        });
    }
    return app.Scenes().TransitionTo(retry ? "GameOverRetry" : "Title",.5f,.5f);
}

void GameScene::UpdateGameOver(yanEngine::GameApp& app,float dt) {
    auto& input=*app.GetInput(); input.SetCameraControlEnabled(false);
    if (app.Scenes().IsTransitioning() || app.Scenes().Fade().IsActive()) return;
    dt=std::isfinite(dt) ? std::max(0.0f,dt) : 0;
    const float worldDt=gameOver_.WorldDelta(dt);
    if (worldDt>0) for (auto* enemy:enemies_) {
        const auto before=enemy->GetPosition();
        enemy->Update(worldDt,player_.GetTransform().translate,&level_.EditCollision(),player_.Settings().cameraHeight);
        const auto& d=enemy->Definition();
        enemy->SetPosition(EnemyNavigation::ConstrainMotion(level_.EditCollision(),before,enemy->GetPosition(),d.collisionRadius,d.collisionHeight));
    }
    gameOver_.Update(dt,level_.EditCollision(),camera_);
    ground_.Update(0); SyncShutterVisuals(); SyncDoorVisuals();
    RefreshEscapeCarVisuals();
    for (auto* enemy:enemies_) enemy->UpdateVisuals(0);
    for (auto& visual:weaponVisuals_) visual.object->Update(0);
    if (!gameOver_.MenuReady()) return;
    gameOverMenuTime_=gameOver_.MenuElapsed();
    if (const auto choice=UpdateGameOverMenuInput(app,gameOverOverlay_)) LeaveGameOver(app,*choice==0);
}

void GameScene::UpdateClearMenu(yanEngine::GameApp& app) {
    auto& input = *app.GetInput();
    clearOverlay_.SetTitleHovered(false);
    if (!input.HasFocus() || app.Scenes().IsTransitioning()) return;
    RECT rect{};
    bool viewHovered = true;
#ifdef USE_IMGUI
    if (!app.ImGui()->GetSceneImageRect(rect)) return;
    viewHovered = app.ImGui()->IsSceneImageHovered();
    if (ImGui::GetIO().WantTextInput || ImGui::IsAnyItemActive()) return;
#else
    if (!GetClientRect(app.Win()->GetHwnd(), &rect)) return;
    POINT origin{};
    if (!ClientToScreen(app.Win()->GetHwnd(), &origin)) return;
    OffsetRect(&rect, origin.x, origin.y);
#endif
    POINT cursor{};
    const bool validRect = rect.right > rect.left && rect.bottom > rect.top;
    bool hovered = false;
    if (validRect && viewHovered && GetCursorPos(&cursor) && PtInRect(&rect, cursor)) {
        // Scene images and Release windows can be displayed at any size.
        const yanEngine::Vector2 point{
            static_cast<float>(cursor.x-rect.left) * yanEngine::WinApp::kClientWidth / (rect.right-rect.left),
            static_cast<float>(cursor.y-rect.top) * yanEngine::WinApp::kClientHeight / (rect.bottom-rect.top)};
        hovered = clearOverlay_.IsTitleHovered(point);
    }
    clearOverlay_.SetTitleHovered(hovered);
    if (input.IsKeyTrigger(DIK_RETURN) || input.IsKeyTrigger(DIK_NUMPADENTER) ||
        (hovered && input.IsLeftMouseTrigger())) ReturnToTitle(app);
}

void GameScene::OnStageClear(yanEngine::GameApp& app) {
    if (gameOver_.Active() || player_.IsDead()) return;
    ClearWeaponEffects();
    enemyProjectiles_.Clear(); ClearEnemySpecial(); projectileVisuals_.clear(); bullets_.Clear();
    initialCapturePending_ = false;
    app.GetInput()->SetCameraControlEnabled(false);
#ifdef USE_IMGUI
    ImGui::GetIO().ConfigFlags = (ImGui::GetIO().ConfigFlags & ~kCapturedMouseFlags) | savedMouseFlags_;
#endif

    adsBlend_ = 0.0f;

    player_.SetLookSensitivityMultiplier(1.0f);

    camera_.SetFovY(
        kNormalFovDegrees *
        kDegreesToRadians);

    camera_.Update();

    clearOverlay_.SetResult(stage_, static_cast<float>(yanEngine::WinApp::kClientWidth), static_cast<float>(yanEngine::WinApp::kClientHeight));
}


void GameScene::UpdateADS(
    const yanEngine::Input& input,
    float dt)
{
    const auto& definition =
        player_.CurrentWeapon().Definition();

    const bool controls =
        input.IsCameraControlEnabled() &&
        input.HasFocus() &&
        stage_.IsPlaying();

    const bool wantsADS =
        controls &&
        player_.IsCrouched() &&
        !definition.id.empty();

    const float target =
        wantsADS ? 1.0f : 0.0f;

    const float transitionTime =
        std::max(
            0.01f,
            definition.adsTransitionTime);

    const float step =
        dt / transitionTime;

    if (target > adsBlend_) {
        adsBlend_ =
            std::min(target, adsBlend_ + step);
    }
    else if (target < adsBlend_) {
        adsBlend_ =
            std::max(target, adsBlend_ - step);
    }

    const float adsFov =
        definition.id.empty()
        ? kNormalFovDegrees
        : definition.adsFovDegrees;

    const float currentFovDegrees =
        kNormalFovDegrees +
        (adsFov - kNormalFovDegrees) *
        adsBlend_;

    camera_.SetFovY(
        currentFovDegrees *
        kDegreesToRadians);

    const float adsSensitivity =
        definition.id.empty()
        ? 1.0f
        : definition.adsSensitivityMultiplier;

    const float sensitivityMultiplier =
        1.0f +
        (adsSensitivity - 1.0f) *
        adsBlend_;

    player_.SetLookSensitivityMultiplier(
        sensitivityMultiplier);
}

bool GameScene::AllowThrowableInteraction() const {
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    return !(showroom_ && weaponEditor_.mode==WeaponEditorMode::Test);
#else
    return true;
#endif
}

std::optional<AimedPickup> GameScene::FindAimedPickup(bool allowThrowables) const {
    if (IsGameOverDemo()) return std::nullopt;
    const auto& cameraWorld=camera_.GetWorldMatrix().m;
    PickupAim aim(level_.EditCollision(),camera_.GetTranslate(),
        {cameraWorld[2][0],cameraWorld[2][1],cameraWorld[2][2]},pickupRange_);
    for (size_t i=0;i<std::min(weapons_.Pickups().size(),weaponVisuals_.size());++i) {
        const auto& pickup=weapons_.Pickups()[i];
        if (!pickup.visible || pickup.pickedUp) continue;
        const auto* definition=weapons_.PickupDefinition(pickup);
        if (!definition) continue;
        const auto& visual=weaponVisuals_[i];
        if (visual.weaponId!=definition->id) continue;
        // Give thinner models a little more tolerance using their configured resting thickness.
        const auto size=definition->groundModel.collisionSize.value_or(definition->pickupScale*2);
        const float padding=std::clamp(.075f-.25f*std::min({size.x,size.y,size.z}),.025f,.06f);
        aim.Consider({PickupKind::Weapon,i},visual.bounds.value_or(kPickupCubeBounds),
            WeaponPickupWorld(i,*definition),padding);
    }
    if (allowThrowables) throwables_.AddPickupTargets(aim);
    return aim.Target();
}

std::string GameScene::RefreshPickupPrompt(bool allowThrowables) {
    shownPickup_=FindAimedPickup(allowThrowables);
    if (!shownPickup_) return {};
    const auto index=shownPickup_->index;
    const auto& name=shownPickup_->kind==PickupKind::Weapon
        ? weapons_.PickupDefinition(weapons_.Pickups()[index])->displayName
        : throwables_.AvailablePickup(index)->displayName;
    return "E PICK UP - "+name;
}

bool GameScene::HandleInteraction(bool pressed,bool allowThrowables) {
    if (!pressed) return false;
    const auto& feet=player_.GetTransform().translate;
    if (level_.EditShutters().TryInteract(feet) || level_.EditDoors().TryInteract(level_.EditCollision(),feet)) return false;
    const auto target=FindAimedPickup(allowThrowables);
    // The view may have changed since the previous draw. Never substitute another item for its prompt.
    if (!target || (shownPickup_ && shownPickup_!=target)) return false;
    if (target->kind==PickupKind::Weapon)
        return player_.TryPickupWeapon(weapons_,target->index,showroom_);
    if (!throwables_.TryPickupAt(target->index)) return false;
    player_.SelectThrowable();
    return true;
}

yanEngine::Matrix4x4 GameScene::WeaponPickupWorld(size_t index, const WeaponDefinition& definition) const {
    const auto& pickup=weapons_.Pickups()[index];
    const auto& visual=weaponVisuals_[index];
    if (pickup.dropMotion) return PickupModelWorld(definition,visual.bounds,pickup.dropMotion->GroundPose());
    if (visual.spawnPose) return PickupModelWorld(definition,visual.bounds,*visual.spawnPose);
    return yanEngine::Matrix4x4::MakeAffineMatrix(definition.pickupScale,pickup.rotation,pickup.position);
}

void GameScene::SyncWeaponVisuals(yanEngine::GameApp& app) {
    // Keep spare GPU objects for consumed drops/reset/rewind. Reusing a slot
    // updates its transform and appearance instead of leaving a stale ground item.
    while (weaponVisuals_.size()<weapons_.Pickups().size()) {
        auto visual=std::make_unique<yanEngine::Object3d>();
        visual->Initialize(app.ObjCom(),app.Dx()); visual->SetCamera(&camera_);
        visual->SetEnableLighting(1);
        weaponVisuals_.push_back({std::move(visual), {}, std::nullopt, std::nullopt});
    }
    for (size_t i=0;i<weapons_.Pickups().size();++i) {
        const auto& pickup=weapons_.Pickups()[i];
        if (!pickup.visible) continue;
        const auto* definition=weapons_.PickupDefinition(pickup);
        if (!definition) continue;
        auto& visual=weaponVisuals_[i];
        if (visual.weaponId != definition->id) {
            visual.weaponId = definition->id;
            visual.bounds = BindPickupModel(*visual.object, definition->id);
            visual.spawnPose.reset();
        }
        if (!visual.bounds) {
            const auto color = definition->pickupColor;
            visual.object->SetMaterialColor({color.x, color.y, color.z, 1});
        }
        if (!pickup.dropMotion && visual.bounds && !visual.spawnPose)
            visual.spawnPose=PlaceWeaponOnGround(pickup.position,pickup.rotation,level_.EditCollision(),level_.EditPlayerPosition().y);
        visual.object->SetWorldMatrixOverride(WeaponPickupWorld(i,*definition));
        visual.object->Update(0);
    }
}

void GameScene::UpdateEnemySpawns(float dt, bool processTriggers) {
    if (showroom_) return;
    spawnSystem_.Update(dt, player_.GetTransform().translate,
        [&](const EnemySpawnPoint& point, const std::string& source, const std::string& enemyId) {
            const uint64_t id = nextEnemyId_++;
            auto* enemy=enemyPool_.Acquire(enemyId.empty() ? spawnSystem_.SelectEnemyId(point) : enemyId,
                id,source,point.position,point.rotation);
            if (point.pursueOnSpawn) enemy->PursuePlayer(player_.GetTransform().translate);
            enemies_.push_back(enemy);
            return id;
        },
        [&](uint64_t id) {
            for (const auto* enemy : enemies_)
                if (enemy->GetSpawnId() == id) return !enemy->IsDead();
            return false;
        }, processTriggers);
}

void GameScene::ShareEnemyAlerts() {
    if (showroom_ && freezeEnemies_) return;
    // Snapshot direct observers before issuing orders: an alerted ally must not
    // relay a hidden target through a chain of enemies on the same frame.
    std::vector<Enemy*> observers;
    for (auto* enemy:enemies_) if (!enemy->IsDead() && !enemy->IsAttracted() && !enemy->AI().paused && enemy->AI().visible && enemy->AI().hasLastSeen && enemy->SpecialVisionMultiplier()>0)
        observers.push_back(enemy);
    const auto target=player_.GetTransform().translate;
    for (auto* observer:observers) {
        if (!observer->AI().pursuitOrdered) observer->PursuePlayer(target);
        for (auto* ally:enemies_) {
            if (ally==observer || ally->IsDead() || ally->IsAttracted() || ally->AI().paused || ally->AI().pursuitOrdered || ally->SpecialVisionMultiplier()==0) continue;
            if (observer->AI().CanShareAlert(observer->GetPosition(),observer->Definition().collisionHeight,
                ally->GetPosition(),ally->Definition().collisionHeight,&level_.EditCollision())) ally->PursuePlayer(target);
        }
    }
}

float GameScene::ApplyPlayerCombatHit(float damage, const yanEngine::Vector3& direction) {
    const float accepted=player_.ApplyCombatDamage(damage,direction);
    if (accepted>0) {
        lastEnemyDamage_=accepted;
        playerDamagedFlash_=.35f;
    }
    return accepted;
}

#include "GameScene.EnemySpecial.inl"

void GameScene::HandleThrow(bool pressed,const yanEngine::Matrix4x4& aimWorld) {
    if (!pressed || !player_.IsThrowableSelected() || !throwables_.Throw(aimWorld)) return;
    if (throwables_.Count()==0) {
        player_.ReturnToGun();
        // Do not fire an automatic gun with the click that consumed the last item.
        suppressFireUntilRelease_=true;
        SyncWeaponEffects();
    }
}

void GameScene::UpdateCombat(yanEngine::GameApp& app, float dt, bool wasCaptured) {
    yanEngine::Input& input = *app.GetInput();
    weapons_.UpdateDrops(dt, &level_.EditCollision());
    const auto& weapon = player_.CurrentWeapon();
    const bool controls = !IsGameOverDemo() && wasCaptured && input.IsCameraControlEnabled() && input.HasFocus();
    const bool allowThrowables=AllowThrowableInteraction();
    // E takes precedence over cycling. Only captured gameplay consumes wheel
    // steps; editing, menus, transitions and focus loss cannot switch equipment.
    const bool interact=controls && input.IsKeyTrigger(DIK_E);
    bool switched=HandleInteraction(interact,allowThrowables);
    if (controls && !interact) {
        const int direction=int(input.IsKeyTrigger(DIK_DOWN))-int(input.IsKeyTrigger(DIK_UP));
        switched=player_.CycleEquipment(direction ? direction : -input.MouseWheelSteps(),
            allowThrowables && throwables_.Count()>0);
    }
    if (switched && input.IsLeftMousePressed()) suppressFireUntilRelease_=true;
    SyncWeaponEffects();
    const bool allowFire=controls && !switched && !suppressFireUntilRelease_;
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    const bool cancelBurst = !debugPaused_;
#else
    const bool cancelBurst = true;
#endif
    const bool throwing=allowThrowables && player_.IsThrowableSelected();
    const bool hasShotEffects=!throwing && weapon.Definition().shotEffects.has_value();
    const auto aimWorld = hasShotEffects ?
        yanEngine::Matrix4x4::MakeAffineMatrix({1, 1, 1}, player_.GetTransform().rotate, camera_.GetTranslate()) :
        camera_.GetWorldMatrix();
    WeaponShotTimes shotTimes;
    const int32_t weaponShots = player_.UpdateShooting(input, switched ? 0.0f : dt,
        allowFire, controls && !switched, cancelBurst && !switched, &shotTimes);
    UpdateCrosshairKick(dt, shotTimes);
    std::array<yanEngine::Vector3, std::tuple_size_v<decltype(shotTimes.elapsed)>> muzzlePositions;
    const auto& tracer = weapon.Definition().tracer;
    const auto tracerMuzzles = std::span(muzzlePositions).first(
        hasShotEffects && tracer && tracer->enabled ? shotTimes.count : 0);
    if (hasShotEffects) UpdateWeaponEffects(dt, shotTimes, tracerMuzzles);
    UpdateEnemySpawns(dt);
    // One position per frame is enough even for bursts or multiple pellets.
    // Use feet rather than eye height so grounded shots can be investigated.
    if (weaponShots>0 && (!showroom_ || !freezeEnemies_)) {
        const auto source=player_.GetTransform().translate;
        for (auto* enemy:enemies_) enemy->HearSound(source);
    }
    AdvanceSpecialCombat(input,dt,controls);
    throwables_.Update(dt,level_.EditCollision(),enemies_);
    HandleThrow(throwing && allowFire && input.IsLeftMouseTrigger(),aimWorld);
    player_.AdvanceHitReaction(dt);
    // Apply the reaction before world objects cache their view matrices, but after
    // capturing the unshaken aim. Hits received this tick shake from the next tick.
    const float hitRoll=player_.HitCameraRoll();
    if (hitRoll!=0 && !player_.IsDead()) camera_.UpdateWithLocalRoll(hitRoll);
    playerDamagedFlash_ = std::max(0.0f, playerDamagedFlash_-dt);
    yanEngine::Vector3 projectileDirection{};
    constexpr bool firstHitOnly=true;
    const float projectileDamage=stageLoaded_ ? UpdateStageProjectiles(
        enemyProjectiles_,dt,player_.GetTransform().translate,level_.EditCollision(),&projectileDirection,firstHitOnly) :
        enemyProjectiles_.Update(dt,player_.GetTransform().translate,firstHitOnly);
    ApplyPlayerCombatHit(projectileDamage,projectileDirection);
    // Symmetric XZ separation from a snapshot; dead bodies and alarm props
    // do not push living enemies. Chain contacts are bounded by the fall state.
    auto& collision=level_.EditCollision();
    std::vector<yanEngine::Vector3> correction(enemies_.size());
    if (!showroom_ || !freezeEnemies_) for (size_t i=0;i<enemies_.size();++i) for(size_t j=i+1;j<enemies_.size();++j) {
        auto& a=*enemies_[i]; auto& b=*enemies_[j];
        if (a.IsDead() || b.IsDead() || a.Definition().special.alarmObject || b.Definition().special.alarmObject) continue;
        if (enemies_[i]->GetPosition().y+enemies_[i]->Definition().collisionHeight<=enemies_[j]->GetPosition().y+.01f ||
            enemies_[j]->GetPosition().y+enemies_[j]->Definition().collisionHeight<=enemies_[i]->GetPosition().y+.01f) continue;
        const auto offset=EnemySeparationOffset(enemies_[i]->GetPosition(),enemies_[i]->Definition().collisionRadius,
            enemies_[j]->GetPosition(),enemies_[j]->Definition().collisionRadius,dt);
        correction[i]=correction[i]+offset; correction[j]=correction[j]-offset;
        const auto pair=b.GetPosition()-a.GetPosition();
        const float dist=std::hypot(pair.x,pair.z);
        if (dist<1e-4f || dist>a.Definition().collisionRadius+b.Definition().collisionRadius+.04f) continue;
        const auto heading=SpecialXZ(pair);
        if (!SpecialLine(collision,a.GetPosition()+SpecialVec{0,.5f,0},b.GetPosition()+SpecialVec{0,.5f,0}))
            continue;
        if (a.IsKnockedDown()) a.TryChainKnockdown(b,heading);
        else if (b.IsKnockedDown()) b.TryChainKnockdown(a,heading*-1.f);
        else {
            const auto va=SpecialForward(a)*a.AI().currentSpeed;
            const auto vb=SpecialForward(b)*b.AI().currentSpeed;
            const float closing=StageDot(va-vb,heading);
            if (closing<2.8f) continue; // Brush-by and standing overlap aren't heavy impacts.
            const float forwardA=StageDot(va,heading), forwardB=-StageDot(vb,heading);
            if (forwardA>forwardB)
                b.TryKnockdown(closing*a.Definition().knockdown.contactImpact,heading);
            else a.TryKnockdown(closing*b.Definition().knockdown.contactImpact,heading*-1.f);
        }
    }
    std::vector<float> enemyDamage(enemies_.size());
    std::vector<uint8_t> scriptedAttack(enemies_.size());
    // Share the route search work across the crowd instead of finishing every detour in one frame.
    constexpr int32_t routeNodesPerFrame=1024;
    const int32_t alive=static_cast<int32_t>(std::count_if(enemies_.begin(),enemies_.end(),[](const Enemy* enemy) { return !enemy->IsDead(); }));
    const int32_t navigationBudget=std::max(1,routeNodesPerFrame/std::max(1,alive));
    for(size_t i=0;i<enemies_.size();++i) {
        if (showroom_ && freezeEnemies_) { enemies_[i]->UpdateVisuals(dt); continue; }
        const auto previous=enemies_[i]->GetPosition();
        const auto& definition=enemies_[i]->Definition();
        const auto separated=EnemyNavigation::ConstrainMotion(level_.EditCollision(),previous,previous+correction[i],definition.collisionRadius,definition.collisionHeight);
        enemies_[i]->SetPosition(separated);
        const auto effect=throwables_.EffectFor(*enemies_[i]);
        float speed=effect.speedMultiplier;
        if (const auto it=specialWorld_.states.find(enemies_[i]->GetSpawnId());
            it!=specialWorld_.states.end() && it->second.fluidSlowTime>0) speed*=.7f;
        auto& unit=*enemies_[i];
        if (definition.special.alarmObject) { unit.UpdateVisuals(dt); continue; }
        if (!effect.attraction || definition.special.kind==SpecialKind::None)
            scriptedAttack[i]=UpdateEnemySpecial(unit,dt,speed);
        auto damage=unit.Update(dt,player_.GetTransform().translate,&level_.EditCollision(),
            player_.Settings().cameraHeight,navigationBudget,speed,effect.attraction);
        if (!scriptedAttack[i]) enemyDamage[i]=damage;
        const auto desired=enemies_[i]->GetPosition();
        if (!enemies_[i]->IsDead() && (desired.x!=separated.x || desired.y!=separated.y || desired.z!=separated.z)) {
            const auto constrained=EnemyNavigation::ConstrainMotion(level_.EditCollision(),separated,desired,definition.collisionRadius,definition.collisionHeight);
            if (constrained.x!=desired.x || constrained.y!=desired.y || constrained.z!=desired.z) {
                enemies_[i]->SetPosition(constrained);
                enemies_[i]->UpdateVisuals(0);
            }
        }
    }
    ShareEnemyAlerts();
    // Only bullets already in flight advance this frame. New shots start at the muzzle
    // and cannot damage anything until a subsequent movement sweep reaches it.
    // 既存の弾を先に進め、新しい弾の命中判定は次の移動から行う。
    UpdatePlayerBullets(dt);
    if (weaponShots > 0) {
        const auto entry = muzzleWeaponScales_.find(weapon.Definition().id);
        const auto scales = entry != muzzleWeaponScales_.end() ? entry->second : MuzzleWeaponScales{};
        if (!hasShotEffects) StartMuzzleLight(scales.light);
        const auto muzzle = !hasShotEffects ? ResolveMuzzleAnchor(kSmokeHipOffset).position : yanEngine::Vector3{};
        for (int32_t shot=0; shot<weaponShots; ++shot) {
            ++shotCount_;
            BulletShotPose shotPose;
            const auto visualMuzzle = tracerMuzzles.empty() ? std::nullopt :
                std::optional<yanEngine::Vector3>{tracerMuzzles[shot]};
            bullets_.Spawn(weapon.Definition(),aimWorld,adsBlend_,pelletRandom_,level_.EditCollision(),enemies_,{},
                &shotPose, visualMuzzle);
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
            if (shot == 0 && showMuzzleDirections_) muzzleShotPoseDebug_ = shotPose;
#endif
            if (!hasShotEffects) EmitMuzzleSmoke(muzzle, shotPose.direction, scales.smoke, scales.verticalSmoke);
        }
    }
    for(size_t i=0;i<enemies_.size();++i) {
        if (enemies_[i]->IsDead() || scriptedAttack[i] || (showroom_ && freezeEnemies_)) continue;
        if (enemies_[i]->Definition().IsRanged() && enemies_[i]->PendingAttackCount()>0) {
            auto projectile=MakeEnemyProjectile(enemies_[i]->Definition(),
                enemies_[i]->GetPosition()+yanEngine::Vector3{0,1.2f,0},player_.GetTransform().translate);
            projectile.damage*=enemies_[i]->AttackDamageMultiplier();
            enemyProjectiles_.Spawn(projectile);
            enemies_[i]->ConfirmAttack(0);
            enemyAttackCount_+=enemies_[i]->PendingAttackCount();
        }
        if (enemyDamage[i]<=0) continue;
        const auto attempts=enemies_[i]->PendingAttackCount();
        // A long tick can contain multiple attacks by one enemy; only one can land.
        const float damagePerHit=enemyDamage[i]/static_cast<float>(std::max(1u,attempts));
        const float accepted=ApplyPlayerCombatHit(damagePerHit,player_.GetTransform().translate-enemies_[i]->GetPosition());
        enemies_[i]->ConfirmAttack(accepted);
        enemyAttackCount_+=attempts;
    }
    UpdateShooterAlarms(dt);
    for (const auto& enemy : enemies_) stage_.ObserveEnemy(enemy->GetSpawnId(), enemy->IsDead());
    SyncProjectileVisuals(app);
}

void GameScene::UpdatePlayerBullets(float dt) {
    bullets_.Update(dt,level_.EditCollision(),enemies_,[this](const BulletEnemyImpact& impact) { OnBulletImpact(impact); },
        {},{},[this](const Bullet& bullet,const BulletHit& hit) {
            if (bullet.damage<=0) return;
            for (const auto& mesh : level_.EditRemovableMeshes()) {
                if (!mesh.breakOnBullet || mesh.colliderIndex!=hit.colliderIndex) continue;
                level_.EditCollision().colliders[mesh.colliderIndex].enabled=false;
                SyncRemovableMeshVisuals();
                break;
            }
        });
}

void GameScene::OnBulletImpact(const BulletEnemyImpact& impact) {
    ++hitCount_;
    lastHitPart_=impact.part; lastHitPartName_=impact.partName;
    lastHitEnemy_=static_cast<int32_t>(impact.enemyIndex);
    lastDamage_=impact.result.damage;
    if (!impact.result.explosion) return;
    const auto& blast=*impact.result.explosion;
    const float blastDamage=EnemyExplosionDamage(blast,player_.GetTransform().translate,.4f,1.8f);
    ApplyPlayerCombatHit(blastDamage,player_.GetTransform().translate-blast.center);
    for (size_t i=0;i<enemies_.size();++i)
        if (i!=impact.enemyIndex) enemies_[i]->ApplyExplosionDamage(blast);
}
bool GameScene::HasObjectBloomTargets() const {
    if (!stage_.IsPlaying() || gameOver_.Active() || EscapePlaying() || escapeMode_ == EscapeMode::Results ||
        sequenceOwnsCamera_) return false;
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    if (showroom_ && (showEnemyEditor_ || weaponEditor_.mode == WeaponEditorMode::Edit)) return false;
#endif
    return bullets_.HasTracers();
}

void GameScene::DrawPostEffectTargets(yanEngine::GameApp& app) {
    if (!app.Scenes().IsTransitioning()) bullets_.DrawTracers(level_.EditCollision());
}

void GameScene::DrawRender(yanEngine::GameApp& app) {
    reloadRig_.Reset();
    SyncWeaponEffects();
    auto* particles = yanEngine::ParticleManager::GetInstance();
    const auto dt = std::exchange(particleDeltaTime_, 0.0f);
    AdvanceMuzzleSmoke(dt);
    particles->Update(dt, camera_);
    app.Render()->SetDeathPostEffect(gameOver_.PostEffect());
    if (!gameOver_.Active()) app.Render()->ApplyViewPostPreview();
    if (gameOver_.Active() || EscapePlaying() || escapeMode_ == EscapeMode::Results || app.Scenes().IsTransitioning()) {
        ClearWeaponEffects();
        ClearMuzzleLight();
    }
    if (escapeMode_==EscapeMode::Results) return;
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    if (showroom_ && showEnemyEditor_) {
        ClearMuzzleLight();
        enemyEditor_.DrawPreview();
        return;
    }
#endif
    PrepareStageLighting();
    const yanEngine::Object3dCommon::ScopedLightingEnvironment environment(*app.ObjCom(), stageLight_);
    const yanEngine::Object3dCommon::ScopedLocalLight muzzleLight(*app.ObjCom(), PrepareMuzzleLight());
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    if (showroom_ && weaponEditor_.mode==WeaponEditorMode::Edit) {
        if (weaponEditor_.GroundPreview() && weaponPreviewFloor_) weaponPreviewFloor_->Draw();
        if (const auto* draft=weaponEditor_.Selected(); draft && weaponPreview_) {
            if (!weaponEditor_.GroundPreview() && weaponPreviewBounds_ && draft->reloadMotion &&
                ValidateWeaponReloadMotion(*draft).empty() && ValidateWeaponViewModel(*draft->shotEffects).empty()) {
                const auto base=WeaponViewWorld(*draft->shotEffects,WeaponRecoilPose{},camera_.GetWorldMatrix());
                reloadRig_.Draw(app,*weaponPreview_,camera_,*draft->reloadMotion,base,
                    weaponEditor_.ReloadPreviewPlayback(*draft),weaponEditor_.ArmProfileId());
            } else {
                weaponPreview_->SetHiddenMeshes({});
                weaponPreview_->Draw();
            }
        }
        return;
    }
#endif
    ground_.Draw();
    if (stageLoaded_) DrawCeilingLamps(app);
    if (EscapePlaying()) for (auto& road:escapeRoad_) road->Draw();
    if (escapeCar_) escapeCar_->Draw();
    for (const auto& wheel:escapeCarWheels_) wheel.visual->Draw();
    gameOver_.Draw();
    if (sequenceOwnsCamera_ && startPlayerVisual_) {
        const auto delta=camera_.GetTranslate()-player_.EyePosition();
        // Hide before the near plane enters the temporary head/body.
        if (delta.x*delta.x+delta.y*delta.y+delta.z*delta.z>.85f*.85f) startPlayerVisual_->Draw();
    }
    for (auto& shutter : shutterVisuals_) { shutter.model->Draw(); shutter.lamp->Draw(); }
    for (auto& door : doorVisuals_) door->Draw();
    if (EscapePlaying()) {
        for (const auto& entry:escapeEnemies_) entry.enemy->Draw(false);
        return;
    }
    for (size_t i=0; i<weapons_.Pickups().size() && i<weaponVisuals_.size(); ++i)
        if (weapons_.Pickups()[i].visible) weaponVisuals_[i].object->Draw();
    if (gameOver_.EnemiesVisible())
        for(auto& enemy : enemies_) enemy->Draw(!showroom_ || showEnemyMarkers_,gameOver_.Active() ? .16f : 0);
    for(auto& visual : projectileVisuals_) visual->Draw();
    for (size_t i=0;i<activeFluidVisuals_;++i) fluidVisuals_[i]->Draw();
    if (!gameOver_.Active() && !player_.IsDead() && stage_.IsPlaying() && !sequenceOwnsCamera_) {
        if (!player_.IsThrowableSelected() && player_.CurrentWeapon().Definition().shotEffects) DrawWeaponEffects(app);
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
        else if (showroom_ && weaponEditor_.mode==WeaponEditorMode::Test) DrawWeaponTestModel();
#endif
    }
    // Draw projectiles once they are in flight.
    bullets_.Draw(BulletManager::VisualStyle::FirstPerson);
    // 半透明の爆発球は不透明な敵・弾の後に描き、Releaseでも範囲を見せる。
    if (gameOver_.EnemiesVisible())
        for (auto& enemy : enemies_) enemy->DrawExplosion();
    if (!gameOver_.Active()) {
        SyncThrowableVisuals(app);
        for (size_t i=0;i<throwableDrawList_.size();++i) throwableVisuals_[i]->Draw();
        particles->Draw(app.Dx()->GetCommandList());
    }
}

yanEngine::Matrix4x4 GameScene::DrawHeldWeapon(yanEngine::GameApp& app, const yanEngine::Matrix4x4& world) {
    const auto& weapon = player_.CurrentWeapon().Definition();
    if (weapon.id != heldWeaponVisualId_) {
        heldWeaponVisualId_ = weapon.id;
        const auto path = WeaponModelPath(weapon.id);
        if (path.empty()) {
            heldWeaponVisual_.reset();
        } else {
            if (!heldWeaponVisual_) {
                heldWeaponVisual_ = std::make_unique<yanEngine::Object3d>();
                heldWeaponVisual_->Initialize(app.ObjCom(), app.Dx());
                heldWeaponVisual_->SetCamera(&camera_);
                heldWeaponVisual_->SetEnableLighting(1);
                heldWeaponVisual_->SetShininess(36);
            }
            heldWeaponVisual_->SetModel(path);
        }
    }
    if (!heldWeaponVisual_ || !heldWeaponVisual_->GetModel()) return world;
    if (weapon.reloadMotion) {
        std::string_view profile=weapons_.ArmProfileId();
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
        if (showroom_ && weaponEditor_.mode==WeaponEditorMode::Test) profile=weaponEditor_.ArmProfileId();
#endif
        return reloadRig_.Draw(app,*heldWeaponVisual_,camera_,*weapon.reloadMotion,
            world,player_.CurrentWeapon().ReloadPlayback(),profile);
    }
    heldWeaponVisual_->SetHiddenMeshes({});
    heldWeaponVisual_->SetWorldMatrixOverride(world);
    heldWeaponVisual_->Update(0);
    heldWeaponVisual_->Draw();
    return world;
}

void GameScene::SyncThrowableVisuals(yanEngine::GameApp& app) {
    const bool held=player_.IsThrowableSelected() && !player_.IsDead() && stage_.IsPlaying() &&
        !sequenceOwnsCamera_ && AllowThrowableInteraction();
    throwables_.CollectVisuals(throwableDrawList_,held);
    if (throwableDrawList_.empty()) return;
    if (!throwableModel_) {
        yanEngine::Model::ModelData geometry;
        geometry.materials.push_back({"resources/white1x1.png"});
        yanEngine::Model::MeshData mesh;
        mesh.vertices=yanEngine::geometryGenerator::GenerateSphereTriList(24,12,1.0f);
        mesh.indexCount=static_cast<uint32_t>(mesh.vertices.size());
        geometry.indices.resize(mesh.indexCount);
        for (uint32_t i=0;i<mesh.indexCount;++i) geometry.indices[i]=i;
        geometry.meshes.push_back(std::move(mesh));
        geometry.rootNode.meshIndices.push_back(0);
        throwableModelCommon_.Initialize(app.Dx());
        throwableModel_=std::make_unique<yanEngine::Model>();
        throwableModel_->InitializeFromModelData(&throwableModelCommon_,geometry);
    }
    while (throwableVisuals_.size()<throwableDrawList_.size()) {
        auto visual=std::make_unique<yanEngine::Object3d>();
        visual->Initialize(app.ObjCom(),app.Dx()); visual->SetCamera(&camera_);
        throwableVisuals_.push_back(std::move(visual));
    }
    for (size_t i=0;i<throwableDrawList_.size();++i) {
        const auto& entry=throwableDrawList_[i];
        auto& visual=*throwableVisuals_[i];
        // Pooled slots can switch between pickup, flight, hand and translucent FX.
        if (entry.modelPath) {
            auto* model=yanEngine::ModelManager::GetInstance()->FindModel(entry.modelPath);
            if (!model) visual.SetModel(entry.modelPath);
            else if (visual.GetModel()!=model) visual.SetModel(model);
        } else visual.SetModel(throwableModel_.get());
        visual.SetEnableLighting(entry.modelPath ? 1 : 0);
        visual.SetShininess(28);
        auto world=yanEngine::Matrix4x4::MakeAffineMatrix(entry.scale,entry.rotation,entry.position);
        if (entry.cameraLocal) world=yanEngine::Matrix4x4::Multiply(world,camera_.GetWorldMatrix());
        visual.SetWorldMatrixOverride(world);
        visual.SetMaterialColor({entry.color.x,entry.color.y,entry.color.z,entry.opacity});
        visual.SetBlendMode(entry.opacity<1 ? yanEngine::Object3dCommon::BlendMode::Normal
            : yanEngine::Object3dCommon::BlendMode::None);
        visual.Update(0);
    }
}


#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
void GameScene::EquipWeaponForDebug(const WeaponDefinition& definition) {
    if (IsGameOverDemo()) return;
    player_.EquipWeapon(definition);
    suppressFireUntilRelease_ = true;
}
#endif

void GameScene::DrawImGui(yanEngine::GameApp& app) {
    if (EscapePlaying()) {
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)

        if (escapeMode_ == EscapeMode::Preview &&
            ImGui::Begin("Hotel Escape Diagnostics"))
        {
            if (!escapeDiagnosticSamples_.empty()) {
                const auto& s = escapeDiagnosticSamples_.back();

                ImGui::Text("Time: %.3f s", s.time);

                ImGui::Text("FPS (estimated): %.1f",
                    s.frameMs > 0 ? 1000.0 / s.frameMs : 0.0);

                ImGui::Text("Frame Interval: %.2f ms", s.frameMs);
                ImGui::Text("Simulation DT: %.2f ms", s.simulationMs);

                ImGui::Separator();

                ImGui::Text("Car Speed: %.2f m/s", s.carSpeed);

                if (s.cameraCut)
                    ImGui::TextUnformatted("Camera: CUT");
                else
                    ImGui::Text("Camera Speed: %.2f m/s",
                        s.cameraSpeed);

                if (s.impact > 0)
                    ImGui::Text("Enemy Impact: %d", s.impact);
            }

            ImGui::End();
        }
   

        if (ImGui::Begin("Spawn System") && ImGui::Button("Restart Stage")) RequestChangeScene(SceneName());
        ImGui::End();
#endif
        return;
    }
    app.Render()->DrawViewPostEffectsImGui(gameOver_.settings.post.doubleVision,gameOver_.settings.post.impactBlur);
    if (gameOver_.Active()) return;
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    if (showroom_) {
        if (showEnemyEditor_) enemyEditor_.DrawUI(app,showEnemyEditor_);
        else {
            DrawWeaponWorkspace(app);
            DrawLightingEditor();
            DrawMuzzleLightingDebug(app);
        }
        return;
    }
    ImGui::BeginDisabled(sequenceOwnsCamera_);
    DrawDebugTools(app);
    ImGui::EndDisabled();
    if (showroom_) DrawShowroomTools(app);
#endif
#ifdef USE_IMGUI
    ImGui::Begin("FPS Controls");
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    if (!showroom_ && ImGui::CollapsingHeader("Start Camera Sequence")) {
        ImGui::Checkbox("Enable start sequence",&startSequenceEnabled_);
        if (!level_.EditCameraWarning().empty()) ImGui::TextWrapped("%s",level_.EditCameraWarning().c_str());
        ImGui::BeginDisabled(!startSequenceEnabled_);
        if (ImGui::Button(sequenceOwnsCamera_ ? "Restart Sequence" : "Play Sequence")) sequenceDebugCommand_=1;
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Stop Sequence")) sequenceDebugCommand_=2;
        ImGui::Text("%s | %.3f / %.3f s | point %zu",sequenceOwnsCamera_ ? (sequenceWaiting_ ? "Waiting for fade" : "Playing") : "Stopped",
            startSequence_.Elapsed(),startSequence_.Duration(),startSequence_.PointIndex());
        if (!startSequence_.Definition().points.empty())
            ImGui::Text("Point ID: %s",startSequence_.Definition().points[startSequence_.PointIndex()].id.c_str());
        const auto p=camera_.GetTranslate(),r=camera_.GetRotate();
        ImGui::Text("Camera %.3f %.3f %.3f | rotation %.3f %.3f %.3f | FOV %.2f deg",p.x,p.y,p.z,r.x,r.y,r.z,camera_.GetFovY()/kDegreesToRadians);
        ImGui::TextUnformatted("Space: skip. Gameplay / HUD suspended during sequence.");
    }
#endif
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)

    if (!showroom_ && level_.EditHotelEscape())
    {
        ImGui::Checkbox(
            "High Fixed Escape Camera (K preview)",
            &debugFixedEscapeCamera_
        );
    }

    if (ImGui::Button(showroom_ ? "Return to Game" : "Open Showroom")) RequestChangeScene(showroom_ ? "Game" : "Showroom");
    ImGui::SameLine();
    if (ImGui::Button(stageId_=="stage03" ? "Open Stage01" : "Open Hotel (Stage03)"))
        RequestChangeScene(stageId_=="stage03" ? "Game" : "Stage03");
    if (stageId_!="stage04" && ImGui::Button("Open Upper Hotel (Stage04)")) RequestChangeScene("Stage04");
#endif
    if (!spawnSystem_.Error().empty()) ImGui::TextWrapped("Spawn configuration error: %s", spawnSystem_.Error().c_str());
    const bool captured = app.GetInput()->IsCameraControlEnabled();
    ImGui::TextUnformatted(!stage_.IsPlaying() ? "Stage cleared. Gameplay stopped; debug controls remain available." :
        captured ? "WASD: walk | Mouse: look | LMB: fire | ESC: release" : "Click the Scene image to resume FPS controls.");
    ImGui::Text("Shot Count: %llu | Hit Count: %llu", shotCount_, hitCount_);
    ImGui::Text("Last Hit Enemy: %d | Last Hit Part: %s", lastHitEnemy_, lastHitPartName_.c_str());
    ImGui::Text("Last Damage: %.0f (actual HP lost)", lastDamage_);

    const auto alive=std::count_if(enemies_.begin(),enemies_.end(),[](const auto& e){return !e->IsDead();});
    ImGui::Text("Enemy Count: %zu | Alive: %d", enemies_.size(), static_cast<int>(alive));
    DrawEnemyPoolStats();
    ImGui::Text("Last Enemy Attack: %s | Attack Count: %llu | Last Damage: %.0f",
        playerDamagedFlash_>0 ? "HIT / Player Damaged!" : "-", enemyAttackCount_, lastEnemyDamage_);
    const auto& transform = player_.GetTransform();
    ImGui::Text("Position: %.2f, %.2f, %.2f", transform.translate.x, transform.translate.y, transform.translate.z);
    ImGui::Text("Yaw / Pitch: %.1f / %.1f deg", transform.rotate.y * 57.2957795f, transform.rotate.x * 57.2957795f);
    ImGui::BeginDisabled(captured || sequenceOwnsCamera_);
    if (ImGui::Button("Reset Player HP (Debug)")) player_.ResetHPForDebug();
    auto settings = player_.Settings();
    ImGui::SliderFloat("Eye height", &settings.cameraHeight, 0.5f, 2.5f);
    ImGui::SliderFloat("Move speed", &settings.moveSpeed, 0.5f, 15.0f);
    ImGui::SliderFloat("Crouch eye ratio", &settings.crouchEyeRatio, .4f, 1.0f);
    ImGui::SliderFloat("Crouch collider height", &settings.crouchHeight, .65f, 1.8f);
    ImGui::SliderFloat("Crouch speed multiplier", &settings.crouchSpeedMultiplier, .1f, 1.0f);
    ImGui::SliderFloat("Crouch transition (sec)", &settings.crouchTransitionTime, .05f, .5f);
    ImGui::SliderFloat("Jump height", &settings.jumpHeight, .15f, 1.5f);
    player_.ConfigureMovement(settings);
    ImGui::Text("Crouched: %s | Grounded: %s | Vertical speed: %.2f",player_.IsCrouched()?"yes":"no",player_.IsGrounded()?"yes":"no",player_.VerticalSpeed());
    ImGui::Text("Eye / collider height: %.2f / %.2f",player_.CurrentEyeHeight(),player_.ColliderHeight());
    for (const auto& enemy : enemies_)
        ImGui::Text("%s | %s | %s", enemy->GetId().c_str(), EnemyTypeName(enemy->Definition().type), enemy->GetSpawnTriggerId().c_str());
    ImGui::Text("Enemy Projectiles: %zu", enemyProjectiles_.Projectiles().size());
    const auto selectedLabel=enemies_.empty() ? std::string("No Enemy") : enemies_[static_cast<size_t>(selectedEnemy_)]->GetId();
    if (ImGui::BeginCombo("Selected Enemy", selectedLabel.c_str())) {
        for(int32_t i=0;i<static_cast<int>(enemies_.size());++i) {
            const auto& label=enemies_[static_cast<size_t>(i)]->GetId();
            if (ImGui::Selectable(label.c_str(), selectedEnemy_==i)) selectedEnemy_=i;
        }
        ImGui::EndCombo();
    }
    if (!enemies_.empty()) {
        ImGui::Text("Source: %s", enemies_[static_cast<size_t>(selectedEnemy_)]->GetSpawnTriggerId().c_str());
        enemies_[static_cast<size_t>(selectedEnemy_)]->DrawImGui();
    }
    ImGui::EndDisabled();
    ImGui::End();
    RECT sceneRect{};
    if(!showroom_ && app.ImGui()->GetSceneImageRect(sceneRect))
        for (size_t i=0; i<enemies_.size(); ++i) enemies_[i]->DrawPartDebug(camera_.GetViewProjectionMatrix(),
        {static_cast<float>(sceneRect.left),static_cast<float>(sceneRect.top)},
        {static_cast<float>(sceneRect.right),static_cast<float>(sceneRect.bottom)}, false, false, i != static_cast<size_t>(selectedEnemy_));
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    ImGui::Begin("Weapon System");
    if (ImGui::Button(EditorLang::LabelWeaponEditor())) weaponEditor_.visible=true;
    ImGui::SameLine();
    DrawLightingEditorButton();
    const auto& weapon = player_.CurrentWeapon();
    if (ImGui::CollapsingHeader(EditorLang::LabelMuzzleFlash())) {
        DrawMuzzleEffectSettings(weapon.Definition());
    }
    ImGui::BeginDisabled(captured || !stage_.IsPlaying() || weapons_.Definitions().empty());
    const auto& equipped = weapon.Definition();
    if (ImGui::BeginCombo("Equip Weapon (Debug)", equipped.id.empty() ? "No weapon" : equipped.displayName.c_str())) {
        for (const auto& candidate : weapons_.Definitions()) {
            const bool selected = candidate.id == weapon.Definition().id;
            const auto label = candidate.displayName + " (" + candidate.id + ")";
            if (ImGui::Selectable(label.c_str(), selected)) {
                EquipWeaponForDebug(candidate);
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    ImGui::TextUnformatted("ESC to select. Equipping resets ammo, reload, burst and cooldown.");
    const auto& definition = weapon.Definition();
    ImGui::Text("Current: %s (%s)",definition.displayName.c_str(),definition.id.c_str());
    ImGui::Text("Type: %s | Slot: %s | Rarity: %d/5",definition.type.c_str(),WeaponSlotName(definition.slot),definition.rarity);
    if (weapon.InfiniteReserveAmmo()) ImGui::Text("Magazine: %d / %d | Reserve: INF",weapon.Magazine(),definition.magazineSize);
    else ImGui::Text("Magazine: %d / %d | Reserve: %d / %d",weapon.Magazine(),definition.magazineSize,weapon.Reserve(),definition.maxReserveAmmo);
    ImGui::Text("Damage/pellet: %.1f | Range: %.1f | Interval: %.2f",definition.damage,definition.range,definition.fireInterval);
    ImGui::Text("Bullet speed: %.1f | Lifetime: %.2f | Active: %zu",definition.bulletSpeed,definition.bulletLifeTime,bullets_.Count());
  
    const float rpm =
        definition.fireInterval > 0.0f
        ? 60.0f / definition.fireInterval
        : 0.0f;

    ImGui::Text(
        "Fire Mode: %s | RPM: %.0f",
        WeaponFireModeName(definition.fireMode),
        rpm);

    ImGui::Text(
        "Crouch ADS Blend: %.2f | Crouch FOV: %.1f",
        adsBlend_,
        definition.adsFovDegrees);

    ImGui::Text(
        "Spread Stand / Crouch: %.2f / %.2f",
        definition.hipSpreadDegrees,
        definition.adsSpreadDegrees);
    
    ImGui::Text(
        "Pellets: %d | Cooldown: %.2f",
        definition.pelletCount,
        weapon.Cooldown());

    ImGui::Text("Reload: %s | Remaining: %.2f / %.2f",weapon.Reloading()?"yes":"no",weapon.ReloadRemaining(),definition.reloadTime);
    ImGui::Text("Reload Mode: %s | State: %s",WeaponReloadModeName(definition.reloadMode),WeaponReloadStateName(weapon.ReloadState()));
    ImGui::Text("Reload start / round / end: %.2f / %.2f / %.2f | Interrupt: %s",
        definition.reloadStartTime,definition.reloadPerRoundTime,definition.reloadEndTime,definition.reloadCanInterrupt?"yes":"no");
    ImGui::Text("Ammo per shot: %d | Burst remaining: %d | Next burst shot: %.2f",definition.ammoPerShot,weapon.BurstRemaining(),weapon.BurstTimer());
    ImGui::Text("Burst count / interval: %d / %.2f",definition.burstCount,definition.burstInterval);
    ImGui::TextUnformatted("LMB: Fire / reload at 0 rounds | Ctrl: Crouch | Space: Jump | E: aimed pickup | R: Reload");
    ImGui::SliderFloat("Pickup range (m)",&pickupRange_,.5f,6.f,"%.2f",ImGuiSliderFlags_AlwaysClamp);
    if (!weapons_.Error().empty()) ImGui::TextWrapped("Config error: %s",weapons_.Error().c_str());
    auto randomSettings = weaponSeedOverride_.value_or(weapons_.Settings());
    bool seedChanged = ImGui::Checkbox("Use Fixed Seed (next restart)",&randomSettings.useFixedSeed);
    seedChanged |= ImGui::InputScalar("Seed (next restart)",ImGuiDataType_U32,&randomSettings.seed);
    if (seedChanged) weaponSeedOverride_ = randomSettings;
    if (ImGui::Button("Use JSON seed settings next restart")) weaponSeedOverride_.reset();
    ImGui::Text("This stage seed: %u",weapons_.ActualSeed());
    for (size_t i=0; i<weapons_.Points().size(); ++i) {
        const auto& point = weapons_.Points()[i];
        if (!ImGui::TreeNode(point.id.c_str())) continue;
        ImGui::Text("Position: %.1f, %.1f, %.1f",point.position.x,point.position.y,point.position.z);
        ImGui::Text("Filter: %s | Rarity: %d-%d",point.filter.slot ? WeaponSlotName(*point.filter.slot) : "Any",point.filter.minRarity,point.filter.maxRarity);
        for (const auto& type : point.filter.types) ImGui::BulletText("Allowed type: %s",type.c_str());
        for (const auto& candidate : point.weaponPool) ImGui::BulletText("%s (weight %.1f)",candidate.id.c_str(),candidate.weight);
        const auto& pickup = weapons_.Pickups()[i];
        ImGui::Text("Selected: %s | %s %s",pickup.weaponId.c_str(),pickup.pickedUp?"Picked up":"Available",
            shownPickup_==AimedPickup{PickupKind::Weapon,i} ? "[aimed]":"");
        ImGui::TreePop();
    }
    ImGui::End();
    if (const auto saved=weaponEditor_.Draw(weapons_,LevelPath(),!captured && stage_.IsPlaying(),
                                           {},{},{},{},DrawWeaponAssetThumbnail)) {
        // Historical definitions must not be restored by the timeline after a save.
        debugHistory_.Clear();
        const auto equipId=saved->empty() ? player_.CurrentWeapon().Definition().id : *saved;
        if (!saved->empty() || !weapons_.Find(equipId)) {
            const auto* next=weapons_.Find(equipId);
            if (!next) next=weapons_.InitialWeapon();
            if (next) EquipWeaponForDebug(*next);
            else player_.UnequipWeapon();
        } else player_.ApplyWeaponReloadSettings(*weapons_.Find(equipId));
        SyncWeaponVisuals(app);
    }
    if (!showroom_) {
    ImGui::Begin("Stage Progress");
    ImGui::Text("Stage State: %s", stage_.IsPlaying() ? "Playing" : "Cleared");
    ImGui::Text("%s: %s", stage_.IsPlaying() ? "Elapsed Time" : "Clear Time", StageProgress::FormatTime(stage_.Time()).c_str());
    ImGui::Text("Defeated: %zu", stage_.DefeatedCount());
    if (!stage_.Error().empty()) ImGui::TextWrapped("Goal configuration error: %s", stage_.Error().c_str());
    if (stage_.Goals().empty()) ImGui::TextUnformatted("No goals configured (spawn-only level).");
    ImGui::Checkbox("Show Goal boxes", &showGoalDebug_);
    for (const auto& goal : stage_.Goals()) {
        const auto delta = player_.GetTransform().translate - goal.position;
        ImGui::Text("GOAL: %s | Distance: %.1f | Activated: %s", goal.id.c_str(),
            std::sqrt(delta.x*delta.x+delta.y*delta.y+delta.z*delta.z), goal.activated ? "true" : "false");
    }
    if (ImGui::Button("Restart Stage")) RequestChangeScene(SceneName());
    ImGui::BeginDisabled(!stage_.IsPlaying() || captured || sequenceOwnsCamera_);
    if (ImGui::TreeNode("Test positions (debug teleport)")) {
        const auto moveTo = [&](const std::string& id, const yanEngine::Vector3& position) {
            if (ImGui::Button(("Move to " + id).c_str()))
                player_.SetPositionForDebug({position.x,level_.EditCollision().playerGravity ? position.y : player_.GetTransform().translate.y,position.z});
        };
        for (const auto& trigger : spawnSystem_.Triggers()) moveTo(trigger.id, trigger.position);
        for (const auto& goal : stage_.Goals()) moveTo(goal.id, goal.position);
        for (const auto& point : weapons_.Points()) moveTo(point.id, point.position);
        ImGui::TreePop();
    }
    ImGui::EndDisabled();
    ImGui::End();
    ImGui::Begin("敵の出現設定###Spawn System");
    if (!stage_.IsPlaying()) ImGui::TextUnformatted("ステージクリア: 出現処理は停止中です。");
    ImGui::Checkbox("トリガー・出現地点・接続線を表示", &showSpawnDebug_);
    ImGui::Text("ステージ: %s（再起動で再読込）",LevelPath().c_str());
    for (const auto& trigger : spawnSystem_.Triggers()) {
        if (!ImGui::TreeNode(trigger.id.c_str())) continue;
        size_t alive = 0;
        for (const auto& enemy : enemies_)
            if (enemy->GetSpawnTriggerId() == trigger.id && !enemy->IsDead()) ++alive;
        ImGui::Text("状態: %s", trigger.active ? "実行中" : trigger.activated ? "起動済み" : "未起動");
        if (trigger.groupId.empty()) {
            ImGui::Text("旧共有設定: 出現 %d / %d | 生存 %zu / %d", trigger.spawned, trigger.spawnCount, alive, trigger.maxAlive);
            ImGui::Text("次の出現: %.2f 秒 %s", std::max(0.0, trigger.nextSpawn),
                trigger.active && alive >= static_cast<size_t>(trigger.maxAlive) ? "（空き待ち）" : "");
            ImGui::Text("間隔: %.2f | 初回待機: %.2f", trigger.spawnInterval, trigger.initialDelay);
            ImGui::Text("地点の選択: %s", trigger.selection == SpawnPointSelection::Random ? "ランダム" : "順番");
        } else {
            ImGui::Text("起動グループ: %s | 起動遅延: %.2f 秒", trigger.groupId.c_str(), trigger.initialDelay);
        }
        ImGui::Text("一度だけ起動: %s", trigger.oneShot ? "はい" : "いいえ");
        for (const auto& id : trigger.spawnPointIds) ImGui::BulletText("%s", id.c_str());
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("時刻指定の出現グループ")) {
        ImGui::Text("経過時間: %.2f 秒", spawnSystem_.ElapsedTime());
        for (const auto& group : spawnSystem_.Groups()) {
            if (!ImGui::TreeNode(group.id.c_str())) continue;
            ImGui::Text("方式: %s | 開始: %.2f", group.mode == SpawnMode::Simultaneous ? "同時出現" : "順次出現", group.startTime);
            if (group.mode == SpawnMode::Sequential) ImGui::Text("間隔: %.2f 秒", group.interval);
            ImGui::Text("出現済み: %zu / %zu", group.spawned, group.enemies.size());
            for (const auto& entry : group.enemies) ImGui::BulletText("%s / %s", entry.enemyId.c_str(), entry.spawnPointId.c_str());
            ImGui::TreePop();
        }
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("敵出現地点")) {
        for (const auto& point : spawnSystem_.Points()) {
            if (!ImGui::TreeNode(point.id.c_str())) continue;
            ImGui::Text("位置: (%.1f, %.1f, %.1f)", point.position.x, point.position.y, point.position.z);
            if (point.activation == SpawnActivation::Legacy) ImGui::TextUnformatted("旧形式: トリガー共有設定・時刻指定グループを使用");
            else {
                size_t alive = 0;
                for (const auto* enemy : enemies_)
                    if (enemy->GetSpawnTriggerId() == point.id && !enemy->IsDead()) ++alive;
                ImGui::Text("起動: %s | 敵: %s", point.activation == SpawnActivation::StageStart ? "ステージ開始時" :
                    point.activation == SpawnActivation::OnTrigger ? "トリガー起動" : "手動・外部イベント",
                    point.enemyComposition.empty() ? point.enemyId.c_str() : "種類ごとの体数");
                for (const auto& entry : point.enemyComposition) ImGui::BulletText("%s: %d 体", entry.enemyId.c_str(), entry.count);
                ImGui::Text("方式: %s | 出現 %d / %d | 生存 %zu / %d", point.mode == SpawnMode::Sequential ? "順次出現" : "同時出現",
                    point.spawned, point.spawnCount, alive, point.maxAlive);
                ImGui::Text("状態: %s | 初回待機 %.2f 秒", point.active ? "実行中" : point.activated ? "完了" : "未起動", point.initialDelay);
                if (point.active) ImGui::Text("次の出現まで: %.2f 秒 %s", std::max(0.0, point.nextSpawn - spawnSystem_.ElapsedTime()),
                    alive >= static_cast<size_t>(point.maxAlive) ? "（空き待ち）" : "");
                if (point.activation == SpawnActivation::OnTrigger) ImGui::Text("グループID: %s", point.groupId.c_str());
            }
            ImGui::TreePop();
        }
        ImGui::TreePop();
    }
    ImGui::Checkbox("Show Stage Colliders", &showStageColliders_);
    for (const auto& shutter : level_.EditShutters().shutters) {
        ImGui::PushID(shutter.definition.id.c_str());
        ImGui::Text("Shutter: %s | %s | %.1f%% | %.2f / %.2f s",shutter.definition.id.c_str(),
            shutter.state==ShutterState::Closed ? "Closed" : shutter.state==ShutterState::Opening ? "Opening" : "Open",
            shutter.Progress()*100,shutter.elapsedTime,shutter.definition.openDuration);
        if (!captured && ImGui::Button("Teleport to shutter switch")) {
            const auto position=shutter.definition.buttonPosition+yanEngine::Vector3{1.75f,-1.25f,.5f};
            const auto target=(shutter.definition.closedPosition+shutter.definition.buttonPosition)*.5f;
            player_.SetStage(&level_.EditCollision(),position,{0,std::atan2(target.x-position.x,target.z-position.z),0});
            player_.RefreshDebug(); SyncShutterVisuals(); SyncDoorVisuals(); suppressFireUntilRelease_=true;
        }
        ImGui::PopID();
    }
    ImGui::End();
    }
    DrawLightingEditor();
    DrawMuzzleLightingDebug(app);
    if ((showSpawnDebug_ || showGoalDebug_ || showStageColliders_) && app.ImGui()->GetSceneImageRect(sceneRect))
        DrawEnemySpawnDebug(spawnSystem_, camera_.GetViewProjectionMatrix(),
            {static_cast<float>(sceneRect.left),static_cast<float>(sceneRect.top)},
            {static_cast<float>(sceneRect.right),static_cast<float>(sceneRect.bottom)},
            !showroom_ && showSpawnDebug_, !showroom_ && showGoalDebug_ ? &stage_.Goals() : nullptr, showStageColliders_ ? &level_.EditCollision().colliders : nullptr);
#endif
#else
    (void)app;
#endif
}

float GameScene::CrosshairTargetGap() const {
    const auto& weapon = player_.CurrentWeapon().Definition();
    if (player_.IsThrowableSelected() || weapon.id.empty()) {
        const float crouch = player_.CrouchBlend();
        const float easedCrouch = crouch * crouch * (3.0f - 2.0f * crouch);
        return std::lerp(crosshairSettings_.unarmedGapPixels, 0.0f, easedCrouch);
    }

    const float halfAngle = WeaponSpreadHalfAngleDegrees(weapon, adsBlend_);
    if (!std::isfinite(halfAngle) || halfAngle <= 0.0f) return crosshairSettings_.minGapPixels;

    // A ray on the cone edge has y/z = tan(halfAngle). Convert its vertical
    // NDC radius to the full pixel diameter using the gameplay projection.
    const float projectionY = camera_.GetProjectionMatrix().m[1][1];
    const float gap = std::tan(halfAngle * kDegreesToRadians) * projectionY *
        yanEngine::WinApp::kClientHeight * crosshairSettings_.spreadScale;
    return std::clamp(gap, crosshairSettings_.minGapPixels, crosshairSettings_.maxGapPixels);
}

void GameScene::UpdateCrosshairGap(float dt) {
    const float blend = 1.0f - std::exp2(-dt / crosshairSettings_.responseHalfLifeSeconds);
    crosshairGap_ = std::lerp(crosshairGap_, CrosshairTargetGap(), blend);
}

float GameScene::CrosshairShotGap() const {
    return crosshairShotEquipRevision_ == player_.WeaponEquipRevision() ? crosshairShotGap_ : 0.0f;
}

void GameScene::UpdateCrosshairKick(float dt, const WeaponShotTimes& shots) {
    crosshairShotGap_ = AdvanceWeaponCrosshairKick(CrosshairShotGap(),
        player_.CurrentWeapon().Definition().crosshairKick, dt, shots);
    crosshairShotEquipRevision_ = player_.WeaponEquipRevision();
}

void GameScene::DrawOverlay2D(yanEngine::GameApp&) {
    shownPickup_.reset();
    if (sequenceOwnsCamera_) return;
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    if (showroom_ && weaponEditor_.mode==WeaponEditorMode::Edit) return;
#endif
    const auto view = yanEngine::Matrix4x4::MakeIdentity4x4();
    const auto projection = yanEngine::Matrix4x4::MakeOrthographicMatrix(0.0f, 0.0f,
        static_cast<float>(yanEngine::WinApp::kClientWidth), static_cast<float>(yanEngine::WinApp::kClientHeight), 0.0f, 100.0f);
    if (EscapePlaying() || escapeMode_==EscapeMode::Results) {
        DrawEscapeFade(view,projection);
        if (EscapePlaying()) return;
    }
    if (gameOver_.Active()) {
        gameOverOverlay_.Draw(view,projection,gameOver_.MenuReady(),gameOverMenuTime_);
        gameOverVision_.Draw(gameOver_.Vision(),gameOver_.settings.eyelidCurve);
        return;
    }
    if (!stage_.IsPlaying()) {
        clearOverlay_.Draw(view, projection);
        return;
    }
    yanEngine::Vector2 crosshair{yanEngine::WinApp::kClientWidth * .5f, yanEngine::WinApp::kClientHeight * .5f};
    if (!player_.IsThrowableSelected() && player_.CurrentWeapon().Definition().shotEffects) {
        const auto& aim = player_.GetTransform().rotate;
        const auto aimRotation = yanEngine::Matrix4x4::RotateXYZ(aim.x, aim.y, aim.z);
        const auto aimPoint = StagePoint({0, 0, 1}, aimRotation) + camera_.GetTranslate();
        const auto cameraPoint = StagePoint(aimPoint, camera_.GetViewMatrix());
        if (cameraPoint.z > .001f) {
            const auto& perspective = camera_.GetProjectionMatrix();
            crosshair.x *= 1 + cameraPoint.x * perspective.m[0][0] / cameraPoint.z;
            crosshair.y *= 1 - cameraPoint.y * perspective.m[1][1] / cameraPoint.z;
        }
    }
    const float armOffset = (crosshairGap_ + CrosshairShotGap() + crosshairSettings_.armLengthPixels) * 0.5f;
    crosshairLeft_.SetPosition({crosshair.x - armOffset, crosshair.y});
    crosshairRight_.SetPosition({crosshair.x + armOffset, crosshair.y});
    crosshairUp_.SetPosition({crosshair.x, crosshair.y - armOffset});
    crosshairDown_.SetPosition({crosshair.x, crosshair.y + armOffset});
    for (yanEngine::Sprite* sprite : {&crosshairLeft_, &crosshairRight_, &crosshairUp_, &crosshairDown_}) {
        sprite->Update(view, projection);
        sprite->Draw();
    }
    // Refresh here so debug rewind, HP reset and weapon changes appear even while paused.
    const auto closed=level_.EditShutters().Nearest(player_.GetTransform().translate);
    const auto door=closed ? std::nullopt : level_.EditDoors().Nearest(level_.EditCollision(),player_.GetTransform().translate);
    std::string interactionPrompt;
    const bool allowThrowables=AllowThrowableInteraction();
    if (door) interactionPrompt=level_.EditDoors().doors[*door].targetOpen ? "E CLOSE" : "E OPEN";
    else if (!closed) interactionPrompt=RefreshPickupPrompt(allowThrowables);
    const auto* item=allowThrowables && throwables_.Count()>0 ? throwables_.Equipped() : nullptr;
    gameHUD_.SetFastStatus(player_.FastFluidObscure(),specialWorld_.escapePresses,specialWorld_.escapeTarget);
    gameHUD_.Update(player_,static_cast<float>(yanEngine::WinApp::kClientWidth),
        static_cast<float>(yanEngine::WinApp::kClientHeight),interactionPrompt,item ? item->displayName : std::string_view{},item ? throwables_.Count() : 0);
    gameHUD_.Draw(view, projection);
    const auto nearby=closed ? closed : level_.EditShutters().Nearest(player_.GetTransform().translate,false);
    if (nearby) {
        const auto state=level_.EditShutters().shutters[*nearby].state;
        const float row=state==ShutterState::Closed ? 0.0f : state==ShutterState::Opening ? 1.0f : 2.0f;
        shutterPrompt_.SetTextureTopLeft({0,row*64});
        shutterPrompt_.Update(view,projection); shutterPrompt_.Draw();
    }
}

void GameScene::SyncProjectileVisuals(yanEngine::GameApp& app) {
    const auto& projectiles=enemyProjectiles_.Projectiles();
    while (projectileVisuals_.size()<projectiles.size()) {
        auto visual=std::make_unique<yanEngine::Object3d>();
        visual->Initialize(app.ObjCom(),app.Dx()); visual->SetCamera(&camera_);
        visual->SetModel("cube/cube.obj"); visual->SetTexture("resources/white1x1.png");
        visual->SetEnableLighting(0); projectileVisuals_.push_back(std::move(visual));
    }
    projectileVisuals_.resize(projectiles.size());
    for (size_t i=0;i<projectiles.size();++i) {
        const auto& p=projectiles[i]; auto& visual=*projectileVisuals_[i];
        visual.SetTranslate(p.position); visual.SetScale({p.radius,p.radius,p.radius});
        visual.SetMaterialColor(p.type==EnemyProjectileType::Bomb ? yanEngine::Vector4{1,.3f,.05f,1} : yanEngine::Vector4{0,1,1,1});
        visual.Update(0);
    }
    activeFluidVisuals_=specialWorld_.drops.size();
    while (fluidVisuals_.size()<activeFluidVisuals_) {
        auto visual=std::make_unique<yanEngine::Object3d>();
        visual->Initialize(app.ObjCom(),app.Dx()); visual->SetCamera(&camera_);
        visual->SetModel("cube/cube.obj"); visual->SetTexture("resources/white1x1.png");
        visual->SetEnableLighting(0); fluidVisuals_.push_back(std::move(visual));
    }
    for (size_t i=0;i<activeFluidVisuals_;++i) {
        const auto& d=specialWorld_.drops[i]; auto& visual=*fluidVisuals_[i];
        const float size=.055f+.11f*std::clamp(d.time/.6f,0.f,1.f);
        visual.SetTranslate(d.position); visual.SetScale({size,size*1.35f,size});
        visual.SetRotate({d.time*7.f,static_cast<float>(i)*1.2f,d.time*9.f});
        visual.SetMaterialColor({.40f,.61f,.21f,1});
        visual.Update(0);
    }
}

#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
GameScene::DebugFrame GameScene::CaptureDebug() const {
    DebugFrame state;
    state.freezeEnemies=freezeEnemies_;
    state.player=player_.CaptureDebug();
    for (const auto& enemy : enemies_) state.enemies.push_back(enemy->CaptureDebug());
    state.bullets=bullets_.Capture();
    state.finishedTracers=bullets_.CaptureFinishedTracers();
    state.projectiles=enemyProjectiles_; state.spawns=spawnSystem_; state.weapons=weapons_; state.stage=stage_;
    state.throwables=throwables_.GetState();
    state.special=specialWorld_;
    state.shutters=level_.EditShutters();
    state.doors=level_.EditDoors();
    state.transferUsed=transferUsed_;
    for (const auto& mesh : level_.EditRemovableMeshes())
        state.meshesIntact.push_back(level_.EditCollision().colliders[mesh.colliderIndex].enabled);
    state.pelletRandom=pelletRandom_; state.nextEnemy=nextEnemyId_; state.frame=debugFrame_;
    state.shots=shotCount_; state.hits=hitCount_; state.attacks=enemyAttackCount_;
    state.selectedEnemy=selectedEnemy_; state.lastHitEnemy=lastHitEnemy_; state.lastHitPart=lastHitPart_; state.lastHitPartName=lastHitPartName_;
    state.ads=adsBlend_; state.fov=camera_.GetFovY(); state.lastDamage=lastDamage_;
    state.crosshairGap=crosshairGap_;
    state.crosshairShotGap=CrosshairShotGap();
    state.lastEnemyDamage=lastEnemyDamage_; state.playerFlash=playerDamagedFlash_;
    return state;
}
void GameScene::RestoreDebug(yanEngine::GameApp& app,const DebugFrame& state) {
    freezeEnemies_=state.freezeEnemies;
    app.Dx()->WaitForGPU();
    enemyPool_.ReleaseAll(); enemies_.clear();
    for (const auto& saved:state.enemies) {
        auto* enemy=enemyPool_.Acquire(saved.definition.id,saved.spawnId,saved.trigger,saved.position,saved.rotation);
        enemy->RestoreDebug(saved);
        enemies_.push_back(enemy);
    }
    player_.RestoreDebug(state.player); camera_.SetFovY(state.fov);
    camera_.UpdateWithLocalRoll(state.stage.IsPlaying() && !player_.IsDead() ? player_.HitCameraRoll() : 0);
    bullets_.Restore(state.bullets,state.finishedTracers);
    enemyProjectiles_=state.projectiles; spawnSystem_=state.spawns; weapons_=state.weapons; stage_=state.stage;
    throwables_.Restore(state.throwables);
    specialWorld_=state.special;
    if (escapeMode_==EscapeMode::Results && stage_.IsPlaying()) {
        escapeMode_=EscapeMode::Idle;
        PositionEscapeCar(0);
    }
    level_.EditShutters()=state.shutters; level_.EditShutters().Sync(level_.EditCollision());
    level_.EditDoors()=state.doors; level_.EditDoors().Sync(level_.EditCollision());
    transferUsed_=state.transferUsed;
    for (size_t i=0;i<level_.EditRemovableMeshes().size();++i)
        level_.EditCollision().colliders[level_.EditRemovableMeshes()[i].colliderIndex].enabled=state.meshesIntact[i];
    SyncRemovableMeshVisuals();
    SyncDoorVisuals();
    SyncShutterVisuals(); UpdateShutterAudio(false);
    pelletRandom_=state.pelletRandom; nextEnemyId_=state.nextEnemy; debugFrame_=state.frame;
    shotCount_=state.shots; hitCount_=state.hits; enemyAttackCount_=state.attacks;
    selectedEnemy_=state.selectedEnemy; lastHitEnemy_=state.lastHitEnemy; lastHitPart_=state.lastHitPart; lastHitPartName_=state.lastHitPartName;
    adsBlend_=state.ads; lastDamage_=state.lastDamage; lastEnemyDamage_=state.lastEnemyDamage; playerDamagedFlash_=state.playerFlash;
    crosshairGap_=state.crosshairGap;
    crosshairShotGap_=state.crosshairShotGap;
    crosshairShotEquipRevision_=player_.WeaponEquipRevision();
    for (auto& enemy : enemies_) enemy->UpdateVisuals(0);
    SyncWeaponVisuals(app);
    SyncProjectileVisuals(app);
    if (!stage_.IsPlaying()) clearOverlay_.SetResult(stage_,static_cast<float>(yanEngine::WinApp::kClientWidth),static_cast<float>(yanEngine::WinApp::kClientHeight));
    suppressFireUntilRelease_=true;
}
#endif

#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
namespace {
bool DrawJsonNumbers(nlohmann::json& value,const std::string& label) {
    bool changed=false;
    ImGui::PushID(label.c_str());
    if (value.is_object() || value.is_array()) {
        std::string title=label;
        if (value.is_object() && value.contains("id") && value["id"].is_string()) title+=" : "+value["id"].get<std::string>();
        if (ImGui::TreeNode(title.c_str())) {
            for (auto it=value.begin();it!=value.end();++it) {
                const auto key=value.is_object() ? it.key() : std::to_string(std::distance(value.begin(),it));
                changed=DrawJsonNumbers(it.value(),key)||changed;
            }
            ImGui::TreePop();
        }
    } else if (value.is_boolean()) {
        bool number=value.get<bool>();
        if (ImGui::Checkbox(label.c_str(),&number)) { value=number; changed=true; }
    } else if (value.is_number()) {
        auto number=value.get<double>();
        if (ImGui::InputDouble(label.c_str(),&number,0,0,"%.6f") && std::isfinite(number)) {
            DebugJsonEditor::SetNumber(value,number); changed=true;
        }
    } else if (value.is_string()) ImGui::TextWrapped("%s: %s",label.c_str(),value.get_ref<const std::string&>().c_str());
    ImGui::PopID();
    return changed;
}
}
void GameScene::DrawDebugTools(yanEngine::GameApp& app) {
    ImGui::Begin("FPS Debug Tools");
    yanEngine::storage::DrawManagerButton();
    if (ImGui::Button(debugPaused_ ? "Resume (F1)" : "Pause (F1)")) {
        debugPaused_=!debugPaused_; initialCapturePending_=!debugPaused_; suppressFireUntilRelease_=true;
        if (debugPaused_) {
            app.GetInput()->SetCameraControlEnabled(false);
            ImGui::GetIO().ConfigFlags=(ImGui::GetIO().ConfigFlags & ~kCapturedMouseFlags) | savedMouseFlags_;
        }
    }
    ImGui::Text("Frame: %llu | History: %zu / %zu",static_cast<unsigned long long>(debugFrame_),
        debugHistory_.Size() ? debugHistory_.Cursor()+1 : 0,debugHistory_.Size());
    ImGui::TextUnformatted("F1: pause/resume + mouse | ,: back | .: forward (1/60 sec at newest)");
    ImGui::BeginDisabled(!debugPaused_);
    if (ImGui::Button("Back (,)")) debugStep_=-1;
    ImGui::SameLine();
    if (ImGui::Button("Forward (.)")) debugStep_=1;
    ImGui::TextUnformatted("Last 300 frames. Resume after rewind starts a new branch.");
    ImGui::Separator();
    const std::string levelPath=LevelPath();
    const std::array<std::string,3> files{"resources/Data/enemies.json","resources/Data/weapons.json",levelPath};
    if (debugJson_.path.empty()) debugJson_.Open(files[static_cast<size_t>(debugJsonSelection_)]);
    ImGui::BeginDisabled(debugJson_.dirty);
    int selection=debugJsonSelection_;
    if (ImGui::Combo("JSON File",&selection,"Enemies\0Weapons\0Stage\0"))
        if (debugJson_.Open(files[static_cast<size_t>(selection)])) debugJsonSelection_=selection;
    ImGui::EndDisabled();
    ImGui::TextWrapped("%s%s",debugJson_.path.c_str(),debugJson_.dirty ? " (unsaved)" : "");
    ImGui::TextWrapped("Numeric/boolean fields only. Save validates, backs up the file, then restarts paused. Blender Export overwrites Stage JSON edits.");
    if (ImGui::Button("Reload JSON / Discard edits")) debugJson_.Open(files[static_cast<size_t>(debugJsonSelection_)]);
    ImGui::SameLine();
    if (ImGui::Button("Validate, Save & Restart")) {
        const auto validate=[&](const std::string& temporary) -> std::string {
            const auto enemyPath=debugJsonSelection_==0 ? temporary : files[0];
            const auto weaponPath=debugJsonSelection_==1 ? temporary : files[1];
            const auto stagePath=debugJsonSelection_==2 ? temporary : files[2];
            EnemyDefinitions definitions; if (!definitions.Load(enemyPath,ReadEnemyModel)) return definitions.Error();
            EnemySpawnSystem spawns; if (!spawns.Load(stagePath,definitions)) return spawns.Error();
            WeaponSystem weapons; if (!weapons.Load(weaponPath,stagePath,weaponSeedOverride_)) return weapons.Error();
            StageProgress progress; if (!progress.LoadGoals(stagePath)) return progress.Error();
            if (stageLoaded_) {
                StageLoader level; if (!level.Load(stagePath) || !level.ValidateAssets()) return level.Error();
            }
            return {};
        };
        if (debugJson_.Save(validate)) { debugPauseOnEnter_=true; RequestChangeScene(SceneName()); }
    }
    if (!debugJson_.error.empty()) ImGui::TextWrapped(EditorLang::TextErrorS(),debugJson_.error.c_str());
    if (ImGui::BeginChild("Numeric JSON",ImVec2(0,300),true))
        debugJson_.dirty=DrawJsonNumbers(debugJson_.document,"Document")||debugJson_.dirty;
    ImGui::EndChild();
    ImGui::EndDisabled();
    ImGui::End();
}
#elif defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
void GameScene::DrawDebugTools(yanEngine::GameApp&) {}
#endif

void GameScene::RecycleEnemies() {
    Enemy* selected=selectedEnemy_>=0 && static_cast<size_t>(selectedEnemy_)<enemies_.size() ? enemies_[selectedEnemy_] : nullptr;
    Enemy* last=lastHitEnemy_>=0 && static_cast<size_t>(lastHitEnemy_)<enemies_.size() ? enemies_[lastHitEnemy_] : nullptr;
    std::erase_if(enemies_,[&](Enemy* enemy) {
        if (!enemy->CanReturnToPool()) return false;
        stage_.ObserveEnemy(enemy->GetSpawnId(),true);
        return enemyPool_.Release(enemy);
    });
    const auto index=[&](Enemy* enemy,int32_t fallback) {
        const auto found=std::find(enemies_.begin(),enemies_.end(),enemy);
        return found==enemies_.end() ? fallback : static_cast<int32_t>(found-enemies_.begin());
    };
    selectedEnemy_=index(selected,0); lastHitEnemy_=index(last,-1);
}
void GameScene::DrawEnemyPoolStats() {
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    ImGui::Text("Enemy Pool | Active: %zu | Inactive: %zu | Capacity: %zu | Runtime Allocations: %zu",
        enemyPool_.Active(),enemyPool_.Inactive(),enemyPool_.Capacity(),enemyPool_.RuntimeAllocations());
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Runtime Allocations counts Enemy slots created after prewarm (including rewind overflow), not all CPU allocations.");
#endif
}
void GameScene::ReplaceShowroomTest(yanEngine::GameApp& app,const std::shared_ptr<const EnemyAsset>& asset,const std::string& behavior) {
    const auto* behaviorDefinition=enemyDefinitions_.Find(behavior);
    if (!behaviorDefinition) throw std::runtime_error("Unknown Showroom enemyDefinition: "+behavior);
    auto definition=*behaviorDefinition;
    definition.id=kShowroomTestEnemy;
    definition.displayName="Normal Test";
    definition.partAsset=asset;
    definition.hpMultiplier=1;
    definition.typeMarker.enabled=false;
    if (const auto* test=enemyDefinitions_.Find(kShowroomTestEnemy))
        definition.visualScaleMultiplier=test->visualScaleMultiplier;
    const auto& points=spawnSystem_.Points();
    const auto point=std::find_if(points.begin(),points.end(),[](const auto& p) {
        return !p.enemyPool.empty() && p.enemyPool.front().id==kShowroomTestEnemy;
    });
    if (point==points.end()) throw std::runtime_error("Normal Test spawn point is missing from Showroom.");
    const auto current=std::find_if(enemies_.begin(),enemies_.end(),[](const auto* enemy) {
        return enemy->Definition().id==kShowroomTestEnemy;
    });
    const auto index=static_cast<size_t>(current-enemies_.begin());
    const bool newSpawn=current==enemies_.end();
    EnemyPool::ReplacementSpawn spawn{newSpawn ? nextEnemyId_ : (*current)->GetSpawnId(),
        point->id,point->position,point->rotation};
    if (newSpawn) enemies_.reserve(enemies_.size()+1);
    app.Dx()->WaitForGPU();
    auto* target=enemyPool_.ReplaceDefinition(definition,&spawn);
    if (newSpawn) { enemies_.push_back(target); ++nextEnemyId_; }
    else enemies_[index]=target;
    bullets_.Clear();
    lastHitEnemy_=-1; lastHitPart_=EnemyPartType::None; lastHitPartName_="None";
    shotCount_=0; hitCount_=0; lastDamage_=0;
    suppressFireUntilRelease_=true;
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    debugHistory_.Clear();
#endif
}

bool GameScene::LoadShowroomTestConfig(yanEngine::GameApp& app,const std::filesystem::path& config) {
    try {
        std::ifstream input(config);
        if (!input) throw std::runtime_error("Cannot open "+EnemyPathText(config));
        const auto data=nlohmann::json::parse(input);
        auto behavior=data.value("enemyDefinition",std::string("normal"));
        auto path=EnemyUtf8Path(ResolveEnemyResource(data.at("enemyAsset").get<std::string>(),config));
        const auto asset=EnemyAsset::Load(path,ReadEnemyModel);
        ReplaceShowroomTest(app,asset,behavior);
        showroomSavedAsset_=asset;
        showroomTestBehavior_=std::move(behavior);
        showroomTestAsset_=std::move(path);
        showroomDraftApplied_=false;
        showroomTestAssetError_.clear();
        return true;
    } catch (const std::exception& error) { showroomTestAssetError_=error.what(); return false; }
}

bool GameScene::ApplyShowroomTestAsset(yanEngine::GameApp& app,const std::filesystem::path& path) {
    try {
        auto selected=path;
        const auto asset=EnemyAsset::Load(path,ReadEnemyModel);
        ReplaceShowroomTest(app,asset,showroomTestBehavior_);
        showroomSavedAsset_=asset;
        showroomTestAsset_=std::move(selected);
        showroomDraftApplied_=false;
        showroomTestAssetError_.clear();
        return true;
    } catch (const std::exception& error) { showroomTestAssetError_=error.what(); return false; }
}

void GameScene::ResetShowroomEnemies(yanEngine::GameApp& app) {
    (void)app;
    ClearWeaponEffects();
    ClearMuzzleSmoke();
    ClearMuzzleLight();
    enemyPool_.ReleaseAll();
    enemies_.clear(); enemyProjectiles_.Clear(); ClearEnemySpecial(); projectileVisuals_.clear(); bullets_.Clear();
    nextEnemyId_=0; selectedEnemy_=0; lastHitEnemy_=-1; lastHitPart_=EnemyPartType::None; lastHitPartName_="None";
    enemyAttackCount_=0; playerDamagedFlash_=0; lastEnemyDamage_=0;
    player_.ResetHPForDebug();
    // Showroom points are placed immediately, independent of trigger activation/timing.
    for (const auto& point : spawnSystem_.Points()) {
        if (point.enemyPool.empty()) continue;
        const auto* definition=enemyDefinitions_.Find(point.enemyPool.front().id);
        if (!definition) continue;
        enemies_.push_back(enemyPool_.Acquire(definition->id,nextEnemyId_++,point.id,point.position,point.rotation));
    }
}
void GameScene::DrawShowroomTools(yanEngine::GameApp& app) {
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    ImGui::Begin("Showroom");
        EditorLang::Picker();
    ImGui::TextUnformatted("F1: pause + mouse | ESC: mouse only | E: aimed pickup | LMB at 0 rounds / R: Reload | Ctrl: Crouch | Space: Jump");
    ImGui::TextUnformatted("AI starts frozen. Damage / fragments still work. Fired projectiles continue while AI is frozen.");
    if (!stageLoaded_) ImGui::TextUnformatted("Showroom assets failed to load. Check debugger output and restart.");
    ImGui::BeginDisabled(app.GetInput()->IsCameraControlEnabled());
    ImGui::Checkbox(EditorLang::LabelFreezeEnemies(),&freezeEnemies_);
    ImGui::SameLine();
    if (ImGui::Button("Enable Enemy AI")) freezeEnemies_=false;
    if (ImGui::Button("Reset Enemies")) resetEnemiesPending_=true;
    ImGui::SameLine();
    if (ImGui::Button("Reset Pickups")) weapons_.ResetPickups();
    if (ImGui::Button("Restart Scene")) RequestChangeScene(SceneName());
    ImGui::SameLine();
    if (ImGui::Button("Return to Game##showroom")) RequestChangeScene("Game");
    const auto teleport=[&](const char* label,const yanEngine::Vector3& position,const yanEngine::Vector3& rotation) {
        if (ImGui::Button(label)) {
            player_.SetStage(&level_.EditCollision(),position,rotation); player_.RefreshDebug();
            suppressFireUntilRelease_=true;
        }
    };
    teleport("Teleport to Start",level_.EditPlayerPosition(),level_.EditPlayerRotation());
    if (!weapons_.Points().empty()) {
        const auto p=weapons_.Points().front().position;
        teleport("Teleport to Weapon Area",{p.x,0,p.z-2},{});
    }
    if (!spawnSystem_.Points().empty()) {
        const auto p=spawnSystem_.Points().front().position;
        teleport("Teleport to Enemy Area",{p.x,0,p.z-4},{});
        teleport("Teleport to Firing Line (15m)",{p.x,0,p.z-15},{});
    }
    ImGui::Checkbox("Show Enemy Labels",&showEnemyLabels_);
    ImGui::Checkbox("Show Enemy Markers",&showEnemyMarkers_);
    ImGui::Checkbox("Show Enemy Collision",&showEnemyCollision_);
    ImGui::Checkbox("Show Enemy Part Hit Boxes",&showEnemyParts_);
    ImGui::Checkbox("Show Stage Colliders##showroom",&showStageColliders_);
    ImGui::Checkbox("Show Weapon Pickup Labels",&showWeaponLabels_);
    ImGui::EndDisabled();
    const float eye=camera_.GetTranslate().y;
    ImGui::Text("Player eye Y: %.2f | Eye offset: %.2f",eye,player_.Settings().cameraHeight);
    ImGui::TextUnformatted("Enemy lineup (left to right). Head Y uses the actual transformed head part center.");
    for (const auto& enemy : enemies_) {
        const auto& d=enemy->Definition(); const auto v=d.visualScaleMultiplier;
        ImGui::Text("%s / %s (%s) | %s",enemy->GetId().c_str(),d.id.c_str(),EnemyTypeName(d.type),enemy->IsDead()?"Dead":"Alive");
        ImGui::Text("Visual Scale: %.2f %.2f %.2f | Collision Radius: %.2f | Collision Height: %.2f",
            v.x,v.y,v.z,d.collisionRadius,d.collisionHeight);
        const float head=enemy->HeadCenterForDebug().y;
        ImGui::Text("Head Y: %.2f | Head minus eye: %+.2f",head,head-eye);
    }
    ImGui::Separator(); ImGui::TextUnformatted("Weapon lineup: E nearby or use Equip Weapon (Debug) in Weapon System.");
    DrawEnemySpecialDebug();
    for (const auto& pickup : weapons_.Pickups()) {
        const auto& p=pickup.position;
        ImGui::Text("%s: (%.1f, %.1f, %.1f)",pickup.weaponId.c_str(),p.x,p.y,p.z);
        ImGui::PushID(pickup.spawnPointId.c_str());
        ImGui::BeginDisabled(app.GetInput()->IsCameraControlEnabled());
        if (ImGui::Button("Equip")) {
            if (const auto* d=weapons_.Find(pickup.weaponId)) player_.EquipWeapon(*d);
            suppressFireUntilRelease_=true;
        }
        ImGui::EndDisabled(); ImGui::PopID();
    }
    ImGui::End();
    RECT rect{};
    if (!app.ImGui()->GetSceneImageRect(rect)) return;
    const yanEngine::Vector2 lo{static_cast<float>(rect.left),static_cast<float>(rect.top)};
    const yanEngine::Vector2 hi{static_cast<float>(rect.right),static_cast<float>(rect.bottom)};
    const auto vp=camera_.GetViewProjectionMatrix();
    auto* draw=ImGui::GetForegroundDrawList();
    draw->PushClipRect({lo.x,lo.y},{hi.x,hi.y},true);
    const auto label=[&](const yanEngine::Vector3& p,const std::string& text) {
        const float w=p.x*vp.m[0][3]+p.y*vp.m[1][3]+p.z*vp.m[2][3]+vp.m[3][3];
        const float z=p.x*vp.m[0][2]+p.y*vp.m[1][2]+p.z*vp.m[2][2]+vp.m[3][2];
        if (w<=1e-5f || z<0) return;
        const float x=p.x*vp.m[0][0]+p.y*vp.m[1][0]+p.z*vp.m[2][0]+vp.m[3][0];
        const float y=p.x*vp.m[0][1]+p.y*vp.m[1][1]+p.z*vp.m[2][1]+vp.m[3][1];
        const ImVec2 point{lo.x+(x/w+1)*.5f*(hi.x-lo.x),lo.y+(1-y/w)*.5f*(hi.y-lo.y)};
        const auto size=ImGui::CalcTextSize(text.c_str());
        draw->AddRectFilled({point.x-3,point.y-2},{point.x+size.x+3,point.y+size.y+2},IM_COL32(20,20,20,210));
        draw->AddText(point,IM_COL32(255,255,255,255),text.c_str());
    };
    if (showWeaponLabels_) for (const auto& p : weapons_.Pickups()) label(p.position+yanEngine::Vector3{0,.5f,0},p.weaponId);
    for (const auto& enemy : enemies_) {
        if (showEnemyLabels_) label(enemy->GetPosition()+yanEngine::Vector3{0,enemy->Definition().collisionHeight+.6f,0},
            enemy->Definition().id+" / "+enemy->GetId()+(enemy->IsDead()?" [Dead]":""));
        enemy->DrawPartDebug(vp,lo,hi,showEnemyParts_,showEnemyCollision_);
    }
    draw->PopClipRect();
#else
    (void)app;
#endif
}

#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
bool GameScene::BindWeaponPreview(const std::string& id) {
    if (weaponPreviewId_ != id || !weaponPreview_->GetModel()) {
        weaponPreviewId_ = id;
        weaponPreviewBounds_ = BindPickupModel(*weaponPreview_, id);
        weaponPreviewDrop_.reset();
    }
    return weaponPreviewBounds_.has_value();
}

void GameScene::UpdateWeaponPreview(float dt) {
    weaponEditor_.AdvanceReloadPreview(dt);
    const auto* draft = weaponEditor_.Selected();
    if (!draft || !weaponPreview_) return;
    const bool hasModel = BindWeaponPreview(draft->id);
    const auto action = weaponEditor_.TakeDropPreviewAction();
    if (!hasModel) {
        const auto color = draft->pickupColor;
        weaponPreview_->SetMaterialColor({color.x, color.y, color.z, 1});
    }
    if (weaponEditor_.GroundPreview()) {
        camera_.SetAspect(weaponPreviewAspect_);
        if (action == WeaponDropPreviewAction::Reset) weaponPreviewDrop_.reset();
        if (!ValidateWeaponGroundSettings(*draft).empty()) return;
        if (action == WeaponDropPreviewAction::Play) {
            weaponPreviewDropSettings_ = draft->drop;
            weaponPreviewDrop_ = WeaponDropMotion::Start(*draft, {}, 0, 1.1f, nullptr);
        } else if (weaponPreviewDrop_) {
            weaponPreviewDrop_->Update(dt, weaponPreviewDropSettings_, nullptr);
        }
        const auto pose = weaponPreviewDrop_ ? weaponPreviewDrop_->GroundPose() : WeaponGroundPose{};
        // Follow part of the horizontal motion to keep the landing in frame on narrow panes.
        const yanEngine::Vector3 focus{pose.position.x * .65f, weaponPreviewDrop_ ? .52f : .16f, pose.position.z * .65f};
        const float distance = std::max(1.0f, .8f / weaponPreviewAspect_);
        const auto eye = focus + yanEngine::Vector3{1.18f, 1.04f, -1.75f} * distance;
        const auto aim = focus - eye;
        camera_.SetTranslate(eye);
        camera_.SetRotate({std::atan2(-aim.y, std::hypot(aim.x, aim.z)), std::atan2(aim.x, aim.z), 0});
        camera_.SetFovY(46 * kDegreesToRadians);
        camera_.Update();
        weaponPreview_->SetWorldMatrixOverride(PickupModelWorld(*draft, weaponPreviewBounds_, pose));
        weaponPreviewFloor_->Update(0);
    } else {
        weaponPreviewDrop_.reset();
        constexpr float gameAspect=static_cast<float>(yanEngine::WinApp::kClientWidth)/yanEngine::WinApp::kClientHeight;
        camera_.SetAspect(gameAspect);
        camera_.SetTranslate({});
        camera_.SetRotate({});
        camera_.SetFovY(kNormalFovDegrees * kDegreesToRadians);
        camera_.Update();
        const auto* viewDefinition=draft;
        // Typing a value can briefly produce an invalid transform, such as the zero in 0.34.
        if (draft->shotEffects && !ValidateWeaponViewModel(*draft->shotEffects).empty())
            viewDefinition=weapons_.Find(draft->id);
        if (hasModel && viewDefinition && viewDefinition->shotEffects) {
            weaponPreview_->SetWorldMatrixOverride(WeaponViewWorld(*viewDefinition->shotEffects,
                WeaponRecoilPose{}, camera_.GetWorldMatrix()));
        } else {
            // Legacy definitions have no first-person model transform. Frame their display model.
            auto scale = draft->pickupScale;
            for (float* value : {&scale.x, &scale.y, &scale.z})
                *value = std::isfinite(*value) ? std::clamp(*value, .001f, 100.0f) : .3f;
            const yanEngine::Vector3 rotation{.2f, .6f, 0};
            yanEngine::Vector3 translation{0, 0, std::max({scale.x, scale.y, scale.z, .1f}) * 3.0f + 1.0f};
            if (hasModel) {
                const auto& bounds = *weaponPreviewBounds_;
                const auto size = bounds.max - bounds.min;
                scale = {1, 1, 1};
                translation.z = .42f + std::max({size.x, size.y, size.z});
                translation -= StagePoint((bounds.min + bounds.max) * .5f, yanEngine::Matrix4x4::RotateXYZ(rotation.x, rotation.y, rotation.z));
            }
            weaponPreview_->SetWorldMatrixOverride(yanEngine::Matrix4x4::MakeAffineMatrix(scale, rotation, translation));
        }
    }
    weaponPreview_->Update(0);
}

void GameScene::DrawWeaponTestModel() {
    if (!weaponPreview_ || !BindWeaponPreview(player_.CurrentWeapon().Definition().id)) return;
    const auto& bounds=*weaponPreviewBounds_;
    weaponPreview_->SetHiddenMeshes({});
    if (bounds.max.z-bounds.min.z<=.01f) return;
    const float scale=.39f/(bounds.max.z-bounds.min.z);
    const auto muzzle=yanEngine::Vector3{0,(bounds.max.y-.04f),bounds.max.z}*scale;
    const auto offset=kSmokeHipOffset-muzzle;
    weaponPreview_->SetWorldMatrixOverride(yanEngine::Matrix4x4::MakeAffineMatrix({scale, scale, scale}, camera_.GetRotate(),
        StagePoint(offset,camera_.GetWorldMatrix())));
    weaponPreview_->Update(0);
    weaponPreview_->Draw();
}

void GameScene::DrawShowroomTestAssetControls() {
    ImGui::TextUnformatted("Normal Test (.enemy.json)");
    const auto current=EnemyPathText(showroomTestAsset_.filename());
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##TestEnemyAsset",current.empty() ? "Select an asset" : current.c_str())) {
        if (ImGui::IsWindowAppearing()) {
            showroomTestAssets_.clear();
            std::error_code error;
            std::filesystem::recursive_directory_iterator it("resources",
                std::filesystem::directory_options::skip_permission_denied,error),end;
            for (;!error && it!=end;it.increment(error)) {
                std::error_code fileError;
                if (it->is_regular_file(fileError) && it->path().filename().u8string().ends_with(u8".enemy.json"))
                    showroomTestAssets_.push_back(it->path().lexically_normal());
            }
            std::sort(showroomTestAssets_.begin(),showroomTestAssets_.end());
        }
        for (const auto& path:showroomTestAssets_) {
            const auto label=EnemyPathText(path.lexically_relative("resources"));
            if (ImGui::Selectable(label.c_str(),path==showroomTestAsset_)) pendingShowroomTestAsset_=path;
        }
        if (showroomTestAssets_.empty()) ImGui::TextDisabled("No .enemy.json files in resources.");
        ImGui::EndCombo();
    }
    ImGui::BeginDisabled(showroomTestAsset_.empty());
    if (ImGui::Button("Reload JSON")) pendingShowroomTestAsset_=showroomTestAsset_;
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Reload Test Config")) showroomConfigPending_=true;
    if (showroomDraftApplied_) ImGui::TextWrapped("Draft active. F5 restores the selected saved asset.");
    if (!showroomTestAssetError_.empty()) ImGui::TextWrapped("%s",showroomTestAssetError_.c_str());
}

void GameScene::OpenShowroomEnemyEditor() {
    ClearWeaponEffects();
    if (beforeWeaponTest_) player_.RestoreWeaponForDebug(*beforeWeaponTest_);
    beforeWeaponTest_.reset();
    weaponEditor_.mode=WeaponEditorMode::Edit;
    enemyEditorTest_=false;
    showTestAssetPanel_=false;
    showEnemyEditor_=true;
    enemyEditor_.Open(showroomTestAsset_);
}

void GameScene::DrawWeaponWorkspace(yanEngine::GameApp& app) {
    if (weaponEditor_.mode!=WeaponEditorMode::Edit) {
        const auto* viewport=ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos); ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::SetNextWindowViewport(viewport->ID);
        ImGui::Begin(EditorLang::LabelWeaponTest(),nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
            ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoDocking|ImGuiWindowFlags_NoBringToFrontOnFocus);
        DrawLightingEditorButton();
        if (weaponEditor_.mode==WeaponEditorMode::TestThrowables) {
            ImGui::TextWrapped("Wheel / Up / Down: Equip | LMB: Throw / Fire | E: Pick up | F5: Reset | Esc: Editor");
            ImGui::BeginDisabled(app.GetInput()->IsCameraControlEnabled());
            ImGui::Checkbox(EditorLang::LabelFreezeEnemies(),&freezeEnemies_);
            ImGui::SameLine();
            if (ImGui::Button("Group Two Targets") && enemies_.size()>=2 && !enemies_[0]->IsDead() && !enemies_[1]->IsDead()) {
                freezeEnemies_=true;
                const auto p=enemies_[0]->GetPosition();
                enemies_[1]->SetPosition(p+yanEngine::Vector3{.95f,0,0});
                enemies_[1]->UpdateVisuals(0);
            }
            ImGui::EndDisabled();
            app.ImGui()->DrawScenePreview();
            ImGui::End();
            return;
        }
        ImGui::TextWrapped("LMB: Fire / reload at 0 rounds | Ctrl: Crouch | Space: Jump | R: Reload | E: Equip display weapon | F10: Enemy Asset | F5: Reset | Esc: %s",
            EditorLang::Translate(enemyEditorTest_ ? "Enemy Editor" : "Weapon Editor"));
        ImGui::Text("Hits: %llu | Last part: %s | Damage: %.1f",static_cast<unsigned long long>(hitCount_),lastHitPartName_.c_str(),lastDamage_);
        DrawEnemyPoolStats();
        if (!showTestAssetPanel_) app.ImGui()->DrawScenePreview();
        else if (ImGui::BeginTable("Test Enemy Layout",2,ImGuiTableFlags_BordersInnerV)) {
            ImGui::TableSetupColumn("Enemy JSON",ImGuiTableColumnFlags_WidthFixed,std::min(290.f,viewport->WorkSize.x*.38f));
            ImGui::TableSetupColumn("Test View",ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableNextColumn();
            if (ImGui::Button(EditorLang::LabelOpenEnemyEditor())) OpenShowroomEnemyEditor();
            DrawShowroomTestAssetControls();
            ImGui::TextWrapped("F10: resume testing");
            ImGui::TableNextColumn();
            app.ImGui()->DrawScenePreview();
            ImGui::EndTable();
        }
        ImGui::End();
        return;
    }
    if (const auto saved=weaponEditor_.Draw(weapons_,LevelPath(),stage_.IsPlaying(),[&] {
        const auto size=ImGui::GetContentRegionAvail();
        weaponPreviewAspect_=std::max(size.x,1.0f)/std::max(size.y,1.0f);
        app.ImGui()->DrawScenePreview(weaponEditor_.GroundPreview());
        RECT image{};
        if (!weaponEditor_.GroundPreview() && app.ImGui()->GetSceneImageRect(image))
            reloadRig_.DrawDebug(camera_,image,weaponEditor_.ShowReloadTargets(),weaponEditor_.ShowReloadBones());
    },[&] {
        DrawLightingEditorButton();
        ImGui::SameLine();
        if (ImGui::Button(EditorLang::LabelOpenEnemyEditor())) OpenShowroomEnemyEditor();
        if (!throwables_.Pickups().empty()) {
            ImGui::SameLine();
            if (ImGui::Button(EditorLang::LabelTestThrowables())) {
                const auto p=throwables_.Pickups().front().position;
                player_.SetStage(&level_.EditCollision(),{p.x,level_.EditPlayerPosition().y,p.z-1.5f},{});
                player_.RefreshDebug();
                throwables_.Reset();
                if (throwables_.Count()>0) player_.SelectThrowable();
                suppressFireUntilRelease_=true;
                weaponEditor_.mode=WeaponEditorMode::TestThrowables;
                initialCapturePending_=false;
                debugPaused_=false; debugHistory_.Clear();
            }
        }
        if (ImGui::Button(EditorLang::LabelClothPhysicsShowroom())) RequestChangeScene("ClothShowroom");
        ImGui::SameLine();
        if (ImGui::Button(EditorLang::LabelResetShowroomF5())) resetEnemiesPending_=true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Respawn enemies and restore HP, ammo and pickups. Clear projectiles and hit stats. Weapon drafts are preserved.");
        ImGui::SameLine();
        ImGui::Checkbox(EditorLang::LabelFreezeEnemies(),&freezeEnemies_);
        DrawEnemyPoolStats();
    },[&] { DrawShowroomTestAssetControls(); },[&](const WeaponDefinition& selected) {
        DrawMuzzleEffectSettings(selected);
    })) {
        debugHistory_.Clear();
        const auto id=saved->empty() ? player_.CurrentWeapon().Definition().id : *saved;
        const auto* definition=weapons_.Find(id);
        if (!definition) definition=weapons_.InitialWeapon();
        if (definition && (!saved->empty() || !weapons_.Find(id))) EquipWeaponForDebug(*definition);
        else if (definition) player_.ApplyWeaponReloadSettings(*definition);
        else if (!definition) player_.UnequipWeapon();
        SyncWeaponVisuals(app);
    }
    if (const auto draft=weaponEditor_.TakeTestRequest()) {
        beforeWeaponTest_=player_.CurrentWeapon();
        EquipWeaponForDebug(*draft); // Owns a copy; does not reload or write weapons.json.
        weaponEditor_.mode=WeaponEditorMode::Test;
        camera_.SetAspect(1280.0f/720.0f);
        player_.RefreshDebug();
        initialCapturePending_=true;
        debugPaused_=false; debugHistory_.Clear();
    }
    if (weaponEditor_.returnToGame) RequestChangeScene("Game");
}
#endif
