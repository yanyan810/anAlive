#pragma once
#include "Raycast.h"
#include <cstdint>
#include <string>
#include <limits>
#include <vector>

inline yanEngine::Vector3 StagePoint(const yanEngine::Vector3& p,const yanEngine::Matrix4x4& m) {
    return {p.x*m.m[0][0]+p.y*m.m[1][0]+p.z*m.m[2][0]+m.m[3][0],
        p.x*m.m[0][1]+p.y*m.m[1][1]+p.z*m.m[2][1]+m.m[3][1],
        p.x*m.m[0][2]+p.y*m.m[1][2]+p.z*m.m[2][2]+m.m[3][2]};
}
inline float StageLength(const yanEngine::Vector3& p) { return std::hypot(p.x,p.y,p.z); }
inline float StageDot(const yanEngine::Vector3& a,const yanEngine::Vector3& b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
struct StageCollider {
    std::string id;
    bool walkable = false; // Smooth support proxy; do not use on walls/ceilings.
    bool playerOnly = false; // Spawn-room gates do not obstruct enemies or shots.
    bool blocksSight = true; // Opt-out for future transparent colliders; physical collision is independent.
    bool enabled = true;
    yanEngine::Vector3 position{}, rotation{}, scale{1,1,1};
    yanEngine::AABB local{};
    yanEngine::Matrix4x4 world=yanEngine::Matrix4x4::MakeIdentity4x4(), inverse=yanEngine::Matrix4x4::MakeIdentity4x4();
    void UpdateMatrices() {
        world=yanEngine::Matrix4x4::MakeAffineMatrix(scale,rotation,position);
        inverse=yanEngine::Matrix4x4::Inverse(world);
    }
};
struct StageHit {
    float distance=0;
    yanEngine::Vector3 normal{};
    size_t colliderIndex=std::numeric_limits<size_t>::max();
};
class StageWorld {
public:
    bool playerGravity = false; // Opt-in: legacy stages retain their movement.
    float fallDeathDistance = 0;
    struct PlayerMotion {
        float verticalSpeed=0;
        bool grounded=false;
        float airborneDrop=0;
        bool fatalFall=false;
        bool crouched=false;
        float crouchBlend=0;
        float legacyFloorY=0;
    };
    std::vector<StageCollider> colliders;
private:
    // Local-space slabs preserve rotated and nonuniformly scaled boxes.
    static bool CastBox(const StageCollider& c,const yanEngine::Vector3& origin,const yanEngine::Vector3& unit,float range,
        const yanEngine::Vector3& padding,StageHit* hit) {
        if (!c.enabled) return false;
        const auto o=StagePoint(origin,c.inverse);
        const auto d=StagePoint(origin+unit,c.inverse)-o;
        const float a[]={o.x,o.y,o.z}, b[]={d.x,d.y,d.z};
        const float low[]={c.local.min.x-padding.x,c.local.min.y-padding.y,c.local.min.z-padding.z};
        const float high[]={c.local.max.x+padding.x,c.local.max.y+padding.y,c.local.max.z+padding.z};
        float enter=0,leave=range;
        int face=-1; float sign=0;
        for (int32_t i=0;i<3;++i) {
            if (std::abs(b[i])<1e-8f) { if (a[i]<low[i] || a[i]>high[i]) return false; continue; }
            float entryDistance=(low[i]-a[i])/b[i], exitDistance=(high[i]-a[i])/b[i];
            float side=-1;
            if (entryDistance>exitDistance) { std::swap(entryDistance,exitDistance); side=1; }
            if (entryDistance>=enter) { enter=entryDistance; face=i; sign=side; }
            leave=std::min(leave,exitDistance);
            if (enter>leave) return false;
        }
        if (!hit) return true;
        if (face<0) {
            // Origin inside: use the nearest exit plane, for deterministic depenetration.
            float nearest=std::numeric_limits<float>::max();
            for (int32_t i=0;i<3;++i) for (int32_t side : {-1,1}) {
                const float gap=side<0 ? a[i]-low[i] : high[i]-a[i];
                if (gap<nearest) { nearest=gap; face=i; sign=static_cast<float>(side); }
            }
        }
        yanEngine::Vector3 n{c.inverse.m[0][face]*sign,c.inverse.m[1][face]*sign,c.inverse.m[2][face]*sign};
        const float length=StageLength(n);
        *hit={enter,length>0 ? n*(1/length) : yanEngine::Vector3{}}; return true;
    }
public:
    static bool CastBox(const StageCollider& c,const yanEngine::Vector3& origin,const yanEngine::Vector3& unit,float range,
        const yanEngine::Vector3& padding,StageHit& hit) {
        return CastBox(c,origin,unit,range,padding,&hit);
    }
    static bool IntersectsBox(const StageCollider& c,const yanEngine::Vector3& origin,const yanEngine::Vector3& unit,float range,
        const yanEngine::Vector3& padding) {
        return CastBox(c,origin,unit,range,padding,nullptr);
    }
    bool Raycast(const yanEngine::Vector3& origin,const yanEngine::Vector3& direction,float range,StageHit& hit,float radius=0,bool sight=false) const {
        const float length=StageLength(direction);
        if (!std::isfinite(length) || length<=0 || !std::isfinite(range) || range<0) return false;
        const auto unit=direction*(1/length);
        bool found=false;
        for (size_t i=0;i<colliders.size();++i) {
            const auto& c=colliders[i];
            if (!c.enabled || c.playerOnly) continue;
            if (sight && !c.blocksSight) continue;
            yanEngine::Vector3 padding{};
            if (radius!=0) {
                padding.x=radius*std::hypot(c.inverse.m[0][0],c.inverse.m[1][0],c.inverse.m[2][0]);
                padding.y=radius*std::hypot(c.inverse.m[0][1],c.inverse.m[1][1],c.inverse.m[2][1]);
                padding.z=radius*std::hypot(c.inverse.m[0][2],c.inverse.m[1][2],c.inverse.m[2][2]);
            }
            StageHit candidate;
            if (CastBox(c,origin,unit,range,padding,candidate)) {
                found=true; hit=candidate; hit.colliderIndex=i; range=hit.distance;
            }
        }
        return found;
    }
    // Upright cylinder projected into local OBB slabs (conservative at corners).
    // Swept motion avoids tunnelling even with long frames. Y remains controlled by FPS movement.
    yanEngine::Vector3 Move(const yanEngine::Vector3& start,const yanEngine::Vector3& desired,float radius=.4f,float height=1.8f,
        bool player=false,bool walkableSupport=false) const {
        yanEngine::Vector3 position=start;
        yanEngine::Vector3 remaining=desired-start; remaining.y=0;
        for (int32_t iteration=0;iteration<6;++iteration) {
            const float length=StageLength(remaining);
            if (length<1e-6f) break;
            const auto direction=remaining*(1/length);
            StageHit nearest{length,{}}; bool blocked=false;
            for (const auto& c : colliders) {
                if (!c.enabled || (c.playerOnly && !player)) continue;
                if (c.walkable && (player || walkableSupport)) continue;
                const auto bounds=yanEngine::TransformAABB(c.local,c.world);
                if (bounds.max.y<=position.y+.01f || bounds.min.y>=position.y+height-.01f) continue;
                float extent[3];
                for (int32_t i=0;i<3;++i) extent[i]=radius*std::hypot(c.inverse.m[0][i],c.inverse.m[2][i])+
                    height*.5f*std::abs(c.inverse.m[1][i]);
                StageHit candidate;
                if (CastBox(c,position+yanEngine::Vector3{0,height*.5f,0},direction,nearest.distance,{extent[0],extent[1],extent[2]},candidate)) {
                    candidate.normal.y=0;
                    const float n=StageLength(candidate.normal);
                    if (n<1e-6f || StageDot(direction,candidate.normal)>=-1e-6f) continue;
                    candidate.normal*=1/n; nearest=candidate; blocked=true;
                }
            }
            if (!blocked) { position+=remaining; break; }
            const float travel=std::max(0.0f,nearest.distance-.002f);
            position+=direction*travel;
            remaining-=direction*travel;
            const float inward=StageDot(remaining,nearest.normal);
            if (inward<0) remaining-=nearest.normal*inward;
        }
        position.y=desired.y;
        return position;
    }
    // Returns the unobstructed upward travel of the player's top surface.
    float PlayerHeadClearance(const yanEngine::Vector3& feet,float radius,float height,float rise) const {
        if (rise<=0) return 0;
        float clear=rise;
        constexpr float kHeadClearanceSkin=.005f;
        const float top=feet.y+height;
        for (const auto& c:colliders) {
            if (!c.enabled) continue;
            const auto bounds=yanEngine::TransformAABB(c.local,c.world);
            if (bounds.max.y<=top+kHeadClearanceSkin || bounds.min.y>top+clear+kHeadClearanceSkin) continue;
            const float r=std::max(0.0f,radius-kHeadClearanceSkin);
            const yanEngine::Vector3 pad{r*std::hypot(c.inverse.m[0][0],c.inverse.m[2][0]),
                r*std::hypot(c.inverse.m[0][1],c.inverse.m[2][1]),
                r*std::hypot(c.inverse.m[0][2],c.inverse.m[2][2])};
            StageHit hit;
            if (CastBox(c,feet+yanEngine::Vector3{0,height+kHeadClearanceSkin,0},{0,1,0},clear,pad,hit)) {
                if (hit.normal.y<-.01f || hit.distance<=kHeadClearanceSkin)
                    clear=std::max(0.0f,hit.distance-kHeadClearanceSkin);
            }
        }
        return clear;
    }
    bool CanStand(const yanEngine::Vector3& feet,float radius,float currentHeight,float targetHeight) const {
        const float rise=targetHeight-currentHeight;
        return rise<=0 || PlayerHeadClearance(feet,radius,currentHeight,rise)>=rise;
    }
    // Substeps bound slope height changes and vertical sweeps prevent floor tunnelling.
    // The five sole samples also support the cylinder at floor/ramp seams.
    yanEngine::Vector3 MovePlayer(const yanEngine::Vector3& start,const yanEngine::Vector3& desired,float dt,PlayerMotion& motion,
        float radius=.4f,float height=1.8f,bool forcePlayerGravity=false) const {
        if (!playerGravity && !forcePlayerGravity) return Move(start,desired,radius,height,true);
        if (!std::isfinite(dt) || dt<=0) return start;
        dt=std::min(dt,1.0f);
        const auto delta=yanEngine::Vector3{desired.x-start.x,0,desired.z-start.z};
        const int steps=std::clamp(static_cast<int>(std::ceil(std::max(dt*120,StageLength(delta)/.08f))),1,2048);
        const float tick=dt/static_cast<float>(steps);
        yanEngine::Vector3 position=start;
        for (int32_t step=0;step<steps;++step) {
            const bool wasGrounded=motion.grounded;
            auto next=Move(position,position+delta*(1.0f/static_cast<float>(steps)),radius,height,true);
            motion.verticalSpeed=std::max(-50.0f,motion.verticalSpeed-20.0f*tick);
            const float falling=motion.verticalSpeed*tick;
            if (falling>0) {
                // Jump ascent must never run the downward floor snap.
                const float rise=PlayerHeadClearance(next,radius,height,falling);
                next.y=position.y+rise;
                if (rise<falling) motion.verticalSpeed=0;
                motion.grounded=false;
                position=next;
                continue;
            }
            const float snap=motion.grounded ? .3f : 0;
            const float top=position.y+.25f;
            const float bottom=position.y+falling-snap;
            float floor=-std::numeric_limits<float>::infinity();
            const yanEngine::Vector3 offsets[]={{},{radius*.8f,0,0},{-radius*.8f,0,0},{0,0,radius*.8f},{0,0,-radius*.8f}};
            for (const auto& offset : offsets) for (const auto& c : colliders) {
                if (c.playerOnly) continue;
                StageHit hit;
                if (CastBox(c,{next.x+offset.x,top,next.z+offset.z},{0,-1,0},top-bottom,{},hit) && hit.normal.y>=.7f)
                    floor=std::max(floor,top-hit.distance);
            }
            // Legacy flat stages keep their original spawn plane as a fallback.
            // Do not change the shared playerGravity flag (enemy navigation uses it).
            if (!playerGravity && forcePlayerGravity && bottom<=motion.legacyFloorY &&
                top>=motion.legacyFloorY)
                floor=std::max(floor,motion.legacyFloorY);
            if (std::isfinite(floor)) {
                next.y=floor; motion.verticalSpeed=0; motion.grounded=true;
            } else {
                next.y=position.y+falling; motion.grounded=false;
            }
            // Reject a step/slope ascent into a low ceiling (no upward teleport).
            if (next.y>position.y) {
                const float rise=next.y-position.y;
                if (PlayerHeadClearance({next.x,position.y,next.z},radius,height,rise)<rise) {
                    next=position; motion.verticalSpeed=0;
                }
            }
            if (fallDeathDistance>0) {
                // Include the landing substep, even when a long frame spans the whole fall.
                if (!wasGrounded || !motion.grounded) {
                    motion.airborneDrop+=std::max(0.0f,position.y-next.y);
                    motion.fatalFall|=motion.airborneDrop>=fallDeathDistance;
                }
                if (motion.grounded) motion.airborneDrop=0;
            }
            position=next;
        }
        return position;
    }
};
