#pragma once
#include "UIFont.h"
#include "WeaponHUD.h"

class Player;

class GameHUD {
public:
    void Initialize(YanEngine::SpriteCommon* common, YanEngine::DirectXCommon* dx,bool hasThrowables=false);
    void Update(const Player& player, float width, float height,
        const std::string_view& interactionPrompt={},const std::string_view& throwable={});
    void Draw(const YanEngine::Matrix4x4& view, const YanEngine::Matrix4x4& projection);
private:
    UIFont font_;
    WeaponHUD weaponHUD_;
    YanEngine::Sprite hpBackground_;
    YanEngine::Sprite hpBar_;
    YanEngine::Vector2 whiteSize_{};
    float hp_ = 100.0f;
};
