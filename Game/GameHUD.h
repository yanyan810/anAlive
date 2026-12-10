#pragma once
#include "UIFont.h"
#include "WeaponHUD.h"

class Player;

class GameHUD {
public:
    void Initialize(yanEngine::SpriteCommon* common, yanEngine::DirectXCommon* dx,bool hasThrowables=false);
    void Update(const Player& player, float width, float height,
        const std::string_view& interactionPrompt={},const std::string_view& throwable={});
    void Draw(const yanEngine::Matrix4x4& view, const yanEngine::Matrix4x4& projection);
private:
    UIFont font_;
    WeaponHUD weaponHUD_;
    yanEngine::Sprite hpBackground_;
    yanEngine::Sprite hpBar_;
    yanEngine::Vector2 whiteSize_{};
    float hp_ = 100.0f;
};
