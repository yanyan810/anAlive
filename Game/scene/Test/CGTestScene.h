#pragma once

#include "IScene.h"
#include "Vector3.h"
#include <memory>
#include <string>
#include <vector>

namespace YanEngine { class Camera; }
namespace YanEngine { class Input; }
namespace YanEngine { class Object3d; }

class CGTestScene : public YanEngine::IScene {
public:
    void OnEnter(YanEngine::GameApp& app) override;
    void OnExit(YanEngine::GameApp& app) override;
    void Update(YanEngine::GameApp& app, float dt) override;
    void DrawRender(YanEngine::GameApp& app) override;
    void Draw(YanEngine::GameApp& app) override;
    void DrawImGui(YanEngine::GameApp& app) override;

private:
    void SelectAnimation_(int index);

    YanEngine::Input* input_ = nullptr;
    std::unique_ptr<YanEngine::Camera> camera_;
    std::unique_ptr<YanEngine::Object3d> model_;
    std::vector<std::string> animationNames_;
    int selectedAnimation_ = 0;
    bool animationPlaying_ = true;
    bool drawBones_ = false;
    bool autoRotate_ = false;
    float modelYaw_ = 0.0f;
    float modelScale_ = 1.0f;
    float boneMarkerScale_ = 0.055f;
    YanEngine::Vector3 boneViewOffset_{ 0.0f, 0.0f, -0.18f };
    int selectedBone_ = -1;
    char boneSearch_[64]{};
    std::string status_;
};
