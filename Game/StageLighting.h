#pragma once
#include "Object3dLight.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <vector>

// Per-level configuration for the engine's shared scene lighting.
struct StageLighting {
    enum class Preset { Standard, Hotel, Outdoor, DarkRoom, Custom };
    Preset preset = Preset::Standard;
    bool ambientEnabled = true;
    bool directionalEnabled = true;
    yanEngine::Object3dLight::Environment environment{
        {1.0f, 1.0f, 1.0f}, 0.12f, {1.0f, 1.0f, 1.0f}, 0.88f,
        {0.3f, -1.0f, 0.5f}, yanEngine::Object3dLight::DiffuseMode::Lambert, 0.2f
    };

    // Positions are the underside of the ceiling, in the same coordinates as the level.
    struct CeilingLamp {
        yanEngine::Vector3 mount{};
        float floor = 0;
        bool alongZ = false;
    };
    struct Corridor {
        bool enabled = true;
        float intensity = 1.85f;
        yanEngine::Vector3 color{1.0f, 0.79f, 0.56f};
        std::vector<CeilingLamp> lamps;
    } corridor;
    yanEngine::Object3dLight::SpotLights CorridorLights(const yanEngine::Vector3& eye) const;

    struct Shadow {
        bool enabled = false;
        bool roomCastsShadows = false;
        bool followCamera = true;
        float strength = 0.65f;
        float depthBias = 0.0015f;
        yanEngine::Vector3 center{};
        float viewSize = 36.0f;
        float lightDistance = 36.0f;
        float nearClip = 0.1f;
        float farClip = 100.0f;
    } shadow;

    static std::filesystem::path PathFor(const std::filesystem::path& stagePath);
    static StageLighting FromPreset(Preset preset);
    static StageLighting FromJson(const nlohmann::json& data);
    static StageLighting Load(const std::filesystem::path& path);
    nlohmann::json ToJson() const;
    void Apply(yanEngine::Object3dLight& light) const;
};
