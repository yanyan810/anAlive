#include "GameHUD.h"
#include "Player.h"
#include <algorithm>
#include <cmath>
#include <string>

void GameHUD::Initialize(yanEngine::SpriteCommon* common, yanEngine::DirectXCommon* dx,bool hasThrowables) {
    font_.Initialize(common, dx, hasThrowables ? 288 : 192);
    weaponHUD_.Initialize(common, dx);
    for (yanEngine::Sprite* sprite : {&hpPanel_, &hpCrossH_, &hpCrossV_, &hpBackground_, &hpBar_, &grabBackground_, &grabProgress_}) {
        sprite->Initialize(common, dx, "resources/white1x1.png");
        sprite->SetAnchorPoint({0, 0});
    }
    const auto& white = yanEngine::TextureManager::GetInstance()->GetMetaData("resources/white1x1.png");
    whiteSize_ = {static_cast<float>(white.width), static_cast<float>(white.height)};
    hpPanel_.SetColor({.014f,.023f,.028f,.89f});
    hpBackground_.SetColor({.115f,.15f,.16f,1});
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
    const std::string_view& interactionPrompt,const std::string_view& throwable,int throwableCount) {
    constexpr float maxHP = 100.0f;
    hp_ = std::isfinite(player.GetHP()) ? std::clamp(player.GetHP(), 0.0f, maxHP) : 0.0f;
    // Match the weapon panel's bottom margin, scaling both panels on smaller viewports.
    const float scale = std::min({1.0f, width / 1280.0f, height / 720.0f});
    const float x=24*scale,top=height-108*scale;
    const yanEngine::Vector4 health=hp_<=25 ? yanEngine::Vector4{1,.24f,.17f,1} :
        hp_<=50 ? yanEngine::Vector4{1,.69f,.19f,1} : yanEngine::Vector4{.60f,1,.71f,1};
    const auto place=[&](yanEngine::Sprite& sprite,float left,float y,float w,float h) {
        sprite.SetPosition({x+left*scale,top+y*scale});
        sprite.SetScale({w*scale/whiteSize_.x,h*scale/whiteSize_.y,1});
    };
    place(hpPanel_,0,0,244,84);
    place(hpCrossH_,16,26,28,8);
    place(hpCrossV_,26,16,8,28);
    hpCrossH_.SetColor(health); hpCrossV_.SetColor(health); hpBar_.SetColor(health);
    place(hpBackground_,16,56,212,13);
    place(hpBar_,16,56,212*hp_/maxHP,13);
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
    font_.DrawText(std::to_string(static_cast<int>(std::ceil(hp_))),x+54*scale,top+4*scale,
        36*scale,{.96f,1,1,1},.64f);
    font_.DrawText(hp_<=25 ? "LOW HP" : "HEALTH",x+160*scale,top+22*scale,16*scale,health,.64f);
    if (!interactionPrompt.empty()) {
        const float length=static_cast<float>(interactionPrompt.size());
        const float advance=std::min(18.0f,800.0f/length)*scale;
        const float left=(width-length*advance)*.5f;
        const float top=height*.5f+44*scale;
        font_.DrawText(interactionPrompt,left+1,top+1,advance,{0,0,0,1});
        font_.DrawText(interactionPrompt,left,top,advance,{1,1,1,1});
    }
    const auto* active=player.CurrentWeapon().Definition().id.empty() ? nullptr : &player.CurrentWeapon();
    weaponHUD_.Update(player.GunInSlot(WeaponSlot::kMain),player.GunInSlot(WeaponSlot::kSub),active,
        player.IsThrowableSelected(),throwable,throwableCount,width,height);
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
    for (auto* sprite:{&hpPanel_,&hpCrossH_,&hpCrossV_}) { sprite->Update(view,projection); sprite->Draw(); }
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
