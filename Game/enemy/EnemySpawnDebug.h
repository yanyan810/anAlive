#pragma once
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
#include "EnemySpawnSystem.h"
#include <cstdint>
#include "StageProgress.h"
#include "StageWorld.h"
#include "EnemyDebugProjection.h"

inline void DrawEnemySpawnDebug(const EnemySpawnSystem& system, const yanEngine::Matrix4x4& vp,
    ImVec2 minimum, ImVec2 maximum, bool showSpawns = true, const std::vector<GoalTrigger>* goals = nullptr, const std::vector<StageCollider>* colliders = nullptr) {
    auto* draw = ImGui::GetForegroundDrawList();
    draw->PushClipRect(minimum, maximum, true);
    const auto project = [&](const yanEngine::Vector4& point) {
        return enemyDebugProjection::ToScreen(point, minimum, maximum);
    };
    const auto line = [&](const yanEngine::Vector3& from, const yanEngine::Vector3& to, ImU32 color) {
        auto a = enemyDebugProjection::ToClip(from, vp);
        auto b = enemyDebugProjection::ToClip(to, vp);
        if (enemyDebugProjection::ClipLine(a, b)) {
            draw->AddLine(project(a), project(b), color, enemyDebugProjection::kWireLineWidthPixels);
        }
    };
    const auto box = [&](const yanEngine::Vector3& center, const yanEngine::Vector3& size, const std::string& label, ImU32 color) {
        yanEngine::Vector3 corners[8];
        for (int32_t i = 0; i < 8; ++i) corners[i] = center + yanEngine::Vector3{
            ((i&1) ? .5f : -.5f)*size.x, ((i&2) ? .5f : -.5f)*size.y, ((i&4) ? .5f : -.5f)*size.z};
        for (int32_t i = 0; i < 8; ++i) for (int32_t bit : {1,2,4})
            if (!(i&bit)) line(corners[i], corners[i|bit], color);
        const auto anchor = enemyDebugProjection::ToClip(center + yanEngine::Vector3{0,size.y*.5f,0}, vp);
        if (anchor.z >= 0 && anchor.w > enemyDebugProjection::kMinPerspectiveW) draw->AddText(project(anchor), color, label.c_str());
    };
    if (showSpawns) for (const auto& trigger : system.Triggers()) {
        const ImU32 color = trigger.active ? IM_COL32(255,180,40,255) : trigger.activated ?
            IM_COL32(130,130,130,255) : IM_COL32(40,220,255,255);
        box(trigger.position, trigger.size, trigger.id, color);
        for (const auto& id : trigger.spawnPointIds)
            if (const auto* point = system.FindPoint(id)) line(trigger.position, point->position, color);
    }
    if (showSpawns) for (const auto& point : system.Points()) box(point.position, {.5f,.5f,.5f}, point.id, IM_COL32(80,255,120,255));
    if (goals) for (const auto& goal : *goals)
        box(goal.position, goal.size, "GOAL: " + goal.id, IM_COL32(255,90,225,255));
    if (colliders) for (const auto& collider : *colliders) {
        if (!collider.enabled) continue;
        yanEngine::Vector3 corners[8];
        for (int32_t i=0;i<8;++i) corners[i]=StagePoint({(i&1) ? collider.local.max.x : collider.local.min.x,
            (i&2) ? collider.local.max.y : collider.local.min.y,(i&4) ? collider.local.max.z : collider.local.min.z},collider.world);
        for (int32_t i=0;i<8;++i) for (int32_t bit : {1,2,4}) if (!(i&bit)) line(corners[i],corners[i|bit],IM_COL32(255,230,60,255));
    }
    draw->PopClipRect();
}
#endif
