#pragma once
#include "Model.h"
#include "WeaponReloadPose.h"
#include <span>

struct FirstPersonArmModel {
    struct FingerJoint {
        int32_t index;
        YanEngine::Vector3 axis;
        float radians;
    };
    struct Arm {
        int32_t clavicle, upperArm, forearm, wrist;
        float upperLength, lowerLength;
        YanEngine::Vector3 shoulderPosition, clavicleToShoulder;
        YanEngine::Matrix4x4 clavicleRotation, upperCorrection, lowerCorrection, wristCorrection;
        std::vector<FingerJoint> fingers;
    };
    std::string sourcePath;
    YanEngine::Model* model=nullptr;
    float metersPerUnit=1;
    int lightingMode=1;
    float wristBendLimitDegrees=180;
    float wristRollInfluence=1;
    YanEngine::Vector3 bindShoulderCenter{};
    YanEngine::Matrix4x4 bodyRotation;
    std::array<Arm,2> arms{};

    static std::span<const WeaponArmProfile> Profiles();
    static FirstPersonArmModel Load(const WeaponArmProfile& profile);
    void ApplyPose(YanEngine::Model::Skeleton& skeleton,const std::array<ArmIKPose,2>& poses,
        const std::array<YanEngine::Matrix4x4,2>& wrists,const std::array<float,2>& curls,float armScale) const;
};
