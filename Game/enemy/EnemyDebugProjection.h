#pragma once

#include "Matrix4x4.h"
#include "imgui.h"

namespace EnemyDebugProjection {
inline constexpr float kMinPerspectiveW = 1e-5f;
inline constexpr float kWireLineWidthPixels = 1.5f;

inline YanEngine::Vector4 ToClip(const YanEngine::Vector3& point, const YanEngine::Matrix4x4& matrix) {
    return {
        point.x*matrix.m[0][0]+point.y*matrix.m[1][0]+point.z*matrix.m[2][0]+matrix.m[3][0],
        point.x*matrix.m[0][1]+point.y*matrix.m[1][1]+point.z*matrix.m[2][1]+matrix.m[3][1],
        point.x*matrix.m[0][2]+point.y*matrix.m[1][2]+point.z*matrix.m[2][2]+matrix.m[3][2],
        point.x*matrix.m[0][3]+point.y*matrix.m[1][3]+point.z*matrix.m[2][3]+matrix.m[3][3],
    };
}

inline ImVec2 ToScreen(const YanEngine::Vector4& point, ImVec2 minimum, ImVec2 maximum) {
    return {
        minimum.x+(point.x/point.w+1)*.5f*(maximum.x-minimum.x),
        minimum.y+(1-point.y/point.w)*.5f*(maximum.y-minimum.y),
    };
}

// Clip crossing edges against the D3D near plane before perspective division.
inline bool ClipLine(YanEngine::Vector4& from, YanEngine::Vector4& to) {
    if (from.z < 0 && to.z < 0) return false;
    if ((from.z < 0) != (to.z < 0)) {
        const float fraction = from.z/(from.z-to.z);
        const YanEngine::Vector4 intersection{from.x+(to.x-from.x)*fraction,
            from.y+(to.y-from.y)*fraction, 0, from.w+(to.w-from.w)*fraction};
        if (from.z < 0) from = intersection;
        else to = intersection;
    }
    return from.w > kMinPerspectiveW && to.w > kMinPerspectiveW;
}
} // namespace EnemyDebugProjection


