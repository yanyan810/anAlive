#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace EnemySpecial {

// Rules only. The caller owns motion sweeps, aim, damage, visuals and pooled Enemy lifetime.
// Call Tick once per live game tick for each eligible enemy, and store State in game snapshots.
enum class Kind : uint8_t { None, Tank, Shooter, Fast };
enum class Phase : uint8_t { Ready, Guard, Windup, Charge, Recover, Flee, Regen, Airborne, Grab, Crumble };

struct Config {
    float tankGuardRange=9.f, tankChargeRange=12.f, tankMinChargeRange=2.3f;
    float tankGuardTime=.55f, tankWindupTime=.65f, tankChargeTime=1.15f, tankRecoverTime=1.25f;
    float tankGuardMove=.25f, tankGuardDamageMultiplier=.35f, tankChargeMove=4.f, tankBlindChargeMove=4.8f;
    float tankChargeDamage=23.f, tankChargeImpact=4.5f;
    int tankBlindCharges=3;
    float shooterThrowRange=16.f, shooterMinThrowRange=3.f, shooterFleeTime=4.5f;
    float shooterTellTime=.5f, shooterRegenerateTime=15.5f;
    float shooterFleeMove=1.4f, shooterThrowCooldown=6.f, shooterHeadDamage=8.f, shooterHeadSpeed=12.f;
    int shooterReinforcements=2;
    float fastPounceRange=6.5f, fastMinPounceRange=1.2f, fastTellTime=.37f, fastPounceTime=.75f;
    float fastPounceMove=3.4f, fastGrabTime=4.f, fastRecoverTime=2.f, fastMissRecoverTime=.9f;
    float fastPounceDamage=5.f, fastFluidDamage=30.f, fastFluidSlow=.7f, fastFluidSlowTime=5.f, fastFluidVisualTime=6.f;
};

struct State {
    Phase phase=Phase::Ready;
    float remaining=0.f;
    float cooldown=0.f;
    uint8_t blindCharges=0;
};

struct Input {
    bool active=true;
    bool canSeePlayer=false;
    bool canAttack=true;
    bool eyesIntact=true;
    bool armsIntact=true;
    bool legsIntact=true;
    bool headIntact=true;
    bool fluidIntact=true;
    bool closeEnoughToHit=false;
    bool chargeBlocked=false;
    bool escapeRequested=false;
    bool grabAllowed=true;
    bool playerAlive=true;
    bool interrupted=false;
    bool wasHit=false;
    float distance=std::numeric_limits<float>::infinity();
};

struct Output {
    float movementMultiplier=1.f;
    bool steerAway=false;
    bool suppressBaseAttack=false;
    bool guard=false;
    bool beginCharge=false, charge=false, chargeHit=false, berserk=false;
    bool beginPounce=false, pounce=false, pounceHit=false;
    bool grabStarted=false, grabEnded=false, holdingPlayer=false, applyFluid=false, selfDestruct=false;
    bool throwHead=false, callReinforcements=false, regenerateHead=false;
    bool crumble=false;
};

inline float RuleSeconds(float value, float fallback=.1f) {
    return std::isfinite(value) ? std::clamp(value,.001f,60.f) : fallback;
}
inline float RuleMultiplier(float value, float fallback=1.f) {
    return std::isfinite(value) ? std::clamp(value,0.f,12.f) : fallback;
}
inline bool Within(float distance,float nearBound,float farBound) {
    return std::isfinite(distance) && distance>=std::max(0.f,nearBound) && distance<=farBound;
}
inline void SetPhase(State& state, Phase phase, float seconds=0.f) {
    state.phase=phase;
    state.remaining=phase==Phase::Ready || phase==Phase::Crumble ? 0.f : RuleSeconds(seconds);
}

inline Output Tick(Kind kind, State& state, const Config& config, const Input& in, float dt) {
    Output out;
    if (kind==Kind::None) return out;
    // Cap a catch-up tick: crossing multiple transitions at once would hide the visible tell
    // and can emit contradictory acquire/release events in a single frame.
    dt=std::isfinite(dt) ? std::clamp(dt,0.f,.25f) : 0.f;
    if (in.active) {
        state.remaining=std::max(0.f,state.remaining-dt);
        state.cooldown=std::max(0.f,state.cooldown-dt);
    }
    const bool elapsed=state.remaining<=0.f;
    const bool engaged=in.playerAlive && in.canSeePlayer && in.canAttack;
    if (kind==Kind::Tank) {
        const bool blind=!in.eyesIntact;
        const bool canCharge=in.playerAlive && in.legsIntact && (blind || engaged);
        out.berserk=blind;
        const auto beginCharge=[&] {
            if (blind && state.blindCharges<std::numeric_limits<uint8_t>::max()) ++state.blindCharges;
            SetPhase(state,Phase::Charge,config.tankChargeTime);
            out.beginCharge=true;
        };
        if (in.active) {
            if (in.interrupted && state.phase!=Phase::Ready && state.phase!=Phase::Crumble
                && state.phase!=Phase::Recover) {
                SetPhase(state,Phase::Recover,config.tankRecoverTime);
            } else switch (state.phase) {
            case Phase::Ready:
                if (in.interrupted) break;
                if (blind && (!in.legsIntact || state.blindCharges>=std::clamp(config.tankBlindCharges,1,255))) {
                    SetPhase(state,Phase::Crumble);
                    out.crumble=true;
                } else if (canCharge && (blind || Within(in.distance,config.tankMinChargeRange,config.tankChargeRange))) {
                    if (!blind && in.armsIntact && in.distance<=config.tankGuardRange)
                        SetPhase(state,Phase::Guard,config.tankGuardTime);
                    else
                        SetPhase(state,Phase::Windup,config.tankWindupTime);
                }
                break;
            case Phase::Guard:
                if (!canCharge) SetPhase(state,Phase::Recover,config.tankRecoverTime);
                else if (elapsed || !in.armsIntact || blind) SetPhase(state,Phase::Windup,config.tankWindupTime);
                break;
            case Phase::Windup:
                if (!canCharge) SetPhase(state,Phase::Recover,config.tankRecoverTime);
                else if (elapsed) beginCharge();
                break;
            case Phase::Charge:
                out.chargeHit=in.playerAlive && in.closeEnoughToHit && !in.chargeBlocked && in.legsIntact;
                if (elapsed || in.chargeBlocked || out.chargeHit || !in.legsIntact || !in.playerAlive)
                    SetPhase(state,Phase::Recover,config.tankRecoverTime);
                break;
            case Phase::Recover:
                if (elapsed) SetPhase(state,Phase::Ready);
                break;
            default:
                break;
            }
        }
        out.guard=state.phase==Phase::Guard && in.armsIntact && !blind;
        out.charge=state.phase==Phase::Charge;
        out.suppressBaseAttack=state.phase!=Phase::Ready || blind;
        out.movementMultiplier=out.charge ? RuleMultiplier(blind ? config.tankBlindChargeMove : config.tankChargeMove)
            : out.guard ? RuleMultiplier(config.tankGuardMove)
            : state.phase==Phase::Windup || state.phase==Phase::Crumble ? 0.f
            : state.phase==Phase::Recover ? .45f : 1.f;
    } else if (kind==Kind::Shooter) {
        if (in.active) {
            const auto backToReady=[&] {
                SetPhase(state,Phase::Ready);
                state.cooldown=RuleSeconds(config.shooterThrowCooldown);
            };
            switch (state.phase) {
            case Phase::Ready:
                if (!in.headIntact) SetPhase(state,Phase::Flee,config.shooterFleeTime);
                else if (!in.interrupted && engaged && state.cooldown<=0.f &&
                         Within(in.distance,config.shooterMinThrowRange,config.shooterThrowRange))
                    SetPhase(state,Phase::Windup,config.shooterTellTime);
                break;
            case Phase::Windup:
                if (!in.headIntact) SetPhase(state,Phase::Flee,config.shooterFleeTime);
                else if (!engaged || in.interrupted) backToReady();
                else if (elapsed) {
                    out.throwHead=true;
                    out.callReinforcements=config.shooterReinforcements>0;
                    SetPhase(state,Phase::Flee,config.shooterFleeTime);
                }
                break;
            case Phase::Flee:
                if (elapsed) {
                    if (in.headIntact) backToReady();
                    else SetPhase(state,Phase::Regen,config.shooterRegenerateTime);
                }
                break;
            case Phase::Regen:
                if (in.headIntact) backToReady();
                else if (in.wasHit || in.interrupted) SetPhase(state,Phase::Flee,config.shooterFleeTime);
                else if (elapsed) {
                    out.regenerateHead=true;
                    backToReady();
                }
                break;
            default:
                break;
            }
        }
        out.steerAway=state.phase==Phase::Flee;
        out.movementMultiplier=out.steerAway ? RuleMultiplier(config.shooterFleeMove)
            : state.phase==Phase::Windup || state.phase==Phase::Regen ? 0.f : 1.f;
        out.suppressBaseAttack=true;
    } else if (kind==Kind::Fast) {
        const bool canPounce=engaged && in.legsIntact;
        if (in.active) {
            if (state.phase==Phase::Grab && (!in.playerAlive || in.escapeRequested || in.interrupted || !in.fluidIntact)) {
                out.grabEnded=true;
                SetPhase(state,Phase::Recover,config.fastRecoverTime);
            } else if (in.interrupted && (state.phase==Phase::Windup || state.phase==Phase::Airborne)) {
                SetPhase(state,Phase::Recover,config.fastMissRecoverTime);
            } else switch (state.phase) {
            case Phase::Ready:
                if (!in.interrupted && canPounce && in.grabAllowed &&
                    Within(in.distance,config.fastMinPounceRange,config.fastPounceRange))
                    SetPhase(state,Phase::Windup,config.fastTellTime);
                break;
            case Phase::Windup:
                if (!canPounce || !in.grabAllowed) SetPhase(state,Phase::Recover,config.fastMissRecoverTime);
                else if (elapsed) {
                    SetPhase(state,Phase::Airborne,config.fastPounceTime);
                    out.beginPounce=true;
                }
                break;
            case Phase::Airborne:
                if (in.chargeBlocked || !in.playerAlive || !in.legsIntact)
                    SetPhase(state,Phase::Recover,config.fastMissRecoverTime);
                else if (in.closeEnoughToHit && in.canAttack && in.grabAllowed) {
                    out.pounceHit=true;
                    if (in.fluidIntact) {
                        SetPhase(state,Phase::Grab,config.fastGrabTime);
                        out.grabStarted=true;
                    } else SetPhase(state,Phase::Recover,config.fastMissRecoverTime);
                } else if (elapsed) SetPhase(state,Phase::Recover,config.fastMissRecoverTime);
                break;
            case Phase::Grab:
                if (elapsed) {
                    out.grabEnded=true;
                    out.applyFluid=true;
                    out.selfDestruct=true;
                    SetPhase(state,Phase::Crumble);
                }
                break;
            case Phase::Recover:
                if (elapsed) SetPhase(state,Phase::Ready);
                break;
            default:
                break;
            }
        }
        out.pounce=state.phase==Phase::Airborne;
        out.holdingPlayer=state.phase==Phase::Grab && in.playerAlive;
        out.suppressBaseAttack=state.phase!=Phase::Ready;
        out.movementMultiplier=out.pounce ? RuleMultiplier(config.fastPounceMove)
            : state.phase==Phase::Windup || state.phase==Phase::Grab || state.phase==Phase::Crumble ? 0.f
            : state.phase==Phase::Recover ? .25f : 1.f;
    }
    return out;
}

} // namespace EnemySpecial

