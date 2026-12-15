#pragma once
#include "UIFont.h"
#include "WeaponSystem.h"
#include <array>
#include <string_view>

// Three persistent equipment rows and a larger readout for the active slot.
// Each rectangle has its own constants; no per-frame texture/buffer creation.
class WeaponHUD {
public:
    void Initialize(yanEngine::SpriteCommon* common, yanEngine::DirectXCommon* dx) {
        for (auto& panel:panels_) {
            panel.Initialize(common,dx,"resources/white1x1.png");
            panel.SetAnchorPoint({0,0});
        }
        const auto& white=yanEngine::TextureManager::GetInstance()->GetMetaData("resources/white1x1.png");
        whiteSize_={static_cast<float>(white.width),static_cast<float>(white.height)};
        font_.Initialize(common,dx,128);
    }
    void Update(const WeaponRuntime* main,const WeaponRuntime* sub,const WeaponRuntime* active,
        bool throwing,std::string_view item,int count,float width,float height) {
        font_.Reset();
        const float scale=std::min({1.0f,width/1280.0f,height/720.0f});
        const float left=width-292*scale,top=height-190*scale;
        using Color=yanEngine::Vector4;
        constexpr Color surface{.014f,.023f,.028f,.89f}, ink{.94f,.98f,1,1};
        constexpr Color accent{.60f,1,.71f,1}, dim{.48f,.58f,.62f,1};
        const auto rect=[&](size_t i,float x,float y,float w,float h,const Color& color) {
            auto& panel=panels_[i];
            panel.SetPosition({left+x*scale,top+y*scale});
            panel.SetScale({w*scale/whiteSize_.x,h*scale/whiteSize_.y,1});
            panel.SetColor(color);
        };
        const auto label=[&](std::string_view str,float x,float y,float size,const Color& color) {
            font_.DrawText(str,left+x*scale,top+y*scale,size*scale,color,.64f);
        };
        const std::array<std::string_view,3> names{
            main ? std::string_view{main->Definition().displayName} : std::string_view{},
            sub ? std::string_view{sub->Definition().displayName} : std::string_view{},item};
        const std::array<std::string_view,3> labels{"MAIN","SUB","ITEM"};
        const int selected=throwing ? 2 : !active ? -1 : active==main ? 0 : 1;
        for (size_t i=0;i<names.size();++i) {
            const bool current=selected==static_cast<int>(i);
            const float y=36*static_cast<float>(i);
            rect(i,0,y,268,33,current ? Color{.045f,.16f,.135f,.96f} : surface);
            rect(i+3,0,y,current ? 6.f : 2.f,33,current ? accent : Color{.22f,.30f,.31f,.8f});
            label(labels[i],13,y+7,14,current ? accent : dim);
            const auto name=names[i].empty() ? std::string_view{"--"} : names[i];
            const float available=i==2 ? 158.f : 196.f;
            const float size=std::min(18.f,available/(.64f*static_cast<float>(name.size())+.36f));
            label(name,60,y+(33-size*1.333f)*.5f,size,names[i].empty() ? dim : ink);
            if (i==2 && count>0) {
                const auto quantity="X"+std::to_string(count);
                label(quantity,260.f-static_cast<float>(quantity.size())*9.6f-5,y+6,15,accent);
            }
        }
        rect(6,0,110,268,56,surface);
        if (throwing) {
            label("LMB",13,119,28,accent);
            label("THROW",169,122,23,ink);
        } else if (active) {
            const int magazine=active->Magazine();
            const auto rounds=std::to_string(magazine);
            const auto reserve=active->InfiniteReserveAmmo() ? std::string{"INF"} : std::to_string(active->Reserve());
            label(rounds,10,113,std::min(37.f,115.f/(.64f*static_cast<float>(rounds.size())+.36f)),
                magazine ? ink : Color{1,.30f,.18f,1});
            label("/ "+reserve,126,113,21,dim);
            label(active->Reloading() ? "RELOADING" : "R  RELOAD",126,140,15,active->Reloading() ? accent : dim);
        } else {
            label("UNARMED",10,122,22,ink);
            label(item.empty() ? "E  PICK UP" : "WHEEL / UP / DOWN",119,128,13,accent);
        }
    }
    void Draw(const yanEngine::Matrix4x4& view,const yanEngine::Matrix4x4& projection) {
        for (auto& sprite:panels_) { sprite.Update(view,projection); sprite.Draw(); }
        font_.Draw(view,projection);
    }
private:
    std::array<yanEngine::Sprite,7> panels_;
    UIFont font_;
    yanEngine::Vector2 whiteSize_{};
};
