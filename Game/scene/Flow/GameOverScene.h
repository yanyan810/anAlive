#pragma once
#include "IScene.h"
#include "Sprite.h"

class GameOverScene : public yanEngine::IScene {
public:
    void OnEnter(yanEngine::GameApp& app) override;
    void OnExit(yanEngine::GameApp& app) override;
    void Update(yanEngine::GameApp& app, float dt) override;
    void DrawRender(yanEngine::GameApp& app) override;
    void DrawOverlay2D(yanEngine::GameApp& app) override;
    void Draw(yanEngine::GameApp&) override {}
private:
    yanEngine::Sprite background_;
    yanEngine::Sprite logo_;
    yanEngine::Sprite pressSpace_;
    yanEngine::Matrix4x4 uiView_{};
    yanEngine::Matrix4x4 uiProjection_{};
};
