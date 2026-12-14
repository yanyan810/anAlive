#include "GameHUD.h"
#include "Player.h"
#include <algorithm>
#include <cmath>
#include <string>

void GameHUD::Initialize(yanEngine::SpriteCommon* common, yanEngine::DirectXCommon* dx,bool hasThrowables) {
    font_.Initialize(common, dx, hasThrowables ? 288 : 192);
    weaponHUD_.Initialize(common, dx);
    for (yanEngine::Sprite* sprite : {&hpBackground_, &hpBar_, &grabBackground_, &grabProgress_}) {
        sprite->Initialize(common, dx, "resources/white1x1.png");
        sprite->SetAnchorPoint({0, 0});
    }
    const auto& white = yanEngine::TextureManager::GetInstance()->GetMetaData("resources/white1x1.png");
    whiteSize_ = {static_cast<float>(white.width), static_cast<float>(white.height)};
    hpBackground_.SetColor({.75f, .75f, .75f, 1});
    hpBar_.SetColor({0, 0, 0, 1});
    grabBackground_.SetColor({.08f,.04f,.08f,.88f});
    grabProgress_.SetColor({1,.72f,.35f,.95f});
    constexpr auto fluidPath="resources/ui/fast-fluid.png";
    fastFluid_.Initialize(common,dx,fluidPath);
    fastFluid_.SetAnchorPoint({0,0});
    const auto& fluid=yanEngine::TextureManager::GetInstance()->GetMetaData(fluidPath);
    fluidSize_={static_cast<float>(fluid.width),static_cast<float>(fluid.height)};
}

void GameHUD::SetFastStatus(float strength,int presses,int target) {
    fluidStrength_=std::isfinite(strength) ? std::clamp(strength,0.0f,1.0f) : 0.0f;
    grabTarget_=std::clamp(target,0,999);
    grabPresses_=std::clamp(presses,0,grabTarget_);
}

void GameHUD::Update(const Player& player, float width, float height,
    const std::string_view& interactionPrompt,const std::string_view& throwable) {
    constexpr float maxHP = 100.0f;
    hp_ = std::isfinite(player.GetHP()) ? std::clamp(player.GetHP(), 0.0f, maxHP) : 0.0f;
    // Match the weapon panel's bottom margin, scaling both panels on smaller viewports.
    const float scale = std::min({1.0f, width / 1280.0f, height / 720.0f});
    const float x = 28 * scale;
    const float barY = height - 93 * scale;
    hpBackground_.SetPosition({x, barY});
    hpBar_.SetPosition({x, barY});
    hpBackground_.SetScale({280 * scale / whiteSize_.x, 20 * scale / whiteSize_.y, 1});
    hpBar_.SetScale({280 * scale * (hp_ / maxHP) / whiteSize_.x, 20 * scale / whiteSize_.y, 1});
    if (fluidStrength_>0 && fluidSize_.x>0 && fluidSize_.y>0) {
        fastFluid_.SetPosition({0,0});
        fastFluid_.SetScale({width/fluidSize_.x,height/fluidSize_.y,1});
        fastFluid_.SetColor({1,1,1,fluidStrength_});
    }
    font_.Reset();
    if (grabTarget_>0 && scale>0) {
        const std::string hint="MASH SPACE TO ESCAPE  "+std::to_string(grabPresses_)+"/"+std::to_string(grabTarget_);
        const float advance=14*scale;
        const float hintLeft=(width-static_cast<float>(hint.size())*advance)*.5f;
        const float hintTop=height*.72f;
        const float barWidth=260*scale;
        const float barLeft=(width-barWidth)*.5f;
        grabBackground_.SetPosition({barLeft,hintTop+24*scale});
        grabProgress_.SetPosition({barLeft,hintTop+24*scale});
        grabBackground_.SetScale({barWidth/whiteSize_.x,7*scale/whiteSize_.y,1});
        grabProgress_.SetScale({barWidth*grabPresses_/grabTarget_/whiteSize_.x,7*scale/whiteSize_.y,1});
        font_.DrawText(hint,hintLeft+1,hintTop+1,advance,{0,0,0,1});
        font_.DrawText(hint,hintLeft,hintTop,advance,{1,.9f,.75f,1});
    }
    font_.DrawText("HP", x, height - 136 * scale, 20 * scale, {0, 0, 0, 1});
    font_.DrawText(std::to_string(static_cast<int>(std::ceil(hp_))) + " / 100",
        x, height - 60 * scale, 20 * scale, {0, 0, 0, 1});
    if (!interactionPrompt.empty()) {
        const float length=static_cast<float>(interactionPrompt.size());
        const float advance=std::min(18.0f,800.0f/length)*scale;
        const float left=(width-length*advance)*.5f;
        const float top=height*.5f+44*scale;
        font_.DrawText(interactionPrompt,left+1,top+1,advance,{0,0,0,1});
        font_.DrawText(interactionPrompt,left,top,advance,{1,1,1,1});
    }
    weaponHUD_.Update(player.CurrentWeapon(), width, height);
    if (!throwable.empty()) {
        const float left=width-484*scale;
        const float y=height-176*scale;
        const float advance=std::min(16.0f,460.0f/static_cast<float>(throwable.size()))*scale;
        font_.DrawText(throwable,left+1,y+1,advance,{0,0,0,1});
        font_.DrawText(throwable,left,y,advance,{.8f,1,.8f,1});
    }
}

void GameHUD::Draw(const yanEngine::Matrix4x4& view, const yanEngine::Matrix4x4& projection) {
    if (fluidStrength_>0 && fluidSize_.x>0 && fluidSize_.y>0) {
        fastFluid_.Update(view,projection);
        fastFluid_.Draw();
    }
    if (grabTarget_>0) {
        grabBackground_.Update(view,projection);
        grabBackground_.Draw();
        if (grabPresses_>0) { grabProgress_.Update(view,projection); grabProgress_.Draw(); }
    }
    hpBackground_.Update(view, projection);
    hpBackground_.Draw();
    // Avoid a singular transform (zero width) when the player is dead.
    if (hp_ > 0) {
        hpBar_.Update(view, projection);
        hpBar_.Draw();
    }
    font_.Draw(view, projection);
    weaponHUD_.Draw(view, projection);
}
