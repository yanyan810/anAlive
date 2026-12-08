#pragma once

#include "IScene.h"
#include "Vector3.h"

#include <memory>

namespace YanEngine { class Camera; }
namespace YanEngine { class IGameDebugAdapter; }
namespace YanEngine { class Object3d; }

class DebugAITestScene : public YanEngine::IScene {
public:
    DebugAITestScene();
    ~DebugAITestScene() override;

    void OnEnter(YanEngine::GameApp& app) override;
    void OnExit(YanEngine::GameApp& app) override;
    void Update(YanEngine::GameApp& app, float dt) override;
    void DrawRender(YanEngine::GameApp& app) override;
    void Draw(YanEngine::GameApp& app) override;
    void DrawImGui(YanEngine::GameApp& app) override;

    unsigned long long DebugFrame() const { return frameNumber_; }
    int DebugPlayerHp() const { return playerHp_; }
    int DebugEnemyHp() const { return enemyHp_; }
    int DebugEnemyCount() const { return enemyCount_; }
    YanEngine::Vector3 DebugPlayerPosition() const { return playerPosition_; }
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
    std::unique_ptr<YanEngine::IGameDebugAdapter> debugAdapter_;
    std::unique_ptr<YanEngine::Camera> camera_;
    std::unique_ptr<YanEngine::Object3d> groundObject_;
    std::unique_ptr<YanEngine::Object3d> playerObject_;
    std::unique_ptr<YanEngine::Object3d> enemyObject_;

    unsigned long long frameNumber_ = 0;
    int playerHp_ = 100;
    int enemyHp_ = 30;
    int enemyCount_ = 1;
    YanEngine::Vector3 playerPosition_ = {};
    YanEngine::Vector3 velocity_ = {};
    float fps_ = 60.0f;
    float guardTimer_ = 0.0f;
};
