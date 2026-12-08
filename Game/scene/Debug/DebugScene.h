#pragma once
#include "IScene.h"
#include "LevelLoader.h"
#include "Object3d.h"
#include "Camera.h"
#include <memory>
#include <vector>

namespace YanEngine { class Input; }

/// <summary>
/// LevelLoaderの動作確認用デバッグシーン
/// Blenderから出力したJSONを読み込んでオブジェクトを配置する
/// </summary>
class DebugScene : public YanEngine::IScene {
public:
    void OnEnter(YanEngine::GameApp& app) override;
    void OnExit(YanEngine::GameApp& app) override;
    void Update(YanEngine::GameApp& app, float dt) override;
    void DrawRender(YanEngine::GameApp& app) override;
    void Draw(YanEngine::GameApp& app) override;
    void DrawImGui(YanEngine::GameApp& app) override;

private:
    YanEngine::Input* input_ = nullptr;
    std::unique_ptr<YanEngine::Camera> camera_;

    // LevelLoaderで読み込んだオブジェクト
    std::vector<std::unique_ptr<YanEngine::Object3d>> levelObjects_;

    // デバッグ用: 読み込んだObjectDataをImGuiで表示する
    YanEngine::LevelLoader::LevelData levelData_;

    // カメラ操作
    float camYaw_   = 0.0f;
    float camPitch_ = 0.3f;
    float camDist_  = 30.0f;
};
