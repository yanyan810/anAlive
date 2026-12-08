#pragma once
#include "UIFont.h"
#include "WeaponHUD.h"

class Player;

class GameHUD {
public:
    void Initialize(SpriteCommon* common, DirectXCommon* dx,bool hasThrowables=false);
    void Update(const Player& player, float width, float height,
        std::string_view interactionPrompt={},std::string_view throwable={});
    void Draw(const Matrix4x4& view, const Matrix4x4& projection);
private:
    UIFont font_;
    WeaponHUD weaponHUD_;
    Sprite hpBackground_;
    Sprite hpBar_;
    Vector2 whiteSize_{};
    float hp_ = 100.0f;
};
