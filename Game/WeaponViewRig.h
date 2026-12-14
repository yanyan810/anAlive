#pragma once
#include "Object3d.h"
#include "FirstPersonArmModel.h"

namespace yanEngine { class GameApp; }

class WeaponViewRig {
public:
    yanEngine::Matrix4x4 Draw(yanEngine::GameApp& app,yanEngine::Object3d& body,yanEngine::Camera& camera,const WeaponReloadMotion& motion,
        const yanEngine::Matrix4x4& baseWorld,const WeaponReloadPlayback& playback,const std::string_view& armProfileId);
    void Reset();
#ifdef USE_IMGUI
    void DrawDebug(const yanEngine::Camera& camera,const RECT& image,bool targets,bool bones) const;
#endif

private:
    friend void RunWeaponReloadRuntimeTests(yanEngine::GameApp& app);
    void BindMovingPart(yanEngine::GameApp& app,yanEngine::Model& model,yanEngine::Camera& camera,const std::string& prefix);
    bool InitializeArms(yanEngine::GameApp& app,yanEngine::Camera& camera,const WeaponArmProfile& profile);
    struct MovingPartDraw {
        yanEngine::Matrix4x4 bind;
        std::unique_ptr<yanEngine::Object3d> object;
    };
    std::unique_ptr<yanEngine::Object3d> arms_;
    std::vector<MovingPartDraw> movingParts_;
    std::optional<FirstPersonArmModel> armModel_;
    yanEngine::Model* boundModel_=nullptr;
    std::string boundPrefix_;
    std::vector<uint32_t> partMeshes_;
    struct GripContact {
        yanEngine::Vector3 wrist{}, surface{};
        bool valid=false;
    };
    std::array<GripContact,2> contacts_{};
    std::array<ArmIKPose,2> poses_{};
    std::array<yanEngine::Vector3,2> targets_{}, grips_{};
    std::array<yanEngine::Matrix4x4,2> wristMatrices_{};
    std::array<float,2> fingerCurls_{};
    float armScale_=1;
    std::string loadedArmProfile_;
    bool poseValid_=false;
};
