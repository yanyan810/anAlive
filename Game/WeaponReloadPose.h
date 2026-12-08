#pragma once
#include "StageWorld.h"
#include "Quaternion.h"
#include "WeaponSystem.h"
#include <numbers>

struct ReloadPoseTransform {
    YanEngine::Vector3 position{};
    YanEngine::Quaternion rotation{};
    YanEngine::Matrix4x4 Matrix() const { return MakeAffineMatrix({1,1,1},rotation,position); }
};

struct WeaponReloadPose {
    ReloadPoseTransform weapon, part;
    float leftHandBlend=0;
    bool partVisible=true;
};

inline ReloadPoseTransform ReloadTransform(const WeaponReloadTransform& transform) {
    const YanEngine::Vector3 half=transform.rotationDegrees*(std::numbers::pi_v<float>/360);
    const float sx=std::sin(half.x), cx=std::cos(half.x), sy=std::sin(half.y), cy=std::cos(half.y);
    const float sz=std::sin(half.z), cz=std::cos(half.z);
    return {transform.position,{sx*cy*cz-cx*sy*sz,cx*sy*cz+sx*cy*sz,cx*cy*sz-sx*sy*cz,cx*cy*cz+sx*sy*sz}};
}

inline WeaponReloadPose SampleWeaponReload(const WeaponReloadMotion& motion,float progress) {
    if (motion.keys.size()<2 || !(progress>0 && progress<1)) return {};
    const auto next=std::upper_bound(motion.keys.begin()+1,motion.keys.end(),progress,
        [](float time,const WeaponReloadKey& key) { return time<key.time; });
    if (next==motion.keys.end()) return {};
    const auto& start=*(next-1);
    if (next->time<=start.time) return {};
    float weight=std::clamp((progress-start.time)/(next->time-start.time),0.0f,1.0f);
    if (start.interpolation==WeaponReloadInterpolation::Smooth) weight=weight*weight*(3-2*weight);
    const auto blend=[weight](const WeaponReloadTransform& a,const WeaponReloadTransform& b) {
        return ReloadPoseTransform{a.position+(b.position-a.position)*weight,
            Slerp(ReloadTransform(a).rotation,ReloadTransform(b).rotation,weight)};
    };
    return {blend(start.weapon,next->weapon),blend(start.part,next->part),
        std::lerp(start.leftHandBlend,next->leftHandBlend,weight),start.partVisible};
}

struct ArmIKPose {
    YanEngine::Vector3 shoulder, elbow, wrist, planeNormal;
};

// Analytical solution with a small bend at both reach limits. The pole is expressed
// in the same space as the shoulder/target, so camera pitch never changes its side.
inline ArmIKPose SolveArmIK(const YanEngine::Vector3& shoulder,const YanEngine::Vector3& target,const YanEngine::Vector3& pole,
    float upperLength,float lowerLength) {
    const auto delta=target-shoulder;
    const float distance=StageLength(delta);
    const YanEngine::Vector3 axis=distance>1e-5f ? delta*(1/distance) : YanEngine::Vector3{0,0,1};
    auto side=pole-axis*StageDot(pole,axis);
    if (StageLength(side)<1e-4f) {
        const YanEngine::Vector3 reference=std::abs(axis.y)<.9f ? YanEngine::Vector3{0,-1,0} : YanEngine::Vector3{1,0,0};
        side=reference-axis*StageDot(reference,axis);
    }
    side=YanEngine::Matrix4x4::Normalize(side);
    const float reach=std::clamp(distance,std::abs(upperLength-lowerLength)+.002f,upperLength+lowerLength-.002f);
    const float along=(upperLength*upperLength-lowerLength*lowerLength+reach*reach)/(2*reach);
    const float rise=std::sqrt(std::max(0.0f,upperLength*upperLength-along*along));
    return {shoulder,shoulder+axis*along+side*rise,shoulder+axis*reach,
        YanEngine::Matrix4x4::Normalize(YanEngine::Matrix4x4::Cross(side,axis))};
}
