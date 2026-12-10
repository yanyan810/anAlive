#pragma once

#include "IScene.h"
#include "Vector3.h"

#include <memory>

namespace yanEngine { class Camera; }
namespace yanEngine { class IGameDebugAdapter; }
namespace yanEngine { class Object3d; }

class DebugAITestScene : public yanEngine::IScene {
public:
    DebugAITestScene();
    ~DebugAITestScene() override;

    void OnEnter(yanEngine::GameApp& app) override;
    void OnExit(yanEngine::GameApp& app) override;
    void Update(yanEngine::GameApp& app, float dt) override;
    void DrawRender(yanEngine::GameApp& app) override;
    void Draw(yanEngine::GameApp& app) override;
    void DrawImGui(yanEngine::GameApp& app) override;

    unsigned long long DebugFrame() const { return frameNumber_; }
    int DebugPlayerHp() const { return playerHp_; }
    int DebugEnemyHp() const { return enemyHp_; }
    int DebugEnemyCount() const { return enemyCount_; }
    yanEngine::Vector3 DebugPlayerPosition() const { return playerPosition_; }
    float DebugFps() const { return fps_; }

    void DebugMoveLeft();
    void DebugMoveRight();
    void DebugJump();
    void DebugAttack();
    void DebugGuard();
    void DebugWait();

private:
    void ResetDummyState_();
    void UpdateDebugObjects_(float dt);

private:
    std::unique_ptr<yanEngine::IGameDebugAdapter> debugAdapter_;
    std::unique_ptr<yanEngine::Camera> camera_;
    std::unique_ptr<yanEngine::Object3d> groundObject_;
    std::unique_ptr<yanEngine::Object3d> playerObject_;
    std::unique_ptr<yanEngine::Object3d> enemyObject_;

    unsigned long long frameNumber_ = 0;
    int playerHp_ = 100;
    int enemyHp_ = 30;
    int enemyCount_ = 1;
    yanEngine::Vector3 playerPosition_ = {};
    yanEngine::Vector3 velocity_ = {};
    float fps_ = 60.0f;
    float guardTimer_ = 0.0f;
};
