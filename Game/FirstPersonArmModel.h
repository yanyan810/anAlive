#pragma once
#include "Model.h"
#include "WeaponReloadPose.h"

struct FirstPersonArmModel {
    struct FingerJoint {
        int32_t index;
        Vector3 axis;
        float radians;
    };
    struct Arm {
        int32_t clavicle, upperArm, forearm, wrist;
        float upperLength, lowerLength;
        Vector3 shoulderPosition, clavicleToShoulder;
        Matrix4x4 clavicleRotation, upperCorrection, lowerCorrection, wristCorrection;
        std::vector<FingerJoint> fingers;
    };
    std::string sourcePath;
    Model* model=nullptr;
    float metersPerUnit=1;
    Vector3 bindShoulderCenter{};
    Matrix4x4 bodyRotation;
    std::array<Arm,2> arms{};

    static FirstPersonArmModel Load();
    void ApplyPose(Model::Skeleton& skeleton,const std::array<ArmIKPose,2>& poses,
        const std::array<Matrix4x4,2>& wrists,const std::array<float,2>& curls,float armScale) const;
};
