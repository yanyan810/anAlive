#pragma once
#include <algorithm>
#include <cmath>

// Combat only: fall deaths and debug damage use the direct HP path.
class PlayerHitReaction {
public:
    static constexpr float kInvulnerabilitySeconds = .35f;
    static constexpr float kShakeSeconds = .16f;
    static constexpr float kMaxRollRadians = .022f;

    float AcceptHit(float hp, float damage) {
        if (remaining_>0 || !std::isfinite(hp) || hp<=0 || !std::isfinite(damage) || damage<=0) return 0;
        remaining_=kInvulnerabilitySeconds;
        sign_=-sign_;
        return std::min(hp,damage);
    }
    void Advance(float dt) {
        if (std::isfinite(dt) && dt>0) remaining_=std::max(0.0f,remaining_-dt);
    }
    float CameraRoll() const {
        const float elapsed=kInvulnerabilitySeconds-remaining_;
        if (elapsed>=kShakeSeconds) return 0;
        const float t=elapsed/kShakeSeconds;
        const float decay=1-t;
        return sign_*kMaxRollRadians*decay*decay*std::cos(9.424778f*t);
    }

private:
    float remaining_=0;
    float sign_=-1;
};
