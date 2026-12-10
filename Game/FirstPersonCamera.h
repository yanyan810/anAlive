#pragma once
#include "StageWorld.h"
#include <cstdint>

// Conservative sphere vs. transformed stage boxes, including player-only gates.
// The radius encloses the near plane even when the first-person camera rolls.
namespace firstPersonCamera {
inline constexpr int kOverlapIterations = 12;
inline constexpr int kSlideIterations = 8;
inline constexpr float kSurfaceClearance = .002f;
inline constexpr float kMinimumNormalLength = 1e-8f;
inline constexpr float kMinimumSlideDistance = 1e-6f;
inline constexpr float kParallelTolerance = 1e-6f;

inline yanEngine::Vector3 Padding(const StageCollider& c,float radius) {
    return {radius*std::hypot(c.inverse.m[0][0],c.inverse.m[1][0],c.inverse.m[2][0]),
        radius*std::hypot(c.inverse.m[0][1],c.inverse.m[1][1],c.inverse.m[2][1]),
        radius*std::hypot(c.inverse.m[0][2],c.inverse.m[1][2],c.inverse.m[2][2])};
}
inline yanEngine::Vector3 ResolveOverlap(const StageWorld& world,const yanEngine::Vector3& start,float radius) {
    auto position = start;
    for (int32_t iteration=0;iteration<kOverlapIterations;++iteration) {
        bool moved=false;
        for (const auto& c:world.colliders) {
            if (!c.enabled) continue;
            const auto p=StagePoint(position,c.inverse), pad=Padding(c,radius);
            const auto low=c.local.min-pad, high=c.local.max+pad;
            if (p.x<=low.x || p.x>=high.x || p.y<=low.y || p.y>=high.y || p.z<=low.z || p.z>=high.z) continue;
            const float a[]={p.x,p.y,p.z}, l[]={low.x,low.y,low.z}, h[]={high.x,high.y,high.z};
            float nearest=std::numeric_limits<float>::infinity(); yanEngine::Vector3 push{};
            for (int32_t axis=0;axis<3;++axis) for (int32_t side:{-1,1}) {
                const yanEngine::Vector3 n{c.inverse.m[0][axis]*side,c.inverse.m[1][axis]*side,c.inverse.m[2][axis]*side};
                const float length=StageLength(n);
                if (length<kMinimumNormalLength) continue;
                const float gap=(side<0 ? a[axis]-l[axis] : h[axis]-a[axis])/length;
                if (gap<nearest) { nearest=gap; push=n*((gap+kSurfaceClearance)/length); }
            }
            position+=push; moved=true;
        }
        if (!moved) break;
    }
    return position;
}
inline yanEngine::Vector3 Move(const StageWorld& world,const yanEngine::Vector3& start,const yanEngine::Vector3& wanted,float radius) {
    auto position=ResolveOverlap(world,start,radius);
    auto remaining=wanted-position;
    for (int32_t iteration=0;iteration<kSlideIterations;++iteration) {
        const float length=StageLength(remaining);
        if (length<kMinimumSlideDistance) break;
        const auto direction=remaining*(1/length);
        StageHit nearest{length,{}}; bool blocked=false;
        for (const auto& c:world.colliders) {
            StageHit hit;
            if (StageWorld::CastBox(c,position,direction,nearest.distance,Padding(c,radius),hit) &&
                StageDot(direction,hit.normal)<-kParallelTolerance) { nearest=hit; blocked=true; }
        }
        if (!blocked) { position+=remaining; break; }
        const float travel=std::max(0.0f,nearest.distance-kSurfaceClearance);
        position+=direction*travel; remaining-=direction*travel;
        const float inward=StageDot(remaining,nearest.normal);
        if (inward<0) remaining-=nearest.normal*inward;
    }
    return position;
}
inline bool NearBounds(const yanEngine::Vector3& eye,const yanEngine::AABB& bounds,float clearance) {
    const yanEngine::Vector3 closest{std::clamp(eye.x,bounds.min.x,bounds.max.x),
        std::clamp(eye.y,bounds.min.y,bounds.max.y),std::clamp(eye.z,bounds.min.z,bounds.max.z)};
    return StageLength(eye-closest)<=clearance;
}
}
