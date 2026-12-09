#pragma once
#include "Object3d.h"
#include "FirstPersonArmModel.h"

namespace YanEngine { class GameApp; }

class WeaponViewRig {
public:
    YanEngine::Matrix4x4 Draw(YanEngine::GameApp& app,YanEngine::Object3d& body,YanEngine::Camera& camera,const WeaponReloadMotion& motion,
        const YanEngine::Matrix4x4& baseWorld,const WeaponReloadPlayback& playback,const std::string_view& armProfileId);
    void Reset();
#ifdef USE_IMGUI
    void DrawDebug(const YanEngine::Camera& camera,const RECT& image,bool targets,bool bones) const;
#endif

private:
    friend void RunWeaponReloadRuntimeTests(YanEngine::GameApp& app);
    void BindMovingPart(YanEngine::GameApp& app,YanEngine::Model& model,YanEngine::Camera& camera,const std::string& prefix);
    bool InitializeArms(YanEngine::GameApp& app,YanEngine::Camera& camera,const WeaponArmProfile& profile);
    struct MovingPartDraw {
        YanEngine::Matrix4x4 bind;
        std::unique_ptr<YanEngine::Object3d> object;
    };
    std::unique_ptr<YanEngine::Object3d> arms_;
    std::vector<MovingPartDraw> movingParts_;
    std::optional<FirstPersonArmModel> armModel_;
    YanEngine::Model* boundModel_=nullptr;
    std::string boundPrefix_;
    std::vector<uint32_t> partMeshes_;
    std::array<ArmIKPose,2> poses_{};
    std::array<YanEngine::Vector3,2> targets_{};
    std::array<YanEngine::Matrix4x4,2> wristMatrices_{};
    std::array<float,2> fingerCurls_{};
    float armScale_=1;
    std::string loadedArmProfile_;
    bool poseValid_=false;
};
