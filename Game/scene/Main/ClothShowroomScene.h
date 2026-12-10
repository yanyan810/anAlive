#pragma once
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
#include "IScene.h"
#include "Object3d.h"
#include "Physics/ClothComponent.h"
#include <array>

class ClothShowroomScene final : public yanEngine::IScene {
public:
    void OnEnter(yanEngine::GameApp& app) override;
    void OnExit(yanEngine::GameApp& app) override;
    void Update(yanEngine::GameApp& app,float dt) override;
    void Draw3D(yanEngine::GameApp& app) override;
    void Draw(yanEngine::GameApp&) override {}
    void DrawImGui(yanEngine::GameApp& app) override;
    void SelectModel(int index,bool wait=false);
    yanEngine::ClothComponent& Cloth() { return cloth_[selected_]; }
    yanEngine::Object3d& Character() { return *characters_[selected_]; }
    bool IsCharacterLoaded(int index) const { return index>=0 && index<2 && characters_[index]!=nullptr; }
    int motion_=1; // Procedural Idle/Walk/Run. Source PMX/GLBs contain no clips.
    bool moving_=true, paused_=false;
    float gaitAmplitude_=1;
    float time_=0, yaw_=0, cameraYaw_=0, cameraPitch_=.12f, cameraDistance_=4.6f;
    float cameraTargetHeight_=1;
    bool cameraFollowsCharacter_=false;
    double lastUpdateMilliseconds_=0,lastClothMilliseconds_=0;
private:
    void EnsureCharacter_(int index);
    yanEngine::GameApp* app_=nullptr;
    int pendingSelected_=-1;
    yanEngine::Camera camera_;
    std::array<std::unique_ptr<yanEngine::Object3d>,2> characters_;
    std::array<yanEngine::ClothComponent,2> cloth_;
    int selected_=0;
    float lastMotionTime_=-1, motionPhase_=0;
    float motionFrequency_=1.3f, motionStride_=0, motionKnee_=0, motionLean_=0, motionActivity_=0;
};
#endif
