#pragma once
#include <algorithm>
#include <cmath>

// Scene owns the grabber identity and struggle input.
struct PlayerFastStatus {
    float grabTime=0, slowTime=0, slowFactor=1, obscureTime=0;
    bool TryGrab(float seconds) {
        if (grabTime>0 || !std::isfinite(seconds) || seconds<=0) return false;
        grabTime=std::min(seconds,10.0f);
        return true;
    }
    void ApplyFluid(float seconds,float speedMultiplier,float obscureSeconds) {
        if (std::isfinite(seconds) && seconds>0 && std::isfinite(speedMultiplier)) {
            const float factor=std::clamp(speedMultiplier,.1f,1.0f);
            if (slowTime<=0 || factor<=slowFactor) {
                slowTime=std::min(seconds,30.0f);
                slowFactor=factor;
            }
        }
        if (std::isfinite(obscureSeconds) && obscureSeconds>0)
            obscureTime=std::max(obscureTime,std::min(obscureSeconds,30.0f));
    }
    void Advance(float dt) {
        if (!std::isfinite(dt) || dt<=0) return;
        grabTime=std::max(0.0f,grabTime-dt);
        slowTime=std::max(0.0f,slowTime-dt);
        obscureTime=std::max(0.0f,obscureTime-dt);
        if (slowTime==0) slowFactor=1;
    }
    float MovementMultiplier() const { return slowTime>0 ? slowFactor : 1.0f; }
    float Obscure() const { return std::clamp(obscureTime,0.0f,1.0f); }
};
