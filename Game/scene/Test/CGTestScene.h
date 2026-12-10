#pragma once

#include "IScene.h"
#include "Vector3.h"
#include <memory>
#include <string>
#include <vector>

namespace yanEngine { class Camera; }
namespace yanEngine { class Input; }
namespace yanEngine { class Object3d; }

class CGTestScene : public yanEngine::IScene {
public:
    void OnEnter(yanEngine::GameApp& app) override;
    void OnExit(yanEngine::GameApp& app) override;
    void Update(yanEngine::GameApp& app, float dt) override;
    void DrawRender(yanEngine::GameApp& app) override;
    void Draw(yanEngine::GameApp& app) override;
    void DrawImGui(yanEngine::GameApp& app) override;

private:
    void SelectAnimation_(int index);

    yanEngine::Input* input_ = nullptr;
    std::unique_ptr<yanEngine::Camera> camera_;
    std::unique_ptr<yanEngine::Object3d> model_;
    std::vector<std::string> animationNames_;
    int selectedAnimation_ = 0;
    bool animationPlaying_ = true;
    bool drawBones_ = false;
    bool autoRotate_ = false;
    float modelYaw_ = 0.0f;
    float modelScale_ = 1.0f;
    float boneMarkerScale_ = 0.055f;
    yanEngine::Vector3 boneViewOffset_{ 0.0f, 0.0f, -0.18f };
    int selectedBone_ = -1;
    char boneSearch_[64]{};
    std::string status_;
};
