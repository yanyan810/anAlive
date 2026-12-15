#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
#include <cstdint>
#include "DebugEnemyTuning.h"
#endif
#include "Enemy.h"
#include "EnemyModelSource.h"

#if defined(_DEBUG) && defined(_M_X64) && defined(USE_IMGUI)
std::pair<float, float> Enemy::LiveHealth() const noexcept {
    float hp = 0, maxHp = 0;
    for (const auto& part : parts_) {
        if (part.usesLocalHp) { hp += part.hp; maxHp += part.maxHp; }
    }
    for (const auto& group : parts_.hpGroups) { hp += group.hp; maxHp += group.maxHp; }
    return {IsDead() ? 0.0f : hp, maxHp};
}

std::optional<Enemy::LiveCheckpoint> Enemy::CaptureLiveCheckpoint() const {
    // Detached model chunks have GPU objects; the Phase 2 checkpoint supports face shards.
    if (!detachedParts_.empty() || visuals_.size() != parts_.size()) return std::nullopt;
    LiveCheckpoint state{definition_.id, spawnId_, nextSpawnOrder_, position_, rotation_, explosionCenter_,
        ai_, animation_, knockdown_, {}, {}, faceShards_, random_, attackCount_, lastAttackDamage_, attackFlash_,
        explosionTime_, blastHitTime_, lastBlastDamage_, parts_.deathProcessed, exploded_};
    for (size_t i = 0; i < parts_.size(); ++i) {
        const auto& part = parts_[i];
        state.parts.push_back({part.name, part.hp, part.flashRemaining, part.detachedOnDeath, visuals_[i].visible});
    }
    for (const auto& group : parts_.hpGroups) state.groups.push_back({group.id, group.hp});
    return state;
}

bool Enemy::CanRestoreLiveCheckpoint(const LiveCheckpoint& state) const {
    if (state.definitionId != definition_.id || state.spawnId != spawnId_ || !detachedParts_.empty() ||
        state.parts.size() != parts_.size() || state.parts.size() != visuals_.size() ||
        state.groups.size() != parts_.hpGroups.size() || !state.ai.settings.senses.IsValid()) return false;
    const auto finite = [](const yanEngine::Vector3& value) {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    };
    if (!finite(state.position) || !finite(state.rotation) || !finite(state.explosionCenter)) return false;
    for (size_t i = 0; i < state.parts.size(); ++i) {
        const auto& saved = state.parts[i];
        if (saved.name != parts_[i].name || !std::isfinite(saved.hp) || saved.hp < 0 || saved.hp > parts_[i].maxHp)
            return false;
    }
    for (size_t i = 0; i < state.groups.size(); ++i) {
        const auto& saved = state.groups[i];
        if (saved.id != parts_.hpGroups[i].id || !std::isfinite(saved.hp) || saved.hp < 0 || saved.hp > parts_.hpGroups[i].maxHp)
            return false;
    }
    return true;
}

void Enemy::RestoreLiveCheckpoint(LiveCheckpoint&& state) noexcept {
    position_ = state.position;
    rotation_ = state.rotation;
    explosionCenter_ = state.explosionCenter;
    nextSpawnOrder_ = state.nextOrder;
    ai_ = std::move(state.ai);
    animation_ = state.animation;
    knockdown_ = state.knockdown;
    faceShards_ = std::move(state.faces);
    random_ = state.random;
    attackCount_ = state.attacks;
    lastAttackDamage_ = state.damage;
    attackFlash_ = state.flash;
    explosionTime_ = state.explosionTime;
    blastHitTime_ = state.blastHitTime;
    lastBlastDamage_ = state.lastBlastDamage;
    parts_.deathProcessed = state.dead;
    exploded_ = state.exploded;
    for (size_t i = 0; i < parts_.size(); ++i) {
        parts_[i].hp = state.parts[i].hp;
        parts_[i].flashRemaining = state.parts[i].flash;
        parts_[i].detachedOnDeath = state.parts[i].detached;
        visuals_[i].visible = state.parts[i].visible;
    }
    for (size_t i = 0; i < parts_.hpGroups.size(); ++i) parts_.hpGroups[i].hp = state.groups[i].hp;
}
#endif
#include "FirstPersonCamera.h"
#include "GeometryGenerator.h"
#include "Raycast.h"
#include <nlohmann/json.hpp>
#include <numbers>
namespace {
    constexpr const char* kBossModelPath = "enemy/boss/boss.gltf";
    constexpr std::array<const char*, 6> kPartModelPaths{{
        "enemy/boss/parts/boss_head.gltf", "enemy/boss/parts/boss_body.gltf",
        "enemy/boss/parts/boss_left_arm.gltf", "enemy/boss/parts/boss_right_arm.gltf",
        "enemy/boss/parts/boss_left_leg.gltf", "enemy/boss/parts/boss_right_leg.gltf"}};
}

void Enemy::PreloadAssets() {
    // 全個体で共通のデータを一度だけ読み込み、敵の出現ごとのファイル読み込みを避ける。
    if (assetsPreloaded_) return;
    auto* models = yanEngine::ModelManager::GetInstance();
    models->LoadModel(kBossModelPath);
    models->LoadModel("cube/cube.obj"); // Enemy type markers.
    yanEngine::TextureManager::GetInstance()->LoadTexture("resources/white1x1.png");
    splitAssetsAvailable_ = true;
    for (const auto* file : kPartModelPaths) {
        std::error_code error;
        if (!std::filesystem::is_regular_file(std::filesystem::path("resources") / file, error))
            splitAssetsAvailable_ = false;
    }
    if (splitAssetsAvailable_)
        for (const auto* file : kPartModelPaths) models->LoadModel(file);
    // Missing manifest, glTF or external buffer disables fragments only for that part.
    const std::array<const char*,6> keys{{"head","body","left_arm","right_arm","left_leg","right_leg"}};
    if (splitAssetsAvailable_) {
        try {
            std::ifstream input("resources/enemy/boss/fragments/manifest.json");
            const auto manifest = nlohmann::json::parse(input);
            for (size_t i = 0; i < keys.size(); ++i) {
                try {
                    auto files = manifest.at(keys[i]).get<std::vector<std::string>>();
                    bool valid = !files.empty() && files.size() <= 32;
                    for (const auto& file : files) {
                        const auto path = std::filesystem::path("resources") / file;
                        std::ifstream asset(path);
                        const auto data = nlohmann::json::parse(asset);
                        valid = valid && data.contains("meshes") && !data["meshes"].empty();
                        for (const auto& buffer : data.at("buffers")) {
                            const auto uri = buffer.at("uri").get<std::string>();
                            valid = valid && (uri.starts_with("data:") || std::filesystem::is_regular_file(path.parent_path()/uri));
                        }
                    }
                    if (valid) {
                        for (const auto& file : files) yanEngine::ModelManager::GetInstance()->LoadModel(file);
                        fragmentFiles_[i] = std::move(files);
                    }
                } catch (const std::exception&) { /* This part keeps its whole-part fallback. */ }
            }
        } catch (const std::exception&) { /* All parts keep their whole-part fallback. */ }
    }
    if (splitAssetsAvailable_) {
        try {
            std::ifstream input("resources/enemy/boss/faces/faces.json");
            const auto data = nlohmann::json::parse(input);
            if (data.at("version") != 1 || data.at("coordinate_system") != "gltf") throw std::runtime_error("Face format");
            for (size_t i=0; i<keys.size(); ++i) {
                try {
                    std::vector<std::array<yanEngine::Vector3,3>> faces;
                    const auto& list = data.at("parts").at(keys[i]);
                    if (list.empty() || list.size()>10000) continue;
                    for (const auto& triangle : list) {
                        if (triangle.size()!=3) throw std::runtime_error("Face size");
                        std::array<yanEngine::Vector3,3> vertices{};
                        for (size_t v=0;v<3;++v) {
                            if (triangle[v].size()!=3) throw std::runtime_error("Vertex size");
                            vertices[v]={-triangle[v][0].get<float>(),triangle[v][1].get<float>(),triangle[v][2].get<float>()};
                            if (!std::isfinite(vertices[v].x)||!std::isfinite(vertices[v].y)||!std::isfinite(vertices[v].z)) throw std::runtime_error("Vertex finite");
                        }
                        faces.push_back(vertices);
                    }
                    faceData_[i]=std::move(faces);
                    auto geometry=std::make_shared<EnemyPartGeometry>();
                    geometry->faces=faceData_[i];
                    legacyPartGeometry_[i]=std::move(geometry);
                } catch (const std::exception&) { }
            }
        } catch (const std::exception&) { /* Face -> Chunk -> whole part. */ }
    }
    EnemyDefinitions definitions;
    if (definitions.Load("resources/Data/enemies.json",ReadEnemyModel)) {
        for (const auto& [id,definition]:definitions.All()) {
            (void)id;
            if (definition.partAsset && !definition.partAsset->model) PrepareAssetModels(definition.partAsset);
        }
    } else OutputDebugStringA(("Enemy asset preload: "+definitions.Error()+"\n").c_str());
    assetsPreloaded_ = true;
}

void Enemy::ReleasePreloadedAssets() {
    // GameApp calls this only after all scenes/enemies have been destroyed.
    for (auto& faces : faceData_) faces = {};
    for (auto& geometry : legacyPartGeometry_) geometry.reset();
    for (auto& files : fragmentFiles_) files = {};
    assetModels_.clear();
    assetsPreloaded_ = false;
    splitAssetsAvailable_ = false;
}
Enemy::~Enemy() {
    std::erase(fragmentOwners_, this);
}
void Enemy::MakeFragmentRoom() {
    size_t total = 0;
    Enemy* oldest = nullptr;
    for (auto* owner : fragmentOwners_) {
        total += owner->detachedParts_.size();
        if (!owner->detachedParts_.empty() && (!oldest ||
            owner->detachedParts_.front().spawnOrder < oldest->detachedParts_.front().spawnOrder)) oldest = owner;
    }
    if (total >= kMaxFragments && oldest) oldest->detachedParts_.erase(oldest->detachedParts_.begin());
}
void Enemy::Initialize(yanEngine::Object3dCommon* common, yanEngine::DirectXCommon* dx, yanEngine::Camera* camera, bool useSplitAssets) {
    ai_ = {};
    attackCount_ = 0; lastAttackDamage_ = 0; attackFlash_ = 0;
    detachedParts_.clear();
    faceShards_.clear();
    PreloadAssets(); // Normally already prepared by GameApp; also supports standalone scene entry.
    if (std::find(fragmentOwners_.begin(), fragmentOwners_.end(), this) == fragmentOwners_.end()) fragmentOwners_.push_back(this);
    common_ = common; dx_ = dx; camera_ = camera;
    object_.Initialize(common, dx);
    object_.SetCamera(camera);
    if (placementPreview_ && splitAssetsAvailable_)
        object_.SetModel(yanEngine::ModelManager::GetInstance()->FindModel(kBossModelPath)); // Transform/bounds only; static parts render the preview.
    else object_.SetModel(kBossModelPath);
    object_.StopAnimation();
    object_.SetRotate(rotation_);
    object_.SetScale(definition_.VisualScale(scale_));
    object_.SetTranslate(position_);
    object_.SetEnableLighting(1);
    object_.SetDirection({0.3f, -1.0f, 0.5f});
    object_.SetIntensity(1.0f);
    object_.SetPointLightIntensity(0.0f);
    object_.SetSpotLightIntensity(0.0f);
    yanEngine::AABB bounds{};
    hasHitBox_ = object_.GetModel() && object_.GetModel()->GetLocalAABB(bounds);
    parts_=hasHitBox_ ? MakeEnemyParts(bounds) : EnemyParts{};
    visuals_.clear(); visuals_.resize(parts_.size());
    asset_.reset();
    // 部位モデルが一式そろわない場合は全身モデルを使い、欠けた姿で表示されるのを防ぐ。
    splitVisuals_ = useSplitAssets && hasHitBox_ && splitAssetsAvailable_;
    for (size_t i = 0; i < visuals_.size(); ++i) {
        auto& visual = visuals_[i];
        visual.type = parts_[i].type;
        visual.visible = true;
        visual.object.reset();
        if (!splitVisuals_) continue;
        visual.object = std::make_unique<yanEngine::Object3d>();
        auto& obj = *visual.object;
        obj.Initialize(common, dx);
        obj.SetCamera(camera);
        obj.SetModel(kPartModelPaths[i]);
        obj.StopAnimation();
        obj.SetEnableLighting(1);
        obj.SetDirection({0.3f, -1.0f, 0.5f});
        obj.SetIntensity(1.0f);
        obj.SetPointLightIntensity(0.0f);
        obj.SetSpotLightIntensity(0.0f);
    }
    if (splitVisuals_ && !placementPreview_) PrepareFaceBatch();
    explosionTime_ = 0;
    blastHitTime_ = lastBlastDamage_ = 0;
    ApplyDefinition(definition_);
    if (useSplitAssets && !splitVisuals_)
        OutputDebugStringA("Enemy: split assets incomplete; using original Boss.\n");
}


void Enemy::PrepareForPool(yanEngine::Object3dCommon* common,yanEngine::DirectXCommon* dx,yanEngine::Camera* camera,const EnemyDefinition& definition,
    const std::shared_ptr<const EnemyRenderAsset>& renderAsset) {
    Initialize(common,dx,camera,true);
    ApplyDefinition(definition,renderAsset);
    spawnDefinition_=definition_; spawnParts_=parts_; spawnAI_=ai_;
    spawnModels_.clear(); spawnModels_.reserve(visuals_.size());
    for (const auto& visual:visuals_) spawnModels_.push_back(visual.object ? visual.object->GetModel() : nullptr);
    faceShards_.reserve(kFaceCapacity);
    detachedParts_.reserve(kMaxFragments);
}
void Enemy::RetireFromPool() {
    faceShards_.clear(); detachedParts_.clear();
    explosionTime_=0; blastHitTime_=0;
    animation_.Reset();
    knockdown_={};
    attractionNavigation_.reset();
}
void Enemy::ResetForSpawn(uint64_t spawnId,const std::string& trigger,const yanEngine::Vector3& position,const yanEngine::Vector3& rotation) {
    RetireFromPool();
    definition_=spawnDefinition_; parts_=spawnParts_; ai_=spawnAI_;
    SpecialPresentation(false,0);
    position_=position; rotation_=rotation; scale_={2,2,2};
    ai_.random=static_cast<uint32_t>(spawnId)^0x9e3779b9u;
    SetSpawnIdentity(spawnId,trigger);
    attackCount_=0; lastAttackDamage_=0; attackFlash_=0;
    exploded_=false; explosionCenter_={}; lastBlastDamage_=0;
    breakMode_=FragmentMode::Face; detachedSettings_={};
    maxFacesPerBreak_=64; faceLifetime_=5; spreadPower_=1.5f; outwardPower_=1.5f;
    showPartColliders_=false; showMovementCollider_=false; showExplosionRange_=true; showHearingRange_=false;
    random_.seed(static_cast<uint32_t>(spawnId)^0x9e3779b9u);
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    dimensionFileStatus_.clear();
#endif
    for (size_t i=0;i<visuals_.size();++i) {
        auto& visual=visuals_[i]; visual.visible=true;
        if (visual.object) { visual.object->SetModel(spawnModels_[i]); visual.object->StopAnimation(); }
    }
    if (typeMarker_) {
        const auto& color=definition_.typeMarker.color;
        typeMarker_->SetMaterialColor({color.x,color.y,color.z,1});
    }
    UpdateVisuals(0);
}
void Enemy::ApplyDefinition(const EnemyDefinition& definition,const std::shared_ptr<const EnemyRenderAsset>& renderAsset) {
    definition_=definition;
    animation_.Reset();
    knockdown_={};
    ai_={}; exploded_=false;
    ai_.settings={definition.detectionRange,definition.attackRange,definition.moveSpeed,
        definition.attackDamage,definition.attackInterval,definition.IsRanged(),definition.minRange,definition.maxRange};
    ai_.settings.senses=definition.senses;
    ai_.settings.preferredRange=definition.preferredRange;
    ai_.settings.telegraphMelee=!definition.IsRanged() && definition.special.kind==EnemySpecial::Kind::None &&
        !definition.special.alarmObject;
    animation_.settings.bridgeGait=definition.special.kind==EnemySpecial::Kind::Fast;
    if (animation_.settings.bridgeGait) {
        animation_.settings.armLowerAngle=0;
        animation_.settings.walkHz=2.55f;
        animation_.settings.armSwing=.18f;
        animation_.settings.legSwing=.15f;
    } else {
        const EnemyProceduralAnimationSettings defaults;
        animation_.settings.armLowerAngle=defaults.armLowerAngle;
        animation_.settings.walkHz=defaults.walkHz;
        animation_.settings.armSwing=defaults.armSwing;
        animation_.settings.legSwing=defaults.legSwing;
    }
    if (definition.special.alarmObject) animation_.settings.enabled=false;
    SpecialPresentation(false,0);
    if (definition.partAsset) {
        asset_=renderAsset ? renderAsset : PrepareAssetModels(definition.partAsset);
        parts_=asset_->source->Instantiate(definition.hpMultiplier);
        splitVisuals_=true; hasHitBox_=true;
        visuals_.clear(); visuals_.resize(parts_.size());
        for (size_t i=0;i<parts_.size();++i) {
            auto& visual=visuals_[i]; visual.type=parts_[i].type;
            visual.object=std::make_unique<yanEngine::Object3d>();
            visual.object->Initialize(common_,dx_); visual.object->SetCamera(camera_);
            visual.object->SetModel(asset_->models[i]); visual.object->SetEnableLighting(1);
            visual.object->SetDirection({.3f,-1,.5f}); visual.object->SetIntensity(1);
            visual.object->SetPointLightIntensity(0); visual.object->SetSpotLightIntensity(0);
        }
        if (!placementPreview_ && !asset_->source->model) PrepareFaceBatch();
    } else {
        if (asset_) {
            asset_.reset();
            yanEngine::AABB bounds{}; hasHitBox_=object_.GetModel()->GetLocalAABB(bounds);
            parts_=hasHitBox_ ? MakeEnemyParts(bounds) : EnemyParts{};
            splitVisuals_=hasHitBox_ && splitAssetsAvailable_;
            visuals_.clear(); visuals_.resize(parts_.size());
            if (splitVisuals_) for (size_t i=0;i<parts_.size();++i) {
                auto& visual=visuals_[i]; visual.type=parts_[i].type;
                visual.object=std::make_unique<yanEngine::Object3d>();
                visual.object->Initialize(common_,dx_); visual.object->SetCamera(camera_);
                visual.object->SetModel(kPartModelPaths[i]); visual.object->StopAnimation();
                visual.object->SetEnableLighting(1); visual.object->SetDirection({.3f,-1,.5f});
                visual.object->SetIntensity(1); visual.object->SetPointLightIntensity(0); visual.object->SetSpotLightIntensity(0);
            }
        }
        ApplyEnemyHpMultiplier(parts_,definition.hpMultiplier);
        ConfigureLegacyPartCollision();
    }
    if (!splitVisuals_ && !fallbackVisual_) {
        fallbackVisual_=std::make_unique<yanEngine::Object3d>();
        fallbackVisual_->Initialize(common_,dx_); fallbackVisual_->SetCamera(camera_);
        fallbackVisual_->SetModel(object_.GetModel()); fallbackVisual_->StopAnimation();
        fallbackVisual_->SetDirection({.3f,-1,.5f}); fallbackVisual_->SetIntensity(1);
        fallbackVisual_->SetPointLightIntensity(0); fallbackVisual_->SetSpotLightIntensity(0);
    }
    PrepareExplosionVisual();
    RebuildTypeMarker();
    if (common_ && dx_) UpdateVisuals(0);
}
void Enemy::PrepareExplosionVisual() {
    if (placementPreview_) return;
    // 起爆フレームにGPUリソースを生成しないよう、範囲表示用の球を先に用意する。
    if (common_ && dx_ && definition_.type == EnemyType::Bomber && !explosionVisual_) {
        yanEngine::Model::ModelData geometry;
        geometry.materials.push_back({"resources/white1x1.png"});
        yanEngine::Model::MeshData mesh;
        mesh.vertices = yanEngine::geometryGenerator::GenerateSphereTriList(32, 16, 1.0f);
        mesh.indexCount = static_cast<uint32_t>(mesh.vertices.size());
        geometry.indices.resize(mesh.vertices.size());
        for (uint32_t i=0; i<geometry.indices.size(); ++i) geometry.indices[i]=i;
        geometry.meshes.push_back(std::move(mesh));
        geometry.rootNode.meshIndices.push_back(0);
        explosionModelCommon_.Initialize(dx_);
        explosionModel_ = std::make_unique<yanEngine::Model>();
        explosionModel_->InitializeFromModelData(&explosionModelCommon_, geometry);
        explosionVisual_ = std::make_unique<yanEngine::Object3d>();
        explosionVisual_->Initialize(common_, dx_);
        explosionVisual_->SetCamera(camera_);
        explosionVisual_->SetModel(explosionModel_.get());
        explosionVisual_->SetEnableLighting(0);
        explosionVisual_->SetBlendMode(yanEngine::Object3dCommon::BlendMode::Add);
    }
}
void Enemy::RebuildTypeMarker() {
    typeMarker_.reset();
    if (!common_ || !dx_) return;
    if (definition_.typeMarker.enabled) {
        typeMarker_=std::make_unique<yanEngine::Object3d>();
        typeMarker_->Initialize(common_,dx_);
        typeMarker_->SetCamera(camera_);
        typeMarker_->SetModel("cube/cube.obj");
        typeMarker_->SetTexture("resources/white1x1.png");
        typeMarker_->SetEnableLighting(0);
        const auto& color=definition_.typeMarker.color;
        typeMarker_->SetMaterialColor({color.x,color.y,color.z,1});
    }

}

void Enemy::ConfigureLegacyPartCollision() {
    if (!splitVisuals_) return;
    for (size_t i=0;i<parts_.size() && i<legacyPartGeometry_.size();++i) {
        if (!visuals_[i].object || !visuals_[i].object->GetModel()) continue;
        // Use the actual split mesh bounds/faces rather than T-pose partitions.
        visuals_[i].object->GetModel()->GetLocalAABB(parts_[i].bounds);
        parts_[i].geometry=legacyPartGeometry_[i];
    }
}
const yanEngine::Matrix4x4& Enemy::PartWorldMatrix(size_t index) const {
    if (splitVisuals_ && index<visuals_.size() && visuals_[index].object)
        return visuals_[index].object->GetWorldMatrix();
    if (!splitVisuals_ && fallbackVisual_) return fallbackVisual_->GetWorldMatrix();
    return object_.GetWorldMatrix();
}
const yanEngine::Matrix4x4* Enemy::HittablePartWorld(size_t index) const {
    if (splitVisuals_ && (index>=visuals_.size() || !visuals_[index].visible || !visuals_[index].object)) return nullptr;
    return &PartWorldMatrix(index);
}
bool Enemy::Raycast(const yanEngine::Vector3& origin, const yanEngine::Vector3& direction, float maxDistance, RaycastHit& hit) const {
    return RaycastParts(origin,direction,maxDistance,hit,false);
}
bool Enemy::RaycastBullet(const yanEngine::Vector3& origin,const yanEngine::Vector3& direction,float maxDistance,RaycastHit& hit) const {
    return RaycastParts(origin,direction,maxDistance,hit,true);
}
bool Enemy::RaycastParts(const yanEngine::Vector3& origin,const yanEngine::Vector3& direction,float maxDistance,RaycastHit& hit,bool bullet) const {
    hit = {};
    return hasHitBox_ && !IsDead() && RaycastEnemyPartsTransformed(parts_,[this,bullet](size_t index) -> const yanEngine::Matrix4x4* {
        if (bullet && !parts_[index].bulletCollision) return nullptr;
        return HittablePartWorld(index);
    },origin,direction,maxDistance,hit);
}
// 表示と起爆で同じ中心を使い、モデルの拡縮や部位位置による範囲のずれを防ぐ。
yanEngine::Vector3 Enemy::ExplosionCenter() const {
    yanEngine::Vector3 center = position_ + yanEngine::Vector3{0, definition_.collisionHeight * .5f, 0};
    for (size_t i=0;i<parts_.size();++i) {
        const auto& body=parts_[i];
        if (body.role == EnemyPartRole::Body) {
            center = EnemyPartTransformPoint((body.bounds.min + body.bounds.max) * .5f,
                PartWorldMatrix(i));
            break;
        }
    }
    return center;
}

EnemyBulletHitResult Enemy::ApplyBulletDamage(EnemyPartType part,float damage,const yanEngine::Vector3& direction) {
    return ApplyBulletDamage(FindLegacyPart(part),damage,direction);
}
EnemyBulletHitResult Enemy::ApplyBulletDamage(size_t part, float damage, const yanEngine::Vector3& direction) {
    if (IsDead() || part>=parts_.size() || !parts_[part].bulletCollision || parts_[part].Destroyed()) return {};
    // Check before applying damage so even a lethal body shot triggers the explosion.
    // 致死ダメージで死亡状態になった後では起爆条件を満たせないため、被弾前の状態で判定する。
    const bool detonate = IsBomberDetonationHit(definition_.type, LegacyRoleType(parts_[part].role), damage, IsDead()) &&
        (parts_[part].usesLocalHp || parts_[part].sharedGroup<parts_.hpGroups.size());
    EnemyBulletHitResult result;
    if (specialGuard_ && definition_.special.kind==EnemySpecial::Kind::Tank &&
        (parts_[part].role==EnemyPartRole::Body || parts_[part].name=="eye_l" || parts_[part].name=="eye_r")) {
        const auto m=yanEngine::Matrix4x4::MakeAffineMatrix({1,1,1},rotation_,{});
        const auto front=EnemyPartTransformPoint({-1,0,0},m);
        if (StageDot(front,direction)<-.38f*StageLength(direction))
            damage*=definition_.special.rules.tankGuardDamageMultiplier;
    }
    result.damage = ApplyDamage(part, damage, direction);
    if (!detonate) return result;

    const auto center = ExplosionCenter();
    result.explosion = EnemyExplosion{center, definition_.explosionRadius, definition_.explosionDamage};
    // 表示は実際に起爆した時だけ開始する。頭部破壊後の胴体への追撃ではここに到達しない。
    explosionCenter_ = center;
    explosionTime_ = kExplosionDuration;
    Die(direction);
    exploded_=true;
    for (auto& group:parts_.hpGroups) if (group.deathOnZero) group.hp=0;
    return result;
}

void Enemy::ApplyExplosionDamage(const EnemyExplosion& explosion) {
    if (IsDead()) return;
    const float damage = EnemyExplosionDamage(explosion, position_,
        definition_.collisionRadius, definition_.collisionHeight);
    if (damage <= 0) return;
    const auto outward = position_ + yanEngine::Vector3{0, definition_.collisionHeight * .5f, 0} - explosion.center;
    const float length = std::hypot(outward.x, outward.y, outward.z);
    // Blast damage uses the ordinary damage path, so other Bombers do not chain-detonate.
    size_t target=kNoEnemyPart;
    for (size_t i=0;i<parts_.size();++i) {
        const auto& part=parts_[i];
        const bool receivesDamage=(part.usesLocalHp && part.hp>0) ||
            (part.sharedGroup<parts_.hpGroups.size() && part.sharedDamageRate>0 && parts_.hpGroups[part.sharedGroup].hp>0);
        if (part.Destroyed() || !receivesDamage) continue;
        if (target==kNoEnemyPart) target=i;
        if (part.role==EnemyPartRole::Body) { target=i; break; }
    }
    if (target==kNoEnemyPart) return;
    lastBlastDamage_ = ApplyDamage(target, damage,
        length > 1e-5f ? outward * (1 / length) : yanEngine::Vector3{0, 1, 0});
    if (lastBlastDamage_ <= 0) return;
    // Debugの当たり判定枠に頼らず、Releaseでも被爆した個体を判別できるよう全身を強調する。
    blastHitTime_ = .9f;
    ShowHitFeedback(target);
    UpdateVisuals(0); // 命中したフレームの描画から反映し、次のAI更新を待たない。
}

void Enemy::ApplyThrowableBlast(const AreaDamage& blast,const EnemyPartDamageMultipliers& blastMultipliers,
    const PartDamage& direct,const EnemyPartDamageMultipliers& directMultipliers) {
    if (IsDead() || !hasHitBox_) return;
    std::vector<PartDamage> hits;
    for (size_t i=0;i<parts_.size();++i) {
        const auto& part=parts_[i];
        if (part.Destroyed()) continue;
        const auto* world=HittablePartWorld(i);
        if (!world || !EnemyPartTransformIsInvertible(*world)) continue;
        if (i==direct.index) {
            const float multiplier=directMultipliers.For(part.role);
            if (multiplier>0) hits.push_back({i,direct.local*multiplier,direct.shared*multiplier});
            continue;
        }
        const float multiplier=blastMultipliers.For(part.role);
        if (multiplier==0) continue;
        // Measure to the closest point on each animated part's hit box.
        const auto point=EnemyPartTransformPoint(blast.center,yanEngine::Matrix4x4::Inverse(*world));
        const yanEngine::Vector3 clamped{std::clamp(point.x,part.bounds.min.x,part.bounds.max.x),
            std::clamp(point.y,part.bounds.min.y,part.bounds.max.y),
            std::clamp(point.z,part.bounds.min.z,part.bounds.max.z)};
        const float distance=StageLength(EnemyPartTransformPoint(clamped,*world)-blast.center);
        if (distance<blast.radius) {
            const float scale=(1-distance/blast.radius)*multiplier;
            hits.push_back({i,blast.local*scale,blast.shared*scale});
        }
    }
    const auto outward=position_+yanEngine::Vector3{0,definition_.collisionHeight*.5f,0}-blast.center;
    const float length=StageLength(outward);
    ApplyPartHits(hits,length>1e-5f ? outward*(1/length) : yanEngine::Vector3{0,1,0},true);
}

void Enemy::ApplyCorrosionDamage(float legLocal,float legShared,float fallback,const EnemyPartDamageMultipliers& multipliers) {
    if (IsDead()) return;
    std::vector<PartDamage> hits;
    const float legMultiplier=multipliers.For(EnemyPartRole::Leg);
    for (size_t i=0;i<parts_.size();++i) {
        if (parts_[i].role==EnemyPartRole::Leg && !parts_[i].Destroyed() && HittablePartWorld(i))
            hits.push_back({i,legLocal*legMultiplier,legShared*legMultiplier});
    }
    if (!hits.empty()) {
        ApplyPartHits(hits,{0,1,0},false);
        return;
    }
    if (fallback<=0) return;

    // Once the legs are gone, apply one corrosion hit to a surviving HP source.
    size_t target=kNoEnemyPart;
    int32_t bestPriority=3;
    for (size_t i=0;i<parts_.size();++i) {
        const auto& part=parts_[i];
        if (part.role==EnemyPartRole::Leg || part.Destroyed() || !HittablePartWorld(i)) continue;
        const bool hasLocalHp=part.usesLocalHp && part.hp>0;
        const bool hasSharedHp=part.sharedGroup<parts_.hpGroups.size() && part.sharedDamageRate>0 &&
            parts_.hpGroups[part.sharedGroup].hp>0;
        if (!hasLocalHp && !hasSharedHp) continue;
        const int32_t priority=(part.role==EnemyPartRole::Body || part.role==EnemyPartRole::Core) ? 0 : hasSharedHp ? 1 : 2;
        if (priority>=bestPriority) continue;
        target=i;
        bestPriority=priority;
        if (priority==0) break;
    }
    if (target!=kNoEnemyPart) ApplyDamage(target,fallback*multipliers.For(parts_[target].role),{0,1,0});
}

void Enemy::ApplyPartHits(const std::vector<PartDamage>& hits,const yanEngine::Vector3& direction,bool blast) {
    if (hits.empty()) return;
    std::vector<float> shared(parts_.hpGroups.size(),0);
    float maxLoss=0;
    std::vector<size_t> broken;
    for (const auto& hit:hits) {
        auto& part=parts_[hit.index];
        const bool intact=!part.Destroyed();
        const float local=part.usesLocalHp ? ReduceEnemyHp(part.hp,hit.local) : 0;
        if (intact && part.Destroyed()) broken.push_back(hit.index);
        maxLoss=std::max(maxLoss,local);
        if (part.sharedGroup<shared.size()) {
            auto& groupDamage=shared[part.sharedGroup];
            const float contribution=hit.shared*part.sharedDamageRate;
            groupDamage=std::max(groupDamage,contribution);
            if (blast && contribution>0 && parts_.hpGroups[part.sharedGroup].hp>0) ShowHitFeedback(hit.index);
        }
        if (blast && local>0) ShowHitFeedback(hit.index);
    }
    // Shared pools receive the strongest contribution of the event only.
    for (size_t i=0;i<shared.size();++i)
        maxLoss=std::max(maxLoss,ReduceEnemyHp(parts_.hpGroups[i].hp,shared[i]));
    if (maxLoss<=0) return;
    if (EnemyPartsDead(parts_)) Die(direction);
    else for (const auto index:broken) BreakLivingPart(index,direction);
    if (blast) {
        lastBlastDamage_=maxLoss;
        blastHitTime_=.35f;
    }
}

float Enemy::ApplyDamage(EnemyPartType type,float damage,const yanEngine::Vector3& shotDirection) {
    return ApplyDamage(FindLegacyPart(type),damage,shotDirection);
}
float Enemy::ApplyDamage(size_t index, float damage, const yanEngine::Vector3& shotDirection) {
    if (IsDead() || index>=parts_.size()) return 0;
    const bool intact=!parts_[index].Destroyed();
    const float lost = DamageEnemyPart(parts_, index, damage);
    if (lost <= 0) return lost;
    if (EnemyPartsDead(parts_)) Die(shotDirection);
    else if (intact && parts_[index].Destroyed()) BreakLivingPart(index,shotDirection);
    return lost;
}
void Enemy::BreakLivingPart(size_t index,const yanEngine::Vector3& shotDirection) {
    DetachPart(index,shotDirection);
    animation_.ReactToBreak(EnemyProceduralAnimation::AnimationPart(parts_[index]),
        definition_.limbEffects.breakReactionTime,definition_.limbEffects.breakReactionAngle);
}
void Enemy::BreakForImpact(const yanEngine::Vector3& direction,float launchPower,float groundHeight) {
    detachedSettings_.launchPower=launchPower;
    detachedSettings_.groundHeight=groundHeight;
    Die(direction*2.5f);
}

void Enemy::Die(const yanEngine::Vector3& direction) {
    if (!BeginEnemyDeath(parts_)) return;
    ai_.state=EnemyState::Dead;
    ai_.melee={};
    ai_.attacksThisUpdate=0;
    attractionNavigation_.reset();
    const auto world=yanEngine::Matrix4x4::MakeAffineMatrix(definition_.VisualScale(scale_),rotation_,position_);
    const auto center=position_+yanEngine::Vector3{0,definition_.collisionHeight*.5f,0};
    for (size_t i=0;i<parts_.size();++i) {
        const auto partCenter=EnemyPartTransformPoint((parts_[i].bounds.min+parts_[i].bounds.max)*.5f,world);
        const auto outward=partCenter-center;
        const float length=std::hypot(outward.x,outward.y,outward.z);
        DetachPart(i,(length>1e-5f ? outward*(1/length) : yanEngine::Vector3{0,1,0})+direction*.35f,true);
    }
}
void Enemy::DetachPart(size_t i,const yanEngine::Vector3& shotDirection,bool forceFaces) {
    if (!splitVisuals_ || i>=visuals_.size()) return;
    auto& visual = visuals_[i];
    if (!visual.object || !visual.visible) return;
    if (!(asset_ && asset_->source->model) && (forceFaces || breakMode_ == FragmentMode::Face) &&
        SpawnFaces(i,shotDirection,forceFaces)) { visual.visible=false; return; }
    yanEngine::AABB bounds{};
    if (!visual.object->GetModel()->GetLocalAABB(bounds)) return;
    std::uniform_real_distribution<float> magnitude(2.0f,6.0f);
    std::uniform_real_distribution<float> jitter(-1.0f,1.0f);
    std::bernoulli_distribution sign;
    const auto spin = [&]() { return magnitude(random_)*(sign(random_) ? 1.0f : -1.0f); };
    const auto translation = visual.object->GetTranslate();
    const auto rotation = visual.object->GetRotate();
    const auto scale = visual.object->GetScale();
    const auto center = EnemyPartTransformPoint((bounds.min+bounds.max)*.5f,
        yanEngine::Matrix4x4::MakeAffineMatrix(scale,rotation,translation));
    std::vector<yanEngine::Model*> pieces;
    if (asset_) pieces=asset_->chunks[i];
    else if (i<fragmentFiles_.size()) for (const auto& file:fragmentFiles_[i]) pieces.push_back(yanEngine::ModelManager::GetInstance()->FindModel(file));
    const bool fragments = !pieces.empty();
    const size_t count = fragments ? pieces.size() : 1;
    for (size_t j = 0; j < count; ++j) {
        DetachedEnemyFragment detached;
        yanEngine::AABB pieceBounds = bounds;
        if (fragments) {
            detached.object = std::make_unique<yanEngine::Object3d>();
            detached.object->Initialize(common_, dx_);
            detached.object->SetCamera(camera_);
            detached.object->SetModel(pieces[j]);
            detached.object->StopAnimation();
            detached.object->GetModel()->GetLocalAABB(pieceBounds);
            detached.object->SetEnableLighting(1);
            detached.object->SetDirection({.3f,-1,.5f});
            detached.object->SetIntensity(1);
            detached.object->SetPointLightIntensity(0);
            detached.object->SetSpotLightIntensity(0);
        } else {
            // Keep the attached renderer for the next pooled spawn.
            detached.object=std::make_unique<yanEngine::Object3d>();
            detached.object->Initialize(common_,dx_); detached.object->SetCamera(camera_);
            detached.object->SetModel(visual.object->GetModel()); detached.object->StopAnimation();
            detached.object->SetEnableLighting(1); detached.object->SetDirection({.3f,-1,.5f});
            detached.object->SetIntensity(1); detached.object->SetPointLightIntensity(0); detached.object->SetSpotLightIntensity(0);
        }
        detached.motion.Initialize(pieceBounds, translation, rotation, scale, shotDirection,
            LegacyRoleType(parts_[i].role), {spin(),spin(),spin()}, detachedSettings_);
        if (fragments) {
            const auto outward = detached.motion.position-center;
            const float length = std::hypot(outward.x,outward.y,outward.z);
            detached.motion.velocity = detached.motion.velocity + yanEngine::Vector3{jitter(random_),jitter(random_),jitter(random_)}*spreadPower_;
            if (length > 1e-5f) detached.motion.velocity = detached.motion.velocity + outward*(outwardPower_/length);
        }
        detached.object->SetTranslate(translation);
        detached.object->SetRotate(rotation);
        detached.object->SetScale(scale);
        detached.object->SetMaterialColor({.59f,.06f,.06f,1});
        detached.object->Update(0);
        MakeFragmentRoom();
        detached.spawnOrder = nextSpawnOrder_++;
        detachedParts_.push_back(std::move(detached));
    }
    visual.visible=false;
}
void Enemy::ShowHitFeedback(EnemyPartType type) { ShowHitFeedback(FindLegacyPart(type)); }
void Enemy::ShowHitFeedback(size_t index) {
    if (index<parts_.size()) parts_[index].flashRemaining=0.2f;
}
namespace {
float SideLimbMultiplier(const EnemyParts& parts,EnemyPartType left,EnemyPartType right,float oneLost,float bothLost) {
    // Do not penalize an archetype for limbs it did not spawn with. Multiple
    // pieces using the same canonical side still count as one limb.
    bool leftPresent=false, rightPresent=false, leftAlive=false, rightAlive=false;
    for (const auto& part:parts) {
        const auto type=EnemyProceduralAnimation::AnimationPart(part);
        if (type==left) { leftPresent=true; leftAlive|=!part.Destroyed(); }
        if (type==right) { rightPresent=true; rightAlive|=!part.Destroyed(); }
    }
    const int lost=static_cast<int>(leftPresent && !leftAlive)+static_cast<int>(rightPresent && !rightAlive);
    return lost==2 ? bothLost : (lost==1 ? oneLost : 1.0f);
}
}
bool Enemy::SpecialPartAlive(std::string_view name) const {
    for (const auto& part:parts_) if (part.name==name) return !part.Destroyed();
    return false;
}
bool Enemy::SpecialRemovePart(std::string_view name) {
    if (IsDead()) return false;
    for (size_t i=0;i<parts_.size();++i) if (parts_[i].name==name) {
        auto& p=parts_[i];
        if (p.Destroyed() || p.deathOnZero || !p.usesLocalHp || !p.breakable) return false;
        p.hp=0; // The thrown head has its own pooled object; don't produce a duplicate shard.
        return true;
    }
    return false;
}
bool Enemy::SpecialRestorePart(std::string_view name) {
    if (IsDead()) return false;
    for (size_t i=0;i<parts_.size();++i) if (parts_[i].name==name && parts_[i].Destroyed()) {
        auto& p=parts_[i];
        if (p.detachedOnDeath || !p.usesLocalHp || p.maxHp<=0) return false;
        p.hp=p.maxHp; p.flashRemaining=.18f;
        if (i<visuals_.size()) visuals_[i].visible=true;
        return true;
    }
    return false;
}
yanEngine::Vector3 Enemy::SpecialPartCenter(std::string_view name) const {
    for (size_t i=0;i<parts_.size();++i) if (parts_[i].name==name)
        return EnemyPartTransformPoint((parts_[i].bounds.min+parts_[i].bounds.max)*.5f,PartWorldMatrix(i));
    return position_+yanEngine::Vector3{0,definition_.collisionHeight*.65f,0};
}
float Enemy::SpecialRemainingHp() const {
    float sum=0;
    for (const auto& part:parts_) sum+=part.hp;
    for (const auto& group:parts_.hpGroups) sum+=group.hp;
    return sum;
}
float Enemy::HearingCapability() const {
    if (definition_.special.kind!=EnemySpecial::Kind::Tank) return 1;
    return .5f*(static_cast<float>(SpecialPartAlive("ear_l"))+static_cast<float>(SpecialPartAlive("ear_r")));
}
float Enemy::SpecialVisionMultiplier() const {
    if (definition_.special.kind==EnemySpecial::Kind::Tank)
        return .5f*(static_cast<float>(SpecialPartAlive("eye_l"))+static_cast<float>(SpecialPartAlive("eye_r")));
    if (definition_.special.kind==EnemySpecial::Kind::Shooter) {
        float result=SpecialPartAlive("eye_center") ? .35f : 0.f;
        if (SpecialPartAlive("Head")) {
            if (SpecialPartAlive("eye_l")) result+=.325f;
            if (SpecialPartAlive("eye_r")) result+=.325f;
        }
        return result;
    }
    return 1;
}
float Enemy::MoveSpeedMultiplier() const {
    if (definition_.limbEffects.oneLegMove==1 && definition_.limbEffects.noLegMove==1) return 1;
    return SideLimbMultiplier(parts_,EnemyPartType::LeftLeg,EnemyPartType::RightLeg,
        definition_.limbEffects.oneLegMove,definition_.limbEffects.noLegMove);
}
float Enemy::AttackDamageMultiplier() const {
    if (definition_.limbEffects.oneArmAttack==1 && definition_.limbEffects.noArmAttack==1) return 1;
    return SideLimbMultiplier(parts_,EnemyPartType::LeftArm,EnemyPartType::RightArm,
        definition_.limbEffects.oneArmAttack,definition_.limbEffects.noArmAttack);
}
bool Enemy::TryKnockdown(float impact,const yanEngine::Vector3& direction,uint32_t chainDepth) {
    if (IsDead() || ai_.paused || !knockdown_.Begin(definition_.knockdown,impact,direction,MoveSpeedMultiplier(),chainDepth))
        return false;
    ai_.attacksThisUpdate=0;
    ai_.melee={};
    ai_.currentSpeed=0;
    ai_.navigation={};
    attractionNavigation_.reset();
    return true;
}
bool Enemy::TryChainKnockdown(Enemy& target,const yanEngine::Vector3& direction) {
    if (!IsKnockedDown() || ai_.paused) return false;
    const float impact=knockdown_.ChainImpact(definition_.knockdown,direction);
    if (impact<=0 || !target.TryKnockdown(impact,direction,knockdown_.depth+1)) return false;
    knockdown_.chainSpent=true;
    return true;
}
float Enemy::Update(float dt, const yanEngine::Vector3& playerPosition,const StageWorld* world,float playerEyeHeight,
    int32_t navigationBudget,float speedMultiplier,const std::optional<yanEngine::Vector3>& attraction) {
    const auto previous = position_;
    const bool dead=IsDead();
    speedMultiplier*=MoveSpeedMultiplier();
    float attackDamage=0;
    if (IsKnockedDown()) {
        ai_.attacksThisUpdate=0;
        ai_.currentSpeed=0;
        if (!ai_.paused) {
            const float distance=knockdown_.Advance(dt);
            if (distance>0) {
                yanEngine::Vector3 destination;
                if (EnemyNavigation::FollowSurface(world,position_,position_+knockdown_.direction*distance,
                    definition_.collisionRadius,definition_.collisionHeight,destination)) position_=destination;
                else knockdown_.slideSpeed=0;
            }
        }
        animation_.Advance(ai_.paused ? 0.0f : dt,false,parts_);
        UpdateVisuals(dt);
        return 0;
    }
    if (attraction && !dead && !ai_.paused && ai_.settings.moveSpeed>0 && speedMultiplier>0) {
        if (!attractionNavigation_) attractionNavigation_.emplace();
        ai_.melee={};
        ai_.attacksThisUpdate=0;
        ai_.cooldown=std::max(0.0f,ai_.cooldown-dt);
        attractionNavigation_->Move(position_,rotation_,*attraction,ai_.settings.moveSpeed*speedMultiplier,dt,world,
            definition_.collisionRadius,definition_.collisionHeight,navigationBudget);
        ai_.currentSpeed=dt>0 ? EnemyAI::DistanceXZ(previous,position_)/dt : 0;
    } else {
        if (attractionNavigation_) {
            attractionNavigation_.reset();
            ai_.navigation={};
        }
        const float view=ai_.settings.senses.viewDistance;
        ai_.settings.senses.viewDistance=view*SpecialVisionMultiplier();
        attackDamage=ai_.Update(position_,rotation_,playerPosition,dt,dead,world,
            definition_.collisionRadius,definition_.collisionHeight,playerEyeHeight,navigationBudget,speedMultiplier);
        ai_.settings.senses.viewDistance=view;
    }
    const bool moving = !IsDead() && std::hypot(position_.x-previous.x, position_.z-previous.z) > 1e-6f;
    animation_.Advance(dt, moving, parts_);
    UpdateVisuals(dt);
    return attackDamage*AttackDamageMultiplier();
}
void Enemy::UpdateVisuals(float dt) {
    blastHitTime_ = std::max(0.0f, blastHitTime_ - std::max(0.0f, dt));
    explosionTime_ = std::max(0.0f, explosionTime_ - std::max(0.0f, dt));
    attackFlash_ = std::max(0.0f, attackFlash_-dt);
    for (auto& face : faceShards_) face.motion.Update(dt);
    std::erase_if(faceShards_, [](const auto& face) { return !face.motion.Active(); });
    TrimFacePool(0);
    for (auto& detached : detachedParts_) {
        detached.motion.Update(dt);
        detached.object->SetTranslate(detached.motion.Translation());
        detached.object->SetRotate(detached.motion.rotation);
        detached.object->Update(dt);
    }
    std::erase_if(detachedParts_, [](const auto& part) { return !part.motion.Active(); });
    for (auto& part:parts_) part.flashRemaining=std::max(0.0f,part.flashRemaining-std::max(0.0f,dt));
    object_.SetTranslate(position_);
    object_.SetRotate(rotation_);
    const auto visualScale=definition_.VisualScale(scale_)*specialScale_;
    object_.SetScale(visualScale);
    object_.SetMaterialColor(blastHitTime_ > 0 ? yanEngine::Vector4{1, .08f, .02f, 1} : yanEngine::Vector4{1,1,1,1});
    object_.SetEnableLighting(blastHitTime_ > 0 ? 0 : 1);
    object_.Update(dt);
    if (typeMarker_ && !IsDead()) {
        const auto& marker=definition_.typeMarker;
        typeMarker_->SetTranslate(EnemyPartTransformPoint(marker.offset,object_.GetWorldMatrix()));
        typeMarker_->SetRotate(rotation_);
        typeMarker_->SetScale({marker.scale.x*visualScale.x,marker.scale.y*visualScale.y,marker.scale.z*visualScale.z});
        typeMarker_->Update(dt);
    }
    // The base object retains the gameplay transform. Part raycasts and debug
    // boxes use the same animated matrices as the following render objects.
    auto pose = animation_.Sample(parts_, visualScale, !IsDead(), ai_.melee);
    pose.guard=specialGuard_;
    pose.root.m[3][1]+=specialLift_;
    if (specialMotion_!=0 && !definition_.special.alarmObject) pose.root.m[3][1]+=specialMotion_;
    const float fallTilt=IsKnockedDown() ? knockdown_.Tilt() : 0.0f;
    if (fallTilt>0) {
        const float c=std::cos(rotation_.y), s=std::sin(rotation_.y);
        const float localX=c*knockdown_.direction.x-s*knockdown_.direction.z;
        const float localZ=s*knockdown_.direction.x+c*knockdown_.direction.z;
        const auto fall=yanEngine::Matrix4x4::RotateXYZ(fallTilt*localZ,0,-fallTilt*localX);
        pose.root=yanEngine::Matrix4x4::Multiply(pose.root,fall);
        // Keep the complete transformed body at or above its floor plane.
        float lowest=0;
        for (const auto& part : parts_) {
            if (part.Destroyed()) continue;
            const auto transform=animation_.TransformFor(pose,&part,visualScale,{},{});
            const auto matrix=yanEngine::Matrix4x4::MakeAffineMatrix(visualScale,transform.rotate,transform.translate);
            for (int corner=0; corner<8; ++corner) {
                const yanEngine::Vector3 point{(corner&1) ? part.bounds.max.x : part.bounds.min.x,
                    (corner&2) ? part.bounds.max.y : part.bounds.min.y,
                    (corner&4) ? part.bounds.max.z : part.bounds.min.z};
                lowest=std::min(lowest,EnemyPartTransformPoint(point,matrix).y);
            }
        }
        pose.root.m[3][1]-=lowest;
    }
    if (!splitVisuals_ && fallbackVisual_) {
        const auto render = animation_.TransformFor(pose, nullptr, visualScale, rotation_, position_);
        fallbackVisual_->SetTranslate(render.translate); fallbackVisual_->SetRotate(render.rotate);
        fallbackVisual_->SetScale(visualScale);
        fallbackVisual_->SetMaterialColor(blastHitTime_ > 0 ? yanEngine::Vector4{1,.08f,.02f,1} : yanEngine::Vector4{1,1,1,1});
        fallbackVisual_->SetEnableLighting(blastHitTime_ > 0 ? 0 : 1);
        fallbackVisual_->Update(dt);
    }
    for (size_t i = 0; i < visuals_.size(); ++i) {
        if (!visuals_[i].object) continue;
        auto& obj = *visuals_[i].object;
        const auto render = animation_.TransformFor(pose, &parts_[i], visualScale, rotation_, position_);
        const bool importedBindPose=asset_ && asset_->source->model && fallTilt<=0;
        obj.SetTranslate(importedBindPose ? position_ : render.translate);
        obj.SetRotate(importedBindPose ? rotation_ : render.rotate);
        obj.SetScale(visualScale);
        yanEngine::Vector4 color{1,1,1,1};
        switch (parts_[i].DamageState()) {
        case EnemyPartDamageState::LightDamage: color = {1,.67f,.67f,1}; break;
        case EnemyPartDamageState::HeavyDamage: color = {1,.18f,.18f,1}; break;
        case EnemyPartDamageState::Critical: color = {.59f,.06f,.06f,1}; break;
        default: break;
        }
        if (definition_.special.alarmObject) {
            const float glow=.58f+.4f*std::sin(specialMotion_*14.f);
            color={1,glow*.48f,glow*.27f,1};
        }
        if (specialTint_>0) { color.y*=1.f-.58f*specialTint_; color.z*=1.f-.68f*specialTint_; }
        if (parts_[i].flashRemaining>0) color={1,1,.3f,1};
        if (blastHitTime_ > 0) color = {1, .08f, .02f, 1};
        obj.SetEnableLighting(blastHitTime_ > 0 ? 0 : 1);
        obj.SetMaterialColor(color);
        obj.Update(dt);
    }
}

void Enemy::SetPartVisible(EnemyPartType type, bool visible) {
    for (auto& visual : visuals_) if (visual.type == type) visual.visible = visible;
}
void Enemy::DrawExplosion() {
    if (!explosionVisual_ || explosionTime_ <= 0) return;
    // 半径を拡大する演出にすると判定範囲と食い違うため、大きさは固定して透明度だけ下げる。
    const float radius = definition_.explosionRadius;
    explosionVisual_->SetTranslate(explosionCenter_);
    explosionVisual_->SetScale({radius, radius, radius});
    explosionVisual_->SetMaterialColor({1.0f, .3f, .025f, .3f * explosionTime_ / kExplosionDuration});
    explosionVisual_->Update(0);
    explosionVisual_->Draw();
}

void Enemy::ApplySceneLight(yanEngine::Object3d& object) {
    object.SetSceneLight(sceneLight_);
    if (sceneLight_) object.SetEnableLighting(2); // Soft fill while retaining the spot's directional shading.
}

void Enemy::Draw(bool showMarker,float cameraClearance) {
    // In the death FPS view, suppress only meshes touching the eye/near plane.
    // Use animated render bounds, not the smaller gameplay movement cylinder.
    const auto visible=[&](yanEngine::Object3d& object) {
        yanEngine::AABB bounds{};
        return cameraClearance<=0 || !camera_ || !object.GetModel() || !object.GetModel()->GetLocalAABB(bounds) ||
            !firstPersonCamera::NearBounds(camera_->GetTranslate(),yanEngine::TransformAABB(bounds,object.GetWorldMatrix()),cameraClearance);
    };
    if (showMarker && typeMarker_ && !IsDead() && visible(*typeMarker_)) typeMarker_->Draw();
    DrawFaces(cameraClearance);
    for (auto& detached : detachedParts_) {
        ApplySceneLight(*detached.object);
        if (visible(*detached.object)) detached.object->Draw();
    }
    if (!splitVisuals_) {
        if (!IsDead()) {
            auto& visual = fallbackVisual_ ? *fallbackVisual_ : object_;
            ApplySceneLight(visual);
            if (visible(visual)) visual.Draw();
        }
        return;
    }
    for (size_t i = 0; i < visuals_.size(); ++i) {
        const auto& visual = visuals_[i];
        if (visual.object && visual.visible && parts_[i].DamageState() != EnemyPartDamageState::Destroyed) {
            ApplySceneLight(*visual.object);
            if (visible(*visual.object)) visual.object->Draw();
        }
    }
}

void Enemy::DrawDirectionalShadow(yanEngine::DirectionalShadowMap& shadow) {
    if (!faceShards_.empty() && faceBatch_) faceBatch_->DrawDirectionalShadow(shadow);
    for (auto& detached : detachedParts_) detached.object->DrawDirectionalShadow(shadow);
    if (!splitVisuals_) {
        if (!IsDead()) (fallbackVisual_ ? *fallbackVisual_ : object_).DrawDirectionalShadow(shadow);
        return;
    }
    for (size_t i=0;i<visuals_.size();++i) {
        const auto& visual=visuals_[i];
        if (visual.object && visual.visible && !parts_[i].Destroyed()) visual.object->DrawDirectionalShadow(shadow);
    }
}

#ifdef USE_IMGUI
#include "EnemyDebugProjection.h"
#endif
void Enemy::DrawImGui() {
#ifdef USE_IMGUI
    ImGui::Text("Enemy ID: %s | Definition ID: %s | Type: %s", id_.c_str(), definition_.id.c_str(), EnemyTypeName(definition_.type));
    ImGui::Text("HP Multiplier: %.2f", definition_.hpMultiplier);
    for (const auto& part : parts_) if (part.role == EnemyPartRole::Body)
        ImGui::Text("Body HP: %.0f / %.0f | Last blast damage received: %.0f", part.hp, part.maxHp, lastBlastDamage_);
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    // Change only dimensions: ApplyDefinition would reset HP and AI state.
    float uniform=definition_.visualScaleMultiplier.x;
    if (ImGui::DragFloat("Visual Scale (Uniform)",&uniform,.005f,.01f,5.0f,"%.3f",ImGuiSliderFlags_AlwaysClamp) && std::isfinite(uniform))
        definition_.visualScaleMultiplier={uniform,uniform,uniform};
    float components[]{definition_.visualScaleMultiplier.x,definition_.visualScaleMultiplier.y,definition_.visualScaleMultiplier.z};
    if (ImGui::DragFloat3("Visual Scale XYZ",components,.005f,.01f,5.0f,"%.3f",ImGuiSliderFlags_AlwaysClamp) &&
        std::isfinite(components[0]) && std::isfinite(components[1]) && std::isfinite(components[2]))
        definition_.visualScaleMultiplier={components[0],components[1],components[2]};
    float radius=definition_.collisionRadius,height=definition_.collisionHeight;
    if (ImGui::DragFloat("Collision Radius",&radius,.01f,.01f,20.0f,"%.3f",ImGuiSliderFlags_AlwaysClamp) && std::isfinite(radius))
        definition_.collisionRadius=radius;
    if (ImGui::DragFloat("Collision Height",&height,.01f,.01f,20.0f,"%.3f",ImGuiSliderFlags_AlwaysClamp) && std::isfinite(height))
        definition_.collisionHeight=height;
    if (ImGui::Button("Save Dimensions to JSON")) {
        std::string error;
        dimensionFileStatus_=SaveEnemyDimensions("resources/Data/enemies.json",definition_,error) ?
            "Saved dimensions for "+definition_.id+". Restart applies them to all instances." : "Save failed: "+error;
    }
    ImGui::SameLine();
    if (ImGui::Button("Load Dimensions from JSON")) {
        std::string error;
        dimensionFileStatus_=LoadEnemyDimensions("resources/Data/enemies.json",definition_,error) ?
            "Loaded dimensions for "+definition_.id : "Load failed: "+error;
    }
    if (!dimensionFileStatus_.empty()) ImGui::TextWrapped("%s",dimensionFileStatus_.c_str());
    ImGui::TextWrapped("Live preview / Load: selected enemy only, including while F1-paused. Save: visualScale + collisionRadius + collisionHeight for this type in resources/Data/enemies.json. HP and AI are preserved.");
#endif
    const auto visualScale=definition_.VisualScale(scale_);
    ImGui::Text("Visual Scale: %.2f, %.2f, %.2f (multiplier)", definition_.visualScaleMultiplier.x, definition_.visualScaleMultiplier.y, definition_.visualScaleMultiplier.z);
    ImGui::Text("Effective Model Scale: %.2f, %.2f, %.2f", visualScale.x, visualScale.y, visualScale.z);
    ImGui::Text("Collision Radius: %.3f | Collision Height: %.3f (world)", definition_.collisionRadius, definition_.collisionHeight);
    ImGui::Checkbox("Show Enemy Movement Collider", &showMovementCollider_);
    if (definition_.IsRanged()) {
        ImGui::Text("Min Range: %.2f | Preferred Range: %.2f | Max Range: %.2f", definition_.minRange, definition_.preferredRange, definition_.maxRange);
        ImGui::Text("Projectile Speed: %.2f", definition_.projectileSpeed);
    }
    if (definition_.type==EnemyType::Bomber) {
        ImGui::Checkbox("Show Explosion Range (orange)", &showExplosionRange_);
        ImGui::Text("Body shot detonates | Explosion Radius: %.2f | Damage: %.2f (player + enemies)", definition_.explosionRadius, definition_.explosionDamage);
    }
    ImGui::Text("Enemy State: %s | Distance: %.2f", EnemyStateName(GetState()), ai_.distance);
    if (ImGui::Checkbox("Procedural Animation", &animation_.settings.enabled)) UpdateVisuals(0);
    if (ImGui::TreeNode("Arm Pose Tuning")) {
        bool changed = ImGui::SliderFloat("Arm Lower Angle (radians)", &animation_.settings.armLowerAngle, 0, 1.5707963f);
        changed |= ImGui::SliderFloat("Arm Swing (radians)", &animation_.settings.armSwing, 0, .35f);
        if (changed) UpdateVisuals(0);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Crawl Pose Tuning")) {
        auto& tuning = animation_.settings;
        bool changed = ImGui::SliderFloat("Prone Angle (radians)", &tuning.crawlForwardLean, 1.0f, 1.5707963f);
        changed |= ImGui::SliderFloat("Crawl Ground Clearance", &tuning.crawlGroundClearance, 0, .10f);
        changed |= ImGui::SliderFloat("Crawl Arm Reach", &tuning.crawlArmReach, .5f, 1.4f);
        changed |= ImGui::SliderFloat("Crawl Arm Stroke", &tuning.crawlArmStroke, 0, .4f);
        changed |= ImGui::SliderFloat("Crawl Speed (Hz)", &tuning.crawlHz, .2f, 3);
        if (changed) UpdateVisuals(0);
        ImGui::TreePop();
    }
    const auto locomotion = EnemyProceduralAnimation::Classify(parts_);
    ImGui::Text("Movement Pose: %s", locomotion == EnemyLocomotionPose::Normal ? "Normal" :
        locomotion == EnemyLocomotionPose::Crawl ? "Crawl" :
        locomotion == EnemyLocomotionPose::MissingLeftLeg ? "Missing Left Leg" : "Missing Right Leg");
    ImGui::Text("Last Enemy Attack: %s | Attack Count: %llu", attackFlash_ > 0 ? "HIT" : "-", attackCount_);
    ImGui::Text("Last applied damage: %.0f | Attack Cooldown: %.2f", lastAttackDamage_, ai_.cooldown);
    ImGui::Text("Limb Effects: movement x%.2f, attack x%.2f%s",MoveSpeedMultiplier(),AttackDamageMultiplier(),
        animation_.IsReactingToBreak() ? " (break reaction)" : "");
    ImGui::Checkbox("Show Enemy Hearing (cyan)", &showHearingRange_);
    ImGui::SliderFloat("Hearing Range", &ai_.settings.senses.hearingRange, 0, 100);
    ImGui::SliderFloat("Hearing Sensitivity", &ai_.settings.senses.hearingSensitivity, 0, 4);
    if (ai_.hasHeardSound) ImGui::Text("Last Sound: (%.2f, %.2f, %.2f)%s",ai_.lastHeard.x,ai_.lastHeard.y,ai_.lastHeard.z,
        ai_.investigatingSound ? " (investigating)" : "");
    ImGui::SliderFloat("Detection Range", &ai_.settings.senses.viewDistance, 1, 50);
    ImGui::SliderFloat("Attack Range", &ai_.settings.attackRange, .2f, 30);
    ImGui::SliderFloat("Enemy Move Speed", &ai_.settings.moveSpeed, 0, 10);
    ImGui::SliderFloat("Attack Damage", &ai_.settings.attackDamage, 0, 50);
    ImGui::SliderFloat("Attack Interval", &ai_.settings.attackInterval, .1f, 5);
    ImGui::TextUnformatted(splitVisuals_ ? "Visuals: six separate assets" : "Visuals: original Boss (parts unavailable)");
    if (splitVisuals_) {
        for (auto& visual : visuals_) {
            ImGui::PushID(static_cast<int>(visual.type));
            ImGui::Checkbox(parts_[static_cast<size_t>(&visual-visuals_.data())].name.c_str(), &visual.visible);
            ImGui::PopID();
        }
    }
    int mode=static_cast<int>(breakMode_);
    if (ImGui::Combo("Break Mode", &mode, "Chunk\0Face\0")) breakMode_=static_cast<FragmentMode>(mode);
    ImGui::SliderInt("Max Active Face Shards Per Enemy", &maxActiveFaces_, 1, static_cast<int>(kFaceCapacity));
    ImGui::SliderInt("Max Face Shards Per Break", &maxFacesPerBreak_, 1, static_cast<int>(kFaceCapacity));
    ImGui::SliderFloat("Face Shard Lifetime", &faceLifetime_, .1f, 15);
    ImGui::Text("Active Faces (this Enemy): %zu", faceShards_.size());
    if (ImGui::TreeNode("Detached Part")) {
        ImGui::Text("Active: %zu (settings apply to new parts)", detachedParts_.size());
        ImGui::Text("Max active across all Enemies: %zu", kMaxFragments);
        ImGui::SliderFloat("Fragment Spread", &spreadPower_, 0, 6);
        ImGui::SliderFloat("Fragment Outward", &outwardPower_, 0, 6);
        ImGui::SliderFloat("Launch Power", &detachedSettings_.launchPower, 0, 20);
        ImGui::SliderFloat("Upward Power", &detachedSettings_.upwardPower, 0, 10);
        ImGui::SliderFloat("Gravity", &detachedSettings_.gravity, -30, -1);
        ImGui::SliderFloat("Life Time", &detachedSettings_.lifeTime, .1f, 15);
        ImGui::SliderFloat("Bounce", &detachedSettings_.bounce, 0, .8f);
        ImGui::SliderFloat("Angular Velocity Scale", &detachedSettings_.angularVelocityScale, 0, 3);
        ImGui::TreePop();
    }
    ImGui::TextUnformatted("Enemy Parts");
    for (const auto& group:parts_.hpGroups)
        ImGui::Text("Group %s: %.0f / %.0f%s",group.id.c_str(),group.hp,group.maxHp,group.deathOnZero?" (death at zero)":"");
    for (const auto& part : parts_) {
        ImGui::Text("Role: %s | Local: %s | Breakable: %s",EnemyPartRoleName(part.role),part.usesLocalHp?"yes":"no",part.breakable?"yes":"no");
        if (part.sharedGroup<parts_.hpGroups.size()) ImGui::Text("Shared: %s x %.2f",parts_.hpGroups[part.sharedGroup].id.c_str(),part.sharedDamageRate);
        ImGui::Text("%-8s %.0f / %.0f | %s | Damage %.0f%%", part.name.c_str(),
            part.hp, part.maxHp, EnemyPartDamageStateName(part.DamageState()), part.DamageRate() * 100.0f);
    }
    ImGui::Checkbox("Show Enemy Part Colliders", &showPartColliders_);
    if (ImGui::TreeNode("Enemy Transform (part alignment test)")) {
        ImGui::DragFloat3("Enemy Position",&position_.x,0.05f);
        ImGui::DragFloat3("Enemy Rotation (radians)",&rotation_.x,0.01f);
        ImGui::SliderFloat3("Enemy Scale",&scale_.x,0.1f,5.0f);
        ImGui::TextUnformatted("Left/Right are the enemy's own sides. Wireframe color shows damage; hit flashes thicker.");
        ImGui::TreePop();
    }
#endif
}
void Enemy::DrawPartDebug(const yanEngine::Matrix4x4& vp,const yanEngine::Vector2& screenMin,const yanEngine::Vector2& screenMax, bool forceParts, bool forceMovement, bool rangeOnly) const {
#ifdef USE_IMGUI
    if (!hasHitBox_) return;
    auto* draw=ImGui::GetForegroundDrawList();
    draw->PushClipRect({screenMin.x,screenMin.y},{screenMax.x,screenMax.y},true);
    const bool movement = !rangeOnly && (showMovementCollider_ || forceMovement) && !IsDead();
    const bool explosion = showExplosionRange_ && definition_.type == EnemyType::Bomber && !IsDead();
    const auto project = [&](const yanEngine::Vector4& point) {
        return enemyDebugProjection::ToScreen(point, {screenMin.x, screenMin.y}, {screenMax.x, screenMax.y});
    };
    const bool hearing = showHearingRange_ && !IsDead();
    if (movement || explosion || hearing) {
        // This upright cylinder represents movement/separation, not the shootable parts.
        const auto line = [&](const yanEngine::Vector3& from, const yanEngine::Vector3& to, ImU32 color) {
            auto a = enemyDebugProjection::ToClip(from, vp);
            auto b = enemyDebugProjection::ToClip(to, vp);
            if (enemyDebugProjection::ClipLine(a, b)) {
                draw->AddLine(project(a), project(b), color, enemyDebugProjection::kWireLineWidthPixels);
            }
        };
        if (movement) {
        constexpr int32_t segments=32;
        const yanEngine::Vector3 height{0,definition_.collisionHeight,0};
        for (int32_t i=0;i<segments;++i) {
            const float angle=static_cast<float>(i)*6.28318530718f/static_cast<float>(segments);
            const float next=static_cast<float>(i+1)*6.28318530718f/static_cast<float>(segments);
            const auto a=position_+yanEngine::Vector3{std::cos(angle)*definition_.collisionRadius,0,std::sin(angle)*definition_.collisionRadius};
            const auto b=position_+yanEngine::Vector3{std::cos(next)*definition_.collisionRadius,0,std::sin(next)*definition_.collisionRadius};
            line(a,b,IM_COL32(70,255,170,255)); line(a+height,b+height,IM_COL32(70,255,170,255));
            if (i%8==0) line(a,a+height,IM_COL32(70,255,170,255));
        }
        }
        if (hearing) {
            constexpr int segments=32;
            constexpr ImU32 rangeColor=IM_COL32(30,200,255,180), eventColor=IM_COL32(50,255,255,255);
            const float radius=ai_.HearingRange(HearingCapability()), turn=6.28318530718f;
            const auto center=position_+yanEngine::Vector3{0,.05f,0};
            if (radius>0) for (int i=0;i<segments;++i) {
                const float a=i*turn/segments,b=(i+1)*turn/segments;
                const float x=std::cos(a)*radius,y=std::sin(a)*radius,nx=std::cos(b)*radius,ny=std::sin(b)*radius;
                line(center+yanEngine::Vector3{x,0,y},center+yanEngine::Vector3{nx,0,ny},rangeColor);
                line(center+yanEngine::Vector3{x,y,0},center+yanEngine::Vector3{nx,ny,0},rangeColor);
                line(center+yanEngine::Vector3{0,x,y},center+yanEngine::Vector3{0,nx,ny},rangeColor);
            }
            if (ai_.hasHeardSound) {
                const auto point=ai_.lastHeard+yanEngine::Vector3{0,.05f,0};
                line(center,point,eventColor);
                for (const auto axis:{yanEngine::Vector3{.25f,0,0},yanEngine::Vector3{0,.25f,0},yanEngine::Vector3{0,0,.25f}})
                    line(point-axis,point+axis,eventColor);
            }
        }
        if (explosion) {
            // 判定は球なので水平円だけでなく縦の円も描き、高低差を含む範囲を示す。
            const auto center = ExplosionCenter();
            const float radius = definition_.explosionRadius;
            constexpr int32_t segments = 64;
            for (int32_t i = 0; i < segments; ++i) {
                const float a = static_cast<float>(i) * 6.28318530718f / segments;
                const float b = static_cast<float>(i + 1) * 6.28318530718f / segments;
                const float x = std::cos(a)*radius, y = std::sin(a)*radius;
                const float nx = std::cos(b)*radius, ny = std::sin(b)*radius;
                const ImU32 color = IM_COL32(255,150,40,230);
                line(center+yanEngine::Vector3{x,0,y},center+yanEngine::Vector3{nx,0,ny},color);
                line(center+yanEngine::Vector3{x,y,0},center+yanEngine::Vector3{nx,ny,0},color);
                line(center+yanEngine::Vector3{0,x,y},center+yanEngine::Vector3{0,nx,ny},color);
            }
        }
    }
    if (rangeOnly) { draw->PopClipRect(); return; }
    for (size_t index=0;index<parts_.size();++index) {
        const auto& part=parts_[index];
        if (part.DamageState() == EnemyPartDamageState::Destroyed) continue;
        if (splitVisuals_ && (index>=visuals_.size() || !visuals_[index].visible || !visuals_[index].object)) continue;
        if (!(showPartColliders_ || forceParts) && part.flashRemaining<=0) continue;
        const auto matrix=yanEngine::Matrix4x4::Multiply(PartWorldMatrix(index),vp);
        yanEngine::Vector4 corners[8];
        for (int32_t i=0;i<8;++i) {
            const yanEngine::Vector3 p{(i&1)?part.bounds.max.x:part.bounds.min.x,
                (i&2)?part.bounds.max.y:part.bounds.min.y,(i&4)?part.bounds.max.z:part.bounds.min.z};
            corners[i] = enemyDebugProjection::ToClip(p, matrix);
        }
        ImU32 color = IM_COL32(255,255,255,255);
        switch (part.DamageState()) {
        case EnemyPartDamageState::LightDamage: color = IM_COL32(255,170,170,255); break;
        case EnemyPartDamageState::HeavyDamage: color = IM_COL32(255,45,45,255); break;
        case EnemyPartDamageState::Critical: color = IM_COL32(150,15,15,255); break;
        case EnemyPartDamageState::Destroyed: color = IM_COL32(160,80,255,255); break;
        default: break;
        }
        for(int32_t i=0;i<8;++i) for(int32_t bit:{1,2,4}) {
            if (i&bit) continue;
            auto a = corners[i], b = corners[i|bit];
            if (enemyDebugProjection::ClipLine(a, b)) {
                draw->AddLine(project(a), project(b), color, part.flashRemaining>0?3.0f:1.0f);
            }
        }
        if((showPartColliders_ || forceParts) && corners[7].z>=0 && corners[7].w>enemyDebugProjection::kMinPerspectiveW)
            draw->AddText(project(corners[7]),color,part.name.c_str());
    }
    draw->PopClipRect();
#else
    (void)rangeOnly; (void)forceParts; (void)forceMovement; (void)vp; (void)screenMin; (void)screenMax;
#endif
}

void Enemy::TrimFacePool(size_t reserve) {
    // Each enemy owns a separate face buffer. A new death burst must not evict
    // another enemy's shards before their lifetime expires.
    const size_t limit=static_cast<size_t>(std::clamp(maxActiveFaces_,1,static_cast<int>(kFaceCapacity)));
    const size_t available=limit-std::min(reserve,limit);
    if (faceShards_.size()>available)
        faceShards_.erase(faceShards_.begin(),faceShards_.begin()+(faceShards_.size()-available));
}
bool Enemy::SpawnFaces(size_t part, const yanEngine::Vector3& direction,bool deathBurst) {
    const auto& source=parts_[part].geometry ? parts_[part].geometry->faces : faceData_[part];
    if (source.empty() || !faceBatch_) return false;
    const auto& visual=*visuals_[part].object;
    const auto world=yanEngine::Matrix4x4::MakeAffineMatrix(visual.GetScale(),visual.GetRotate(),visual.GetTranslate());
    yanEngine::AABB partBounds{};
    if (!visual.GetModel()->GetLocalAABB(partBounds)) return false;
    const auto partCenter=EnemyPartTransformPoint((partBounds.min+partBounds.max)*.5f,world);
    // Share the death burst budget across the body so later legs do not evict
    // all of the head/torso shards spawned earlier in this same frame.
    const size_t budget=deathBurst ? std::max(size_t{1},static_cast<size_t>(maxActiveFaces_)/std::max(size_t{1},parts_.size()))
        : static_cast<size_t>(maxActiveFaces_);
    const size_t count=std::min({source.size(),static_cast<size_t>(maxFacesPerBreak_),budget});
    std::uniform_real_distribution<float> random(-1,1);
    std::uniform_real_distribution<float> spin(2,6);
    auto config=detachedSettings_; config.lifeTime=faceLifetime_;
    for (size_t i=0;i<count;++i) {
        FaceShard shard;
        const auto& triangle=source[i*source.size()/count]; // even selection, no duplicates
        std::array<yanEngine::Vector3,3> points;
        for (size_t v=0;v<3;++v) points[v]=EnemyPartTransformPoint(triangle[v],world);
        const auto center=(points[0]+points[1]+points[2])*(1.0f/3);
        yanEngine::AABB bounds{points[0]-center,points[0]-center};
        for (size_t v=0;v<3;++v) {
            shard.vertices[v]=points[v]-center;
            const auto& p=shard.vertices[v];
            bounds.min={std::min(bounds.min.x,p.x),std::min(bounds.min.y,p.y),std::min(bounds.min.z,p.z)};
            bounds.max={std::max(bounds.max.x,p.x),std::max(bounds.max.y,p.y),std::max(bounds.max.z,p.z)};
        }
        const auto angular=[&]() {return spin(random_)*(random(random_)<0?-1.0f:1.0f);};
        shard.motion.Initialize(bounds,center,{}, {1,1,1},direction,parts_[part].type,{angular(),angular(),angular()},config);
        shard.motion.pivot={}; shard.motion.position=center;
        const auto outward=center-partCenter;
        const float length=std::hypot(outward.x,outward.y,outward.z);
        shard.motion.velocity=shard.motion.velocity+yanEngine::Vector3{random(random_),random(random_),random(random_)}*spreadPower_;
        if (length>1e-5f) shard.motion.velocity=shard.motion.velocity+outward*(outwardPower_/length);
        if (deathBurst) {
            // A face is a light shard, not a heavy torso/leg. Give every shard
            // horizontal travel and lift; downward limb directions must not
            // drive the burst straight into the floor.
            const float angle=random(random_)*std::numbers::pi_v<float>;
            yanEngine::Vector3 scatter{direction.x*.6f+std::cos(angle),0,direction.z*.6f+std::sin(angle)};
            const float horizontal=std::hypot(scatter.x,scatter.z);
            scatter=horizontal>1e-5f ? scatter*(1/horizontal) : yanEngine::Vector3{1,0,0};
            const float speed=5.5f+random(random_)*1.5f;
            shard.motion.velocity=scatter*speed;
            shard.motion.velocity.y=5.5f+random(random_)*1.5f;
        }
        TrimFacePool(1);
        shard.spawnOrder=nextSpawnOrder_++;
        faceShards_.push_back(shard);
    }
    return true;
}
void Enemy::DrawFaces(float cameraClearance) {
    if (faceShards_.empty() || !faceBatch_) return;
    const bool stageLit = common_->GetLightingEnvironment() != nullptr;
    uint32_t index=0;
    for (const auto& shard : faceShards_) {
        const auto matrix=yanEngine::Matrix4x4::MakeAffineMatrix({1,1,1},shard.motion.rotation,shard.motion.position);
        if (cameraClearance>0 && camera_ && firstPersonCamera::NearBounds(camera_->GetTranslate(),
            yanEngine::TransformAABB(shard.motion.bounds,matrix),cameraClearance)) continue;
        std::array<yanEngine::Vector3, 3> points;
        for (size_t i = 0; i < points.size(); ++i) points[i] = EnemyPartTransformPoint(shard.vertices[i], matrix);
        // Opposite winding gets an opposite normal on the double-sided triangle.
        const auto front = stageLit ? yanEngine::Matrix4x4::Normalize(yanEngine::Matrix4x4::Cross(points[1] - points[0], points[2] - points[0])) : yanEngine::Vector3{};
        const auto back = front * -1.0f;
        for (int32_t i : {0, 1, 2}) faceModel_->UpdateVertexPosition(index++, points[i], stageLit ? &front : nullptr);
        for (int32_t i : {2, 1, 0}) faceModel_->UpdateVertexPosition(index++, points[i], stageLit ? &back : nullptr);
    }
    for (;index<kFaceCapacity*6;++index) faceModel_->UpdateVertexPosition(index,{});
    // Vertices are world-space, but WVP must follow the current FPS camera every frame.
    faceBatch_->Update(0);
    faceBatch_->SetEnableLighting(stageLit ? 3 : 0);
    ApplySceneLight(*faceBatch_);
    faceBatch_->Draw();
}

#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
Enemy::DebugState Enemy::CaptureDebug() const {
    DebugState state;
    state.definition=definition_; state.ai=ai_; state.parts=parts_;
    state.attractionNavigation=attractionNavigation_;
    state.animation=animation_;
    state.knockdown=knockdown_;
    state.specialGuard=specialGuard_; state.specialLift=specialLift_; state.specialMotion=specialMotion_;
    state.specialTint=specialTint_; state.specialScale=specialScale_;
    state.position=position_; state.rotation=rotation_; state.scale=scale_;
    state.spawnId=spawnId_; state.trigger=spawnTriggerId_; state.nextOrder=nextSpawnOrder_;
    state.blastHitTime=blastHitTime_; state.lastBlastDamage=lastBlastDamage_;
    state.explosionTime=explosionTime_; state.explosionCenter=explosionCenter_;
    state.attacks=attackCount_; state.damage=lastAttackDamage_; state.flash=attackFlash_; state.random=random_;
    state.exploded=exploded_; state.splitVisuals=splitVisuals_; state.hasHitBox=hasHitBox_;
    state.asset=asset_; state.models.resize(visuals_.size()); state.visible.resize(visuals_.size());
    state.visualTransforms.resize(visuals_.size());
    for (size_t i=0;i<visuals_.size();++i) {
        state.models[i]=visuals_[i].object ? visuals_[i].object->GetModel() : nullptr;
        state.visible[i]=visuals_[i].visible;
        if (visuals_[i].object) state.visualTransforms[i]={visuals_[i].object->GetScale(),
            visuals_[i].object->GetRotate(),visuals_[i].object->GetTranslate()};
    }
    for (const auto& part : detachedParts_) state.detached.push_back({part.object->GetModel(),part.motion,part.spawnOrder});
    state.faces=faceShards_; state.breakMode=breakMode_; state.detachedSettings=detachedSettings_;
    state.maxFaces=maxActiveFaces_; state.facesPerBreak=maxFacesPerBreak_; state.faceLifetime=faceLifetime_;
    state.spread=spreadPower_; state.outward=outwardPower_;
    return state;
}
void Enemy::RestoreDebug(const DebugState& state) {
    definition_=state.definition; ai_=state.ai; parts_=state.parts;
    attractionNavigation_=state.attractionNavigation;
    animation_=state.animation;
    knockdown_=state.knockdown;
    SpecialPresentation(state.specialGuard,state.specialLift,state.specialMotion,state.specialTint,state.specialScale);
    asset_=state.asset; visuals_.resize(parts_.size());
    exploded_=state.exploded; splitVisuals_=state.splitVisuals; hasHitBox_=state.hasHitBox;
    position_=state.position; rotation_=state.rotation; scale_=state.scale;
    SetSpawnIdentity(state.spawnId,state.trigger); nextSpawnOrder_=state.nextOrder;
    blastHitTime_=state.blastHitTime; lastBlastDamage_=state.lastBlastDamage;
    explosionTime_=state.explosionTime; explosionCenter_=state.explosionCenter;
    attackCount_=state.attacks; lastAttackDamage_=state.damage; attackFlash_=state.flash; random_=state.random;
    const auto create=[&](yanEngine::Model* model) {
        auto object=std::make_unique<yanEngine::Object3d>(); object->Initialize(common_,dx_); object->SetCamera(camera_);
        object->SetModel(model); object->StopAnimation(); object->SetEnableLighting(1);
        object->SetDirection({.3f,-1,.5f}); object->SetIntensity(1); object->SetPointLightIntensity(0); object->SetSpotLightIntensity(0);
        return object;
    };
    for (size_t i=0;i<visuals_.size();++i) {
        if (state.models[i] && visuals_[i].object) visuals_[i].object->SetModel(state.models[i]);
        else if (state.models[i]) visuals_[i].object=create(state.models[i]);
        visuals_[i].type=parts_[i].type; visuals_[i].visible=state.visible[i];
    }
    detachedParts_.clear();
    for (const auto& part : state.detached) {
        DetachedEnemyPart detached; detached.object=create(part.model); detached.motion=part.motion; detached.spawnOrder=part.order;
        detached.object->SetScale(part.motion.scale); detached.object->SetMaterialColor({.59f,.06f,.06f,1});
        detachedParts_.push_back(std::move(detached));
    }
    faceShards_=state.faces; breakMode_=state.breakMode; detachedSettings_=state.detachedSettings;
    maxActiveFaces_=state.maxFaces; maxFacesPerBreak_=state.facesPerBreak; faceLifetime_=state.faceLifetime;
    spreadPower_=state.spread; outwardPower_=state.outward;
    PrepareExplosionVisual();
    // Definition-specific pool slots already own the appropriate marker.
    // Scene updates all restored visuals only after every enemy has been restored.
}
#endif

void Enemy::PrepareFaceBatch() {
    if (faceBatch_) return;
    yanEngine::Model::ModelData geometry;
    geometry.materials.push_back({"resources/white1x1.png"});
    yanEngine::Model::MeshData mesh;
    mesh.vertices.resize(kFaceCapacity*6);
    for (auto& vertex : mesh.vertices) vertex={{0,0,0,1},{0,0},{0,1,0}};
    mesh.indexCount=static_cast<uint32_t>(mesh.vertices.size());
    geometry.indices.resize(mesh.vertices.size());
    for (uint32_t v=0;v<geometry.indices.size();++v) geometry.indices[v]=v;
    geometry.meshes.push_back(std::move(mesh));
    geometry.rootNode.meshIndices.push_back(0);
    faceModelCommon_.Initialize(dx_);
    faceModel_=std::make_unique<yanEngine::Model>();
    faceModel_->InitializeFromModelData(&faceModelCommon_,geometry);
    faceBatch_=std::make_unique<yanEngine::Object3d>();
    faceBatch_->Initialize(common_,dx_);
    faceBatch_->SetCamera(camera_);
    faceBatch_->SetModel(faceModel_.get());
    faceBatch_->SetEnableLighting(0);
    faceBatch_->SetMaterialColor({.65f,.025f,.025f,1});
    faceBatch_->Update(0);
}

std::shared_ptr<const EnemyRenderAsset> Enemy::PrepareAssetModels(const std::shared_ptr<const EnemyAsset>& asset) {
    if (asset->model) return BuildAssetModels(asset);
    if (const auto found=assetModels_.find(asset->path);found!=assetModels_.end()) return found->second;
    auto result=BuildAssetModels(asset);
    assetModels_[asset->path]=result;
    return result;
}

std::shared_ptr<const EnemyRenderAsset> Enemy::BuildAssetModels(const std::shared_ptr<const EnemyAsset>& asset) {
    auto result=std::make_shared<EnemyRenderAsset>(); result->source=asset;
    if (asset->model) {
        const auto textures=BuildEnemyModelTextures(*asset->model);
        for (const auto& part:asset->defaults) {
            result->ownedModels.push_back(BuildEnemyPartModel(*part.geometry,*asset->model,textures));
            result->models.push_back(result->ownedModels.back().get());
        }
        result->chunks.resize(result->models.size());
        return result;
    }
    auto* textures=yanEngine::TextureManager::GetInstance();
    // Reuse textures already owned by the game. A texture first seen on a replaceable
    // asset follows that asset's lifetime instead of growing the global cache.
    const bool cached=textures->HasTexture(asset->texture);
    const auto binding=cached ? nullptr : textures->CreateOwnedTexture(yanEngine::TextureManager::PrepareFile(asset->texture));
    const auto build=[&](const std::vector<std::array<EnemyPartVertex,3>>& triangles) {
        yanEngine::Model::ModelData geometry; geometry.materials.push_back({asset->texture});
        yanEngine::Model::MeshData mesh;
        for (const auto& tri:triangles) for (const auto& v:tri) {
            mesh.vertices.push_back({{v.position.x,v.position.y,v.position.z,1},v.uv,v.normal});
            geometry.indices.push_back(static_cast<uint32_t>(geometry.indices.size()));
        }
        mesh.indexCount=static_cast<uint32_t>(geometry.indices.size());
        geometry.meshes.push_back(std::move(mesh)); geometry.rootNode.meshIndices.push_back(0);
        result->ownedModels.push_back(yanEngine::ModelManager::GetInstance()->CreateOwnedPrimitiveModel(geometry));
        if (!cached) result->ownedModels.back()->SetOwnedTextures({binding});
        return result->ownedModels.back().get();
    };
    for (size_t i=0;i<asset->defaults.size();++i) {
        const auto& part=asset->defaults[i];
        result->models.push_back(build(part.geometry->triangles));
        // Offline-equivalent octant chunks, shared by all instances of this asset.
        const auto buckets=PartitionEnemyChunks(*part.geometry,part.bounds);
        std::vector<yanEngine::Model*> chunks;
        for (const auto& bucket:buckets) if (!bucket.empty()) chunks.push_back(build(bucket));
        result->chunks.push_back(std::move(chunks));
    }
    return result;
}
