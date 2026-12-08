#pragma once
#include "Object3d.h"
#include "FirstPersonArmModel.h"

class GameApp;

class WeaponViewRig {
public:
    Matrix4x4 Draw(GameApp& app,Object3d& body,Camera& camera,const WeaponReloadMotion& motion,
        const Matrix4x4& baseWorld,float progress);
    void Reset();
#ifdef USE_IMGUI
    void DrawDebug(const Camera& camera,const RECT& image,bool targets,bool bones) const;
#endif

private:
    friend void RunWeaponReloadRuntimeTests(GameApp& app);
    void BindMovingPart(GameApp& app,Model& model,Camera& camera,const std::string& prefix);
    bool InitializeArms(GameApp& app,Camera& camera);
    std::unique_ptr<Object3d> arms_, movingPart_;
    std::optional<FirstPersonArmModel> armModel_;
    Model* boundModel_=nullptr;
    std::string boundPrefix_;
    std::vector<uint32_t> partMeshes_;
    std::array<ArmIKPose,2> poses_{};
    std::array<Vector3,2> targets_{};
    std::array<Matrix4x4,2> wristMatrices_{};
    std::array<float,2> fingerCurls_{};
    float armScale_=1;
    bool armInitializationTried_=false;
    bool poseValid_=false;
};
