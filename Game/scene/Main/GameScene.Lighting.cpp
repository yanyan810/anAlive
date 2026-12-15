#include "Core/EditorLanguage.h"
#include "GameScene.h"
#include "GameApp.h"
#include "Object3dCommon.h"
#include "GeometryGenerator.h"
#include "SrvManager.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <utility>

#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
#include "imgui.h"
#endif

namespace {
    constexpr std::array<std::string_view, 5> kPresetIds{"standard", "hotel", "outdoor", "dark_room", "custom"};
    constexpr std::array<std::string_view, 2> kDiffuseIds{"lambert", "half_lambert"};
    using Json = nlohmann::json;

    template<size_t N>
    size_t ReadChoice(const Json& value, const std::array<std::string_view, N>& choices, const char* name) {
        const auto& key = value.get_ref<const std::string&>();
        const auto entry = std::find(choices.begin(), choices.end(), key);
        if (entry == choices.end()) throw std::runtime_error(std::string("Unknown ") + name + ": " + key);
        return static_cast<size_t>(entry - choices.begin());
    }

    float ReadNumber(const Json& value, float min, float max) {
        if (!value.is_number()) throw std::runtime_error("Expected a lighting number");
        const auto number = value.get<float>();
        if (!std::isfinite(number) || number < min || number > max)
            throw std::runtime_error("Lighting number outside valid range");
        return number;
    }

    float Number(const Json& block, const char* key, float fallback, float min, float max) {
        return block.contains(key) ? ReadNumber(block.at(key), min, max) : fallback;
    }

    yanEngine::Vector3 Vector(const Json& block, const char* key, const yanEngine::Vector3& fallback, float min, float max) {
        if (!block.contains(key)) return fallback;
        const auto& value = block.at(key);
        if (!value.is_array() || value.size() != 3) throw std::runtime_error("Expected a lighting 3-vector");
        return {ReadNumber(value[0], min, max), ReadNumber(value[1], min, max), ReadNumber(value[2], min, max)};
    }

    Json Block(const Json& data, const char* key) {
        auto value = data.value(key, Json::object());
        if (!value.is_object()) throw std::runtime_error(std::string("Expected lighting object: ") + key);
        return value;
    }
}

std::filesystem::path StageLighting::PathFor(const std::filesystem::path& stagePath) {
    auto path = stagePath;
    path.replace_extension(".lighting.json");
    return path;
}

StageLighting StageLighting::FromPreset(Preset preset) {
    StageLighting settings;
    settings.preset = preset;
    using Environment = yanEngine::Object3dLight::Environment;
    static const Environment kStandard = StageLighting{}.environment;
    static const std::array kEnvironments{
        kStandard,
        Environment{{0.90f, 0.94f, 1.0f}, 0.16f, {1.0f, 0.97f, 0.92f}, 0.78f,
            kStandard.direction, kStandard.diffuseMode, 0.15f},
        Environment{{0.87f, 0.94f, 1.0f}, 0.18f, {1.0f, 0.97f, 0.91f}, 0.94f,
            {0.4f, -1.0f, 0.25f}, kStandard.diffuseMode, kStandard.specularStrength},
        Environment{{0.79f, 0.85f, 1.0f}, 0.045f, kStandard.directionalColor, 0.28f,
            kStandard.direction, kStandard.diffuseMode, 0.10f},
        kStandard, // Custom uses standard defaults until fields are supplied.
    };
    static_assert(std::tuple_size_v<decltype(kEnvironments)> == kPresetIds.size());
    const auto index = static_cast<size_t>(preset);
    if (index < kEnvironments.size()) settings.environment = kEnvironments[index];
    return settings;
}

StageLighting StageLighting::FromJson(const Json& data) {
    if (!data.is_object() || !data.contains("version") || !data.at("version").is_number_integer() || data.at("version") != 1)
        throw std::runtime_error("Unsupported stage lighting version");
    const auto preset = static_cast<Preset>(ReadChoice(data.value("preset", Json("standard")), kPresetIds, "lighting preset"));
    auto result = FromPreset(preset);
    auto& light = result.environment;
    const auto ambient = Block(data, "ambient");
    result.ambientEnabled = ambient.value("enabled", result.ambientEnabled);
    light.ambientColor = Vector(ambient, "color", light.ambientColor, 0, 1);
    light.ambientIntensity = Number(ambient, "intensity", light.ambientIntensity, 0, 1);

    const auto directional = Block(data, "directional");
    result.directionalEnabled = directional.value("enabled", result.directionalEnabled);
    light.directionalColor = Vector(directional, "color", light.directionalColor, 0, 1);
    light.directionalIntensity = Number(directional, "intensity", light.directionalIntensity, 0, 10);
    light.direction = Vector(directional, "direction", light.direction, -10, 10);
    if (StageLength(light.direction) < 1e-5f) throw std::runtime_error("Directional light direction must be nonzero");

    const auto material = Block(data, "material");
    if (material.contains("diffuseMode"))
        light.diffuseMode = static_cast<yanEngine::Object3dLight::DiffuseMode>(1 + ReadChoice(material.at("diffuseMode"), kDiffuseIds, "diffuse mode"));
    light.specularStrength = Number(material, "specularStrength", light.specularStrength, 0, 1);

    if (data.contains("corridor")) {
        const auto& block = data.at("corridor");
        const auto& lamps = block.at("lamps");
        if (!lamps.is_array() || lamps.size() > 128) throw std::runtime_error("Expected up to 128 ceiling lamps");
        auto& corridor = result.corridor;
        corridor.enabled = block.value("enabled", true);
        corridor.color = Vector(block, "color", corridor.color, 0, 1);
        corridor.intensity = Number(block, "intensity", corridor.intensity, 0, 5);
        for (const auto& item : lamps) {
            CeilingLamp lamp;
            lamp.mount = Vector(item, "mount", {}, -1e6f, 1e6f);
            lamp.floor = ReadNumber(item.at("floor"), -1e6f, 1e6f);
            const float height = lamp.mount.y - lamp.floor;
            if (!item.contains("mount") || height < 2.2f || height > 12)
                throw std::runtime_error("Ceiling lamp must be between 2.2 and 12 metres above its floor");
            lamp.alongZ = item.value("alongZ", false);
            corridor.lamps.push_back(lamp);
        }
    }

    const auto shadow = Block(data, "shadow");
    auto& map = result.shadow;
    map.enabled = shadow.value("enabled", map.enabled);
    map.roomCastsShadows = shadow.value("roomCastsShadows", map.roomCastsShadows);
    map.followCamera = shadow.value("followCamera", map.followCamera);
    map.strength = Number(shadow, "strength", map.strength, 0, 1);
    map.depthBias = Number(shadow, "depthBias", map.depthBias, 0, 0.02f);
    map.center = Vector(shadow, "center", map.center, -1e6f, 1e6f);
    map.viewSize = Number(shadow, "viewSize", map.viewSize, 1, 200);
    map.lightDistance = Number(shadow, "lightDistance", map.lightDistance, 1, 200);
    map.nearClip = Number(shadow, "nearClip", map.nearClip, 0.01f, 999.0f);
    map.farClip = Number(shadow, "farClip", map.farClip, 0.02f, 1000);
    if (map.farClip < map.nearClip + 0.01f) throw std::runtime_error("Invalid shadow clip range");
    return result;
}

StageLighting StageLighting::Load(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) return {};
    std::ifstream file(path);
    if (!file) throw std::runtime_error("Cannot open stage lighting: " + path.string());
    return FromJson(Json::parse(file));
}

Json StageLighting::ToJson() const {
    const auto vector = [](const yanEngine::Vector3& value) { return Json::array({value.x, value.y, value.z}); };
    Json data = {{"version", 1}, {"preset", kPresetIds[static_cast<size_t>(preset)]},
        {"ambient", {{"enabled", ambientEnabled}, {"color", vector(environment.ambientColor)}, {"intensity", environment.ambientIntensity}}},
        {"directional", {{"enabled", directionalEnabled}, {"color", vector(environment.directionalColor)},
            {"intensity", environment.directionalIntensity}, {"direction", vector(environment.direction)}}},
        {"material", {{"diffuseMode", environment.diffuseMode == yanEngine::Object3dLight::DiffuseMode::HalfLambert ? kDiffuseIds[1] : kDiffuseIds[0]},
            {"specularStrength", environment.specularStrength}}},
        {"shadow", {{"enabled", shadow.enabled}, {"strength", shadow.strength}, {"depthBias", shadow.depthBias},
            {"followCamera", shadow.followCamera}, {"center", vector(shadow.center)}, {"viewSize", shadow.viewSize},
            {"lightDistance", shadow.lightDistance}, {"nearClip", shadow.nearClip}, {"farClip", shadow.farClip},
            {"roomCastsShadows", shadow.roomCastsShadows}}}};
    if (!corridor.lamps.empty()) {
        auto& block = data["corridor"];
        block = {{"enabled", corridor.enabled}, {"intensity", corridor.intensity}, {"color", vector(corridor.color)}};
        for (const auto& lamp : corridor.lamps)
            block["lamps"].push_back({{"mount", vector(lamp.mount)}, {"floor", lamp.floor}, {"alongZ", lamp.alongZ}});
    }
    return data;
}

void StageLighting::Apply(yanEngine::Object3dLight& light) const {
    auto active = environment;
    if (!ambientEnabled) active.ambientIntensity = 0.0f;
    if (!directionalEnabled) active.directionalIntensity = 0.0f;
    light.SetEnvironment(active);
}

yanEngine::Object3dLight::SpotLights StageLighting::CorridorLights(const yanEngine::Vector3& eye) const {
    yanEngine::Object3dLight::SpotLights gpu{};
    if (!corridor.enabled || corridor.intensity <= 0 || corridor.lamps.empty()) return gpu;

    // Keep the existing three-light budget. Rank by lit floor, not by distance to the
    // ceiling below us. Fade against the fourth lamp so changes in the set are continuous.
    struct Candidate { const CeilingLamp* lamp = nullptr; float distance = 18.0f; };
    std::array<Candidate, yanEngine::Object3dLight::kMaxSpotLights + 1> nearest{};
    for (const auto& lamp : corridor.lamps) {
        const yanEngine::Vector3 offset{eye.x - lamp.mount.x, (eye.y - lamp.floor - 1.5f) * 3.0f, eye.z - lamp.mount.z};
        Candidate current{&lamp, StageLength(offset)};
        for (auto& slot : nearest) if (current.distance < slot.distance) std::swap(current, slot);
    }
    const auto& tint = corridor.color;
    for (size_t i = 0; i < gpu.size() && nearest[i].lamp; ++i) {
        const auto& lamp = *nearest[i].lamp;
        const auto source = lamp.mount - yanEngine::Vector3{0, .16f, 0};
        const float height = source.y - lamp.floor;
        const float blend = std::clamp((nearest.back().distance - nearest[i].distance) / 2.25f, 0.0f, 1.0f);
        const float gain = corridor.intensity * blend * blend * (3.0f - 2.0f * blend);
        // A narrower cone on high ceilings keeps the warm pools along the path.
        const bool high = height > 4;
        gpu[i] = {{tint.x, tint.y, tint.z, 1}, source, gain, {0, -1, 0},
            height * 1.65f, 1.5f, high ? .76f : .50f, high ? .93f : .86f, .12f};
    }
    return gpu;
}

void GameScene::DrawCeilingLamps(yanEngine::GameApp& app) {
    const auto& corridor = stageLighting_.corridor;
    if (corridor.lamps.empty()) return;
    if (rebuildLamps_) {
        // Two meshes per layout, not two objects per lamp. No collision or pickup proxies.
        std::array<yanEngine::Model::ModelData, 2> batches;
        for (auto& batch : batches) {
            batch.materials.push_back({"resources/white1x1.png"});
            batch.meshes.emplace_back();
            batch.rootNode.meshIndices.push_back(0);
        }
        for (const auto& lamp : corridor.lamps) {
            const auto box = [&](size_t layer, float length, float width, float thick, float below, float lateral) {
                auto& batch = batches[layer];
                const bool z = lamp.alongZ;
                auto vertices = yanEngine::geometryGenerator::GenerateBoxTriList(z ? width : length, thick, z ? length : width);
                for (auto& vertex : vertices) {
                    vertex.position.x += lamp.mount.x + (z ? lateral : 0);
                    vertex.position.y += lamp.mount.y - below;
                    vertex.position.z += lamp.mount.z + (z ? 0 : lateral);
                    batch.indices.push_back(static_cast<uint32_t>(batch.indices.size()));
                    batch.meshes.front().vertices.push_back(vertex);
                }
            };
            box(0, 1.44f, .40f, .09f, .045f, 0);
            box(0, 1.37f, .34f, .025f, .1025f, 0);
            for (const float side : {-.078f, .078f}) box(1, 1.26f, .128f, .032f, .131f, side);
        }
        yanEngine::ModelCommon common;
        common.Initialize(app.Dx());
        for (size_t i = 0; i < batches.size(); ++i) {
            auto& batch = batches[i];
            batch.meshes.front().indexCount = static_cast<uint32_t>(batch.indices.size());
            auto part = std::make_unique<LampBatch>();
            part->model.InitializeFromModelData(&common, batch);
            part->object.Initialize(app.ObjCom(), app.Dx());
            part->object.SetCamera(&camera_);
            part->object.SetModel(&part->model);
            part->object.SetEnableLighting(0);
            lampBatches_[i] = std::move(part);
        }
        rebuildLamps_ = false;
    }
    const float glow = corridor.enabled ? std::clamp(corridor.intensity, 0.0f, 1.0f) : 0;
    const auto tint = corridor.color * glow + yanEngine::Vector3{.11f, .12f, .13f} * (1 - glow);
    lampBatches_[0]->object.SetMaterialColor({.055f, .063f, .078f, 1});
    lampBatches_[1]->object.SetMaterialColor({tint.x, tint.y, tint.z, 1});
    for (auto& batch : lampBatches_) {
        batch->object.Update(0);
        batch->object.Draw();
    }
}

void GameScene::LoadStageLighting() {
    try {
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
        DebugJsonEditor reader;
        if (!reader.OpenOrCreate(stageLightingPath_.string(), StageLighting{}.ToJson()))
            throw std::runtime_error(reader.error);
        auto next = StageLighting::FromJson(reader.document);
        stageLightingEditor_ = std::move(reader);
        stageLighting_ = next;
#else
        stageLighting_ = StageLighting::Load(stageLightingPath_);
#endif
        rebuildLamps_ = true;
        stageLightingError_.clear();
    } catch (const std::exception& error) {
        stageLightingError_ = error.what();
        OutputDebugStringA(("Stage lighting: " + stageLightingError_ + "\n").c_str());
    }
}

void GameScene::DrawShadow(yanEngine::GameApp& app) {
    stageShadowReady_ = false;
    const auto& map = stageLighting_.shadow;
    if (!map.enabled || map.strength <= 0 || !stageLighting_.directionalEnabled ||
        stageLighting_.environment.directionalIntensity <= 0 || escapeMode_ == EscapeMode::Results) return;
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    if (showroom_ && showEnemyEditor_) return;
#endif

    if (!stageShadowMap_) {
        auto shadow = std::make_unique<yanEngine::DirectionalShadowMap>();
        shadow->Initialize(app.Dx(), app.Srv());
        stageShadowMap_ = std::move(shadow);
    }
    auto& shadow = *stageShadowMap_;
    const auto center = map.followCamera ? camera_.GetTranslate() + map.center : map.center;
    shadow.Begin(stageLighting_.environment.direction, center, map.viewSize, map.lightDistance, map.nearClip, map.farClip);
    if (map.roomCastsShadows) ground_.DrawDirectionalShadow(shadow);
    for (auto& shutter : shutterVisuals_) shutter.model->DrawDirectionalShadow(shadow);
    for (auto& door : doorVisuals_) door->DrawDirectionalShadow(shadow);
    if (EscapePlaying()) {
        if (escapeCar_) escapeCar_->DrawDirectionalShadow(shadow);
        for (const auto& wheel : escapeCarWheels_) wheel.visual->DrawDirectionalShadow(shadow);
        for (const auto& entry : escapeEnemies_) entry.enemy->DrawDirectionalShadow(shadow);
    } else {
        if (gameOver_.EnemiesVisible()) {
            for (auto* enemy : enemies_) enemy->DrawDirectionalShadow(shadow);
        }
        for (size_t i = 0; i < weapons_.Pickups().size() && i < weaponVisuals_.size(); ++i) {
            if (weapons_.Pickups()[i].visible) weaponVisuals_[i].object->DrawDirectionalShadow(shadow);
        }
    }
    shadow.End();
    stageShadowReady_ = true;
}

void GameScene::PrepareStageLighting() {
    stageLighting_.Apply(stageLight_);
    // Clear stale slots on a failed stage load or a switch to a layout without fixtures.
    stageLight_.SetSpotLights(stageLoaded_ ? stageLighting_.CorridorLights(camera_.GetTranslate())
                                          : yanEngine::Object3dLight::SpotLights{});
    if (std::exchange(stageShadowReady_, false)) {
        const auto& shadow = *stageShadowMap_;
        stageLight_.SetDirectionalShadow(shadow.ViewProjection(), {
            stageLighting_.shadow.strength, stageLighting_.shadow.depthBias,
            1.0f / yanEngine::DirectionalShadowMap::kResolution, 0.0f}, shadow.Srv());
    } else {
        stageLight_.SetDirectionalShadow(yanEngine::Matrix4x4::MakeIdentity4x4(), {}, {});
    }
}

#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
bool GameScene::SaveStageLighting() {
    stageLightingEditor_.document.update(stageLighting_.ToJson());
    const bool saved = stageLightingEditor_.Save([](const std::string& path) {
        try { StageLighting::Load(path); return std::string{}; }
        catch (const std::exception& error) { return std::string(error.what()); }
    });
    stageLightingError_ = stageLightingEditor_.error;
    return saved;
}

void GameScene::DrawLightingEditorButton() {
    if (ImGui::Button(EditorLang::LabelLightingEditor())) {
        showLightingEditor_ = true;
        focusLightingEditor_ = true;
    }
}

void GameScene::DrawLightingEditor() {
    if (!showLightingEditor_) return;
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos({viewport->WorkPos.x + std::max(0.0f, viewport->WorkSize.x - 379.0f),
        viewport->WorkPos.y + 14.0f}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({365.0f, 550.0f}, ImGuiCond_FirstUseEver);
    if (std::exchange(focusLightingEditor_, false)) ImGui::SetNextWindowFocus();
    if (ImGui::Begin(EditorLang::LabelLightingEditor(), &showLightingEditor_)) {
        EditorLang::Picker();
        ImGui::TextUnformatted(level_.EditId().empty() ? SceneName() : level_.EditId().c_str());
        constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;
        auto& settings = stageLighting_;
        auto& light = settings.environment;
        auto& shadow = settings.shadow;
        int preset = static_cast<int>(settings.preset);
        if (ImGui::Combo(EditorLang::LabelPreset(), &preset, "Standard\0Hotel\0Outdoor\0Dark Room\0Custom\0")) {
            const auto selected = static_cast<StageLighting::Preset>(preset);
            if (selected == StageLighting::Preset::Custom) settings.preset = selected;
            else {
                auto saved = std::move(settings.corridor);
                settings = StageLighting::FromPreset(selected);
                settings.corridor = std::move(saved);
            }
            stageLightingEditor_.dirty = true;
        }

        bool changed = false;
        if (ImGui::CollapsingHeader(EditorLang::LabelAmbientLight(), ImGuiTreeNodeFlags_DefaultOpen)) {
            changed |= ImGui::Checkbox(EditorLang::LabelEnableAmbient(), &settings.ambientEnabled);
            changed |= ImGui::ColorEdit3(EditorLang::LabelColorAmbient(), &light.ambientColor.x);
            changed |= ImGui::DragFloat(EditorLang::LabelIntensityAmbient(), &light.ambientIntensity, 0.005f, 0.0f, 1.0f, "%.3f", clamp);
        }
        if (ImGui::CollapsingHeader(EditorLang::LabelDirectionalLight(), ImGuiTreeNodeFlags_DefaultOpen)) {
            changed |= ImGui::Checkbox(EditorLang::LabelEnableDirectional(), &settings.directionalEnabled);
            changed |= ImGui::ColorEdit3(EditorLang::LabelColorDirectional(), &light.directionalColor.x);
            changed |= ImGui::DragFloat(EditorLang::LabelIntensityDirectional(), &light.directionalIntensity, 0.01f, 0.0f, 10.0f, "%.2f", clamp);
            const auto previous = light.direction;
            if (ImGui::DragFloat3(EditorLang::LabelDirection(), &light.direction.x, 0.01f, -10.0f, 10.0f, "%.2f", clamp)) {
                if (StageLength(light.direction) < 1e-5f) light.direction = previous;
                else changed = true;
            }
        }
        if (ImGui::CollapsingHeader(EditorLang::LabelMaterialLighting(), ImGuiTreeNodeFlags_DefaultOpen)) {
            int mode = light.diffuseMode == yanEngine::Object3dLight::DiffuseMode::HalfLambert ? 1 : 0;
            if (ImGui::Combo(EditorLang::LabelDiffuseMode(), &mode, "Lambert\0Half-Lambert\0")) {
                light.diffuseMode = mode == 0 ? yanEngine::Object3dLight::DiffuseMode::Lambert : yanEngine::Object3dLight::DiffuseMode::HalfLambert;
                changed = true;
            }
            changed |= ImGui::DragFloat(EditorLang::LabelSpecularStrength(), &light.specularStrength, 0.01f, 0.0f, 1.0f, "%.2f", clamp);
        }
        if (!settings.corridor.lamps.empty() && ImGui::CollapsingHeader(
            EditorLang::japanese ? "通路の天井灯###corridor" : "Corridor lights###corridor")) {
            ImGui::PushID("corridor");
            changed |= ImGui::Checkbox(EditorLang::japanese ? "点灯###enabled" : "Enabled###enabled", &settings.corridor.enabled);
            changed |= ImGui::ColorEdit3(EditorLang::japanese ? "色###tint" : "Tint###tint", &settings.corridor.color.x);
            changed |= ImGui::DragFloat(EditorLang::japanese ? "強度###power" : "Intensity###power",
                &settings.corridor.intensity, .01f, 0, 5, "%.2f", clamp);
            ImGui::PopID();
        }
        if (ImGui::CollapsingHeader(EditorLang::LabelShadow())) {
            changed |= ImGui::Checkbox(EditorLang::LabelEnableShadow(), &shadow.enabled);
            changed |= ImGui::DragFloat(EditorLang::LabelStrength(), &shadow.strength, 0.01f, 0.0f, 1.0f, "%.2f", clamp);
            changed |= ImGui::Checkbox(EditorLang::LabelRoomCastsShadows(), &shadow.roomCastsShadows);
            changed |= ImGui::Checkbox(EditorLang::LabelFollowCamera(), &shadow.followCamera);
            changed |= ImGui::DragFloat3(shadow.followCamera ? "Center Offset" : "Center",
                &shadow.center.x, 0.1f, -1e6f, 1e6f, "%.2f", clamp);
            changed |= ImGui::DragFloat(EditorLang::LabelViewSize(), &shadow.viewSize, 0.1f, 1.0f, 200.0f, "%.2f", clamp);
            changed |= ImGui::DragFloat(EditorLang::LabelLightDistance(), &shadow.lightDistance, 0.1f, 1.0f, 200.0f, "%.2f", clamp);
            changed |= ImGui::DragFloat(EditorLang::LabelDepthBias(), &shadow.depthBias, 0.00001f, 0.0f, 0.02f, "%.5f", clamp);
            changed |= ImGui::DragFloat(EditorLang::LabelNearClip(), &shadow.nearClip, 0.1f, 0.01f, 999.0f, "%.2f", clamp);
            shadow.farClip = std::max(shadow.farClip, shadow.nearClip + 0.01f);
            changed |= ImGui::DragFloat(EditorLang::LabelFarClip(), &shadow.farClip, 0.1f, shadow.nearClip + 0.01f, 1000.0f, "%.2f", clamp);
        }
        if (changed) {
            settings.preset = StageLighting::Preset::Custom;
            stageLightingEditor_.dirty = true;
        }

        ImGui::Separator();
        ImGui::BeginDisabled(stageLightingEditor_.path.empty());
        if (ImGui::Button(EditorLang::LabelSave())) SaveStageLighting();
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(EditorLang::LabelReadAgain())) LoadStageLighting();
        ImGui::SameLine();
        if (ImGui::Button(EditorLang::LabelReset())) {
            auto lamps = std::move(settings.corridor.lamps);
            settings = StageLighting{};
            settings.corridor.lamps = std::move(lamps);
            stageLightingEditor_.dirty = true;
        }
        ImGui::TextWrapped("%s%s", stageLightingPath_.string().c_str(), stageLightingEditor_.dirty ? " (unsaved)" : "");
        if (!stageLightingError_.empty()) ImGui::TextWrapped("%s", stageLightingError_.c_str());
    }
    ImGui::End();
}
#endif
