#pragma once
#include "IScene.h"
#include "Sprite.h"

class GameOverScene : public YanEngine::IScene {
public:
    void OnEnter(YanEngine::GameApp& app) override;
    void OnExit(YanEngine::GameApp& app) override;
    void Update(YanEngine::GameApp& app, float dt) override;
    void DrawRender(YanEngine::GameApp& app) override;
    void DrawOverlay2D(YanEngine::GameApp& app) override;
    void Draw(YanEngine::GameApp&) override {}
private:
    YanEngine::Sprite background_;
    YanEngine::Sprite logo_;
    YanEngine::Sprite pressSpace_;
    YanEngine::Matrix4x4 uiView_{};
    YanEngine::Matrix4x4 uiProjection_{};
};
