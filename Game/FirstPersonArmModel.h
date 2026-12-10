#pragma once
#include "Model.h"
#include "WeaponReloadPose.h"
#include <span>

struct FirstPersonArmModel {
    struct FingerJoint {
        int32_t index;
        yanEngine::Vector3 axis;
        float radians;
    };
    struct Arm {
        int32_t clavicle, upperArm, forearm, wrist;
        float upperLength, lowerLength;
        yanEngine::Vector3 shoulderPosition, clavicleToShoulder;
        yanEngine::Matrix4x4 clavicleRotation, upperCorrection, lowerCorrection, wristCorrection;
        std::vector<FingerJoint> fingers;
    };
    std::string sourcePath;
    yanEngine::Model* model=nullptr;
    float metersPerUnit=1;
    int lightingMode=1;
    float wristBendLimitDegrees=180;
    float wristRollInfluence=1;
    yanEngine::Vector3 bindShoulderCenter{};
    yanEngine::Matrix4x4 bodyRotation;
    std::array<Arm,2> arms{};

    static std::span<const WeaponArmProfile> Profiles();
    static FirstPersonArmModel Load(const WeaponArmProfile& profile);
    void ApplyPose(yanEngine::Model::Skeleton& skeleton,const std::array<ArmIKPose,2>& poses,
        const std::array<yanEngine::Matrix4x4,2>& wrists,const std::array<float,2>& curls,float armScale) const;
};
