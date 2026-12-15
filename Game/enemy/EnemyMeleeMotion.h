#pragma once
#include <algorithm>
#include <cstdint>

// Value state copied with AI snapshots. The combat clock drives both the hit and
// the rendered pose; drawing or refreshing transforms never advances the swing.
struct EnemyMeleeMotion {
    float windup=0;   // 0..1 approaching contact
    float recovery=0; // 1..0 after contact
    bool nextLeft=true;

    static float Lead(float interval) { return std::min(.34f,interval*.4f); }
    static float Recovery(float interval) { return std::min(.36f,interval*.4f); }

    void Advance(float dt,float interval,float untilHit,uint32_t hits) {
        if (dt<=0) return;
        windup=std::clamp(1.0f-untilHit/Lead(interval),0.0f,1.0f);
        if (hits) {
            if (hits%2) nextLeft=!nextLeft;
            const float sinceHit=std::max(0.0f,interval-untilHit);
            recovery=std::max(0.0f,1.0f-sinceHit/Recovery(interval));
        } else recovery=std::max(0.0f,recovery-dt/Recovery(interval));
    }
};
