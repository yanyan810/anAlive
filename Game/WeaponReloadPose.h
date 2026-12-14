#pragma once
#include "StageWorld.h"
#include "Quaternion.h"
#include "WeaponSystem.h"
#include <numbers>

struct ReloadPoseTransform {
    yanEngine::Vector3 position{};
    yanEngine::Quaternion rotation{};
    yanEngine::Matrix4x4 Matrix() const { return MakeAffineMatrix({1,1,1},rotation,position); }
};

struct WeaponReloadPose {
    ReloadPoseTransform weapon, part;
    float leftHandBlend=0;
    bool partVisible=true;
    yanEngine::Vector3 leftHandOffset{};
    float leftFingerCurlOffset=0;
};

inline ReloadPoseTransform ReloadTransform(const WeaponReloadTransform& transform) {
    constexpr float kDegreesPerTurn = 360.0f;
    const yanEngine::Vector3 half=transform.rotationDegrees*(std::numbers::pi_v<float>/kDegreesPerTurn);
    const float sx=std::sin(half.x), cx=std::cos(half.x), sy=std::sin(half.y), cy=std::cos(half.y);
    const float sz=std::sin(half.z), cz=std::cos(half.z);
    return {transform.position,{sx*cy*cz-cx*sy*sz,cx*sy*cz+sx*cy*sz,cx*cy*sz-sx*sy*cz,cx*cy*cz+sx*sy*sz}};
}

inline WeaponReloadPose SampleWeaponReload(const WeaponReloadMotion& motion,const WeaponReloadPlayback& playback) {
    float progress=playback.progress;
    const WeaponReloadKey* loopStart=nullptr;
    const WeaponReloadKey* loopEnd=nullptr;
    if (playback.state!=WeaponReloadState::kNone) {
        for (const auto& key:motion.keys) {
            if (key.boundary==WeaponReloadKeyBoundary::kLoopStart) loopStart=&key;
            if (key.boundary==WeaponReloadKeyBoundary::kLoopEnd) loopEnd=&key;
        }
        if (loopStart && loopEnd) {
            switch (playback.state) {
            case WeaponReloadState::kStarting: progress=std::lerp(0.f,loopStart->time,playback.phaseProgress); break;
            case WeaponReloadState::kInsertingRound: progress=std::lerp(loopStart->time,loopEnd->time,playback.phaseProgress); break;
            case WeaponReloadState::kFinishing: progress=std::lerp(loopEnd->time,1.f,playback.phaseProgress); break;
            default: break;
            }
        } else loopEnd=nullptr;
    }
    if (motion.keys.size()<2 || !(progress>0 && progress<1)) return {};
    const auto next=std::upper_bound(motion.keys.begin()+1,motion.keys.end(),progress,
        [](float time,const WeaponReloadKey& key) { return time<key.time; });
    if (next==motion.keys.end()) return {};
    const auto& previous=*(next-1);
    if (next->time<=previous.time) return {};
    float weight=std::clamp((progress-previous.time)/(next->time-previous.time),0.0f,1.0f);
    if (previous.interpolation==WeaponReloadInterpolation::kSmooth) weight=weight*weight*(3-2*weight);
    // The repeated section returns to its entry pose. Editing that pose also updates both joins.
    const auto& start=&previous==loopEnd ? *loopStart : previous;
    const auto& end=&*next==loopEnd ? *loopStart : *next;
    const auto blend=[weight](const WeaponReloadTransform& a,const WeaponReloadTransform& b) {
        return ReloadPoseTransform{a.position+(b.position-a.position)*weight,
            Slerp(ReloadTransform(a).rotation,ReloadTransform(b).rotation,weight)};
    };
    return {blend(start.weapon,end.weapon),blend(start.part,end.part),
        std::lerp(start.leftHandBlend,end.leftHandBlend,weight),start.partVisible,
        start.leftHandOffset+(end.leftHandOffset-start.leftHandOffset)*weight,
        std::lerp(start.leftFingerCurlOffset,end.leftFingerCurlOffset,weight)};
}

inline WeaponReloadPose SampleWeaponReload(const WeaponReloadMotion& motion,float progress) {
    return SampleWeaponReload(motion,WeaponReloadPlayback{progress});
}

// In view space each hand allows a sphere of shoulder translations centered
// at target - shoulder. Choose the smallest common translation, keeping the
// authored shoulder spacing and both bone lengths. Never scale the arms.
inline yanEngine::Vector3 ArmRootShift(yanEngine::Vector3 a, float ra, yanEngine::Vector3 b, float rb) {
    using V=yanEngine::Vector3;
    const auto nearest=[](V center,float radius) {
        const float d=StageLength(center);
        return d<=radius ? V{} : center*((d-radius)/d);
    };
    const auto solve=[&]() -> V {
        const auto first=nearest(a,ra);
        if (StageLength(first-b)<=rb) return first;
        const auto second=nearest(b,rb);
        if (StageLength(second-a)<=ra) return second;
        const float d=StageLength(b-a);
        if (d<1e-6f) return ra<rb ? first : second;
        const auto axis=(b-a)*(1.f/d);
        // Disjoint spheres: split the unreachable gap evenly.
        if (d>=ra+rb) return a+axis*((d+ra-rb)*.5f);
        // Closest point on the disk where both reach boundaries meet.
        const float x=(d*d+ra*ra-rb*rb)/(2*d);
        const auto center=a+axis*x;
        const auto radial=axis*StageDot(center,axis)-center;
        const float radius=std::sqrt(std::max(0.f,ra*ra-x*x));
        return center+radial*std::min(1.f,radius/std::max(1e-6f,StageLength(radial)));
    };
    const auto shift=solve();
    // Extreme edits still use the bounded two-bone solve beyond this limit.
    constexpr float maxShift=.55f;
    return shift*std::min(1.f,maxShift/std::max(1e-6f,StageLength(shift)));
}

struct ArmIKPose {
    yanEngine::Vector3 shoulder, elbow, wrist, planeNormal;
};

// Analytical solution with a small bend at both reach limits. The pole is expressed
// in the same space as the shoulder/target, so camera pitch never changes its side.
inline ArmIKPose SolveArmIK(const yanEngine::Vector3& shoulder,const yanEngine::Vector3& target,const yanEngine::Vector3& pole,
    float upperLength,float lowerLength) {
    const auto delta=target-shoulder;
    const float distance=StageLength(delta);
    const yanEngine::Vector3 axis=distance>1e-5f ? delta*(1/distance) : yanEngine::Vector3{0,0,1};
    auto side=pole-axis*StageDot(pole,axis);
    if (StageLength(side)<1e-4f) {
        const yanEngine::Vector3 reference=std::abs(axis.y)<.9f ? yanEngine::Vector3{0,-1,0} : yanEngine::Vector3{1,0,0};
        side=reference-axis*StageDot(reference,axis);
    }
    side=yanEngine::Matrix4x4::Normalize(side);
    const float reach=std::clamp(distance,std::abs(upperLength-lowerLength)+.002f,upperLength+lowerLength-.002f);
    const float along=(upperLength*upperLength-lowerLength*lowerLength+reach*reach)/(2*reach);
    const float rise=std::sqrt(std::max(0.0f,upperLength*upperLength-along*along));
    return {shoulder,shoulder+axis*along+side*rise,shoulder+axis*reach,
        yanEngine::Matrix4x4::Normalize(yanEngine::Matrix4x4::Cross(side,axis))};
}
