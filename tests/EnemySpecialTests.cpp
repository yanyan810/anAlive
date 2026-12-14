#include "../Game/enemy/EnemySpecial.h"

#include <cstdlib>
#include <iostream>
#include <limits>

using namespace EnemySpecial;
namespace {
void Require(bool condition,const char* label) {
    if (condition) return;
    std::cerr << label << '\n';
    std::exit(1);
}
void Reach(Kind kind,State& state,const Config& config,const Input& in,Phase target) {
    for (int i=0;i<250 && state.phase!=target;++i) Tick(kind,state,config,in,.1f);
    Require(state.phase==target,"expected phase was never reached");
}
Input Seen(float distance) {
    Input in;
    in.canSeePlayer=true;
    in.distance=distance;
    return in;
}
}

int main() {
    const Config cfg;
    const auto tankTarget=Seen(5.f);
    State tank;
    Require(!Tick(Kind::None,tank,cfg,tankTarget,.1f).suppressBaseAttack,"legacy attack overridden");
    const auto guard=Tick(Kind::Tank,tank,cfg,tankTarget,.1f);
    Require(guard.guard && guard.suppressBaseAttack,"Tank did not guard during its tell");
    const float pauseAt=tank.remaining;
    auto sleeping=tankTarget;
    sleeping.active=false;
    Tick(Kind::Tank,tank,cfg,sleeping,1.f);
    Require(tank.remaining==pauseAt,"paused time advanced");
    State restoredTank=tank;
    Reach(Kind::Tank,tank,cfg,tankTarget,Phase::Charge);
    Reach(Kind::Tank,restoredTank,cfg,tankTarget,Phase::Charge);
    Require(tank.remaining==restoredTank.remaining,"Tank copy diverged");
    auto hit=tankTarget;
    hit.closeEnoughToHit=true;
    Require(Tick(Kind::Tank,tank,cfg,hit,.01f).chargeHit,"Tank charge should hit");
    Require(!Tick(Kind::Tank,tank,cfg,hit,.01f).chargeHit,"Tank charge hit repeated");
    auto blocked=hit;
    blocked.chargeBlocked=true;
    Require(!Tick(Kind::Tank,restoredTank,cfg,blocked,.01f).chargeHit,"Tank charge damaged through wall");

    State blind;
    Input noSight;
    noSight.eyesIntact=false;
    int charges=0, crumbles=0;
    for (int i=0;i<500;++i) {
        const auto action=Tick(Kind::Tank,blind,cfg,noSight,.1f);
        charges+=static_cast<int>(action.beginCharge);
        crumbles+=static_cast<int>(action.crumble);
    }
    Require(charges==cfg.tankBlindCharges && crumbles==1 && blind.phase==Phase::Crumble,
        "blind Tank failed its finite charge and self-crumble sequence");

    State shooter;
    auto out=Tick(Kind::Shooter,shooter,cfg,Seen(12.f),.1f);
    Require(shooter.phase==Phase::Windup && !out.throwHead && out.suppressBaseAttack && out.movementMultiplier==0,
        "Shooter windup did not precede throw");
    for (int i=0;i<10 && shooter.phase==Phase::Windup;++i) out=Tick(Kind::Shooter,shooter,cfg,Seen(12.f),.1f);
    Require(out.throwHead && out.callReinforcements && out.steerAway && out.suppressBaseAttack,
        "Shooter throw/alarm/flee");
    auto headless=Seen(12.f);
    headless.headIntact=false;
    Reach(Kind::Shooter,shooter,cfg,headless,Phase::Regen);
    auto interruptedShooter=shooter;
    headless.wasHit=true;
    out=Tick(Kind::Shooter,interruptedShooter,cfg,headless,.1f);
    Require(interruptedShooter.phase==Phase::Flee && !out.regenerateHead,"hit did not interrupt stationary regen");
    headless.wasHit=false;
    int alarm=0, regrowth=0;
    for (int i=0;i<160;++i) {
        const auto action=Tick(Kind::Shooter,shooter,cfg,headless,.1f);
        alarm+=static_cast<int>(action.callReinforcements);
        regrowth+=static_cast<int>(action.regenerateHead);
        if (action.regenerateHead) headless.headIntact=true;
    }
    Require(alarm==0 && regrowth==1 && shooter.phase==Phase::Ready && shooter.cooldown>0,
        "Shooter regenerated exactly once with cooldown");

    const auto fastTarget=Seen(4.f);
    State fast;
    Reach(Kind::Fast,fast,cfg,fastTarget,Phase::Airborne);
    auto contact=fastTarget;
    contact.closeEnoughToHit=true;
    out=Tick(Kind::Fast,fast,cfg,contact,.1f);
    Require(out.pounceHit && out.grabStarted && out.holdingPlayer,"Fast did not acquire player");

    auto escaped=fast;
    contact.escapeRequested=true;
    out=Tick(Kind::Fast,escaped,cfg,contact,.1f);
    Require(out.grabEnded && !out.applyFluid && !out.holdingPlayer,"escape failed to release player");
    contact.escapeRequested=false;

    auto broken=fast;
    auto destroyedFluid=contact;
    destroyedFluid.fluidIntact=false;
    out=Tick(Kind::Fast,broken,cfg,destroyedFluid,.1f);
    Require(out.grabEnded && !out.applyFluid,"missing fluid organ still exploded");

    int bursts=0;
    for (int i=0;i<110;++i) {
        out=Tick(Kind::Fast,fast,cfg,contact,.1f);
        if (out.applyFluid) {
            ++bursts;
            Require(out.selfDestruct && out.grabEnded,"Fast fluid timeout did not self-destruct and release");
        }
    }
    Require(bursts==1 && fast.phase==Phase::Crumble,"fluid event repeated or absent");
    State blockedFast;
    Reach(Kind::Fast,blockedFast,cfg,fastTarget,Phase::Airborne);
    contact.chargeBlocked=true;
    out=Tick(Kind::Fast,blockedFast,cfg,contact,.1f);
    Require(!out.grabStarted && !out.pounceHit && blockedFast.phase==Phase::Recover,"Fast grabbed through wall");
    contact.chargeBlocked=false;

    State crippledFast;
    contact.legsIntact=false;
    out=Tick(Kind::Fast,crippledFast,cfg,contact,.1f);
    Require(crippledFast.phase==Phase::Ready && !out.pounce,"legless Fast started pounce");

    State invalidDt;
    Tick(Kind::Fast,invalidDt,cfg,fastTarget,std::numeric_limits<float>::quiet_NaN());
    Require(std::isfinite(invalidDt.remaining),"non-finite delta corrupted state");

    std::cout<<"PASS: Tank guard/charge/blind collapse, Shooter throw/alarm/regrowth, Fast pounce/grab/escape/fluid and wall rejection.\n";
}

