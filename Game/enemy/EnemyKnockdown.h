#pragma once
#include "Vector3.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

struct EnemyKnockdownSettings {
    float mass=1.0f, resistance=1.0f, contactImpact=0.0f;
    float recoverTime=1.6f, chainScale=.65f;
};

struct EnemyKnockdown {
    static constexpr uint32_t kMaxChainDepth=2;
    yanEngine::Vector3 direction{};
    float duration=0, elapsed=0, impulse=0, slideSpeed=0;
    uint32_t depth=0;
    bool chainSpent=false;

    bool Active() const { return elapsed<duration; }
    bool Sliding() const { return Active() && elapsed<.36f && slideSpeed>.12f; }
    bool Begin(const EnemyKnockdownSettings& settings,float impact,const yanEngine::Vector3& sourceDirection,
        float stability,uint32_t chainDepth) {
        if (Active() || settings.resistance<=0 || settings.recoverTime<=0 ||
            chainDepth>kMaxChainDepth || !std::isfinite(impact) || impact<=0) return false;
        const float threshold=settings.resistance*settings.mass*std::clamp(stability,.4f,1.0f);
        const float length=std::hypot(sourceDirection.x,sourceDirection.z);
        if (impact<threshold || !std::isfinite(length) || length<1e-5f) return false;
        direction={sourceDirection.x/length,0,sourceDirection.z/length};
        elapsed=0; duration=settings.recoverTime;
        impulse=std::min(impact,24.0f);
        slideSpeed=std::clamp(1.9f*impulse/settings.mass,1.0f,9.0f);
        depth=chainDepth; chainSpent=false;
        return true;
    }
    // Integrate the decaying impulse consistently at different frame rates.
    float Advance(float dt) {
        if (!Active() || !std::isfinite(dt) || dt<=0) return 0;
        constexpr float damping=7.0f;
        const auto slidingDt=std::clamp(std::min(dt,duration-elapsed),0.0f,std::max(0.0f,.36f-elapsed));
        const float retain=std::exp(-damping*slidingDt);
        const float distance=slideSpeed*(1-retain)/damping;
        slideSpeed*=retain;
        elapsed=std::min(duration,elapsed+dt);
        return distance;
    }
    float Tilt() const {
        if (!Active()) return 0;
        const float fall=std::min(.18f,duration*.33f);
        const float rise=std::min(.35f,duration*.33f);
        const float t=std::clamp(std::min(elapsed/fall,(duration-elapsed)/rise),0.0f,1.0f);
        return 1.48f*t*t*(3-2*t);
    }
    float ChainImpact(const EnemyKnockdownSettings& settings,const yanEngine::Vector3& targetDirection) const {
        if (!Sliding() || chainSpent || depth>=kMaxChainDepth) return 0;
        const float length=std::hypot(targetDirection.x,targetDirection.z);
        if (!std::isfinite(length) || length<1e-5f) return 0;
        const float alignment=(targetDirection.x*direction.x+targetDirection.z*direction.z)/length;
        return alignment<.45f ? 0.0f : impulse*settings.chainScale*alignment;
    }
};
