#pragma once
#include "UIFont.h"
#include "WeaponHUD.h"

class Player;

class GameHUD {
public:
    void Initialize(yanEngine::SpriteCommon* common, yanEngine::DirectXCommon* dx,bool hasThrowables=false);
    void Update(const Player& player, float width, float height,
        const std::string_view& interactionPrompt={},const std::string_view& throwable={},int throwableCount=0);
    // Normalized liquid strength, then completed and required struggle presses.
    void SetFastStatus(float strength,int presses,int target);
    void Draw(const yanEngine::Matrix4x4& view, const yanEngine::Matrix4x4& projection);
private:
    UIFont font_;
    WeaponHUD weaponHUD_;
    yanEngine::Sprite hpPanel_,hpCrossH_,hpCrossV_,hpBackground_;
    yanEngine::Sprite hpBar_;
    yanEngine::Sprite fastFluid_, grabBackground_, grabProgress_;
    yanEngine::Vector2 fluidSize_{};
    float fluidStrength_=0;
    int grabPresses_=0, grabTarget_=0;
    yanEngine::Vector2 whiteSize_{};
    float hp_ = 100.0f;
};
