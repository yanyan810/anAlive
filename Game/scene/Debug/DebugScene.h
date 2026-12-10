#pragma once
#include "IScene.h"
#include "LevelLoader.h"
#include "Object3d.h"
#include "Camera.h"
#include <memory>
#include <vector>

namespace yanEngine { class Input; }

/// <summary>
/// LevelLoaderの動作確認用デバッグシーン
/// Blenderから出力したJSONを読み込んでオブジェクトを配置する
/// </summary>
class DebugScene : public yanEngine::IScene {
public:
    void OnEnter(yanEngine::GameApp& app) override;
    void OnExit(yanEngine::GameApp& app) override;
    void Update(yanEngine::GameApp& app, float dt) override;
    void DrawRender(yanEngine::GameApp& app) override;
    void Draw(yanEngine::GameApp& app) override;
    void DrawImGui(yanEngine::GameApp& app) override;

private:
    yanEngine::Input* input_ = nullptr;
    std::unique_ptr<yanEngine::Camera> camera_;

    // LevelLoaderで読み込んだオブジェクト
    std::vector<std::unique_ptr<yanEngine::Object3d>> levelObjects_;

    // デバッグ用: 読み込んだObjectDataをImGuiで表示する
    yanEngine::LevelLoader::LevelData levelData_;

    // カメラ操作
    float camYaw_   = 0.0f;
    float camPitch_ = 0.3f;
    float camDist_  = 30.0f;
};
