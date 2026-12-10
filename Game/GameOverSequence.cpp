#include "GameOverSequence.h"
#include <cstdint>
#include "FirstPersonCamera.h"
#include <array>
#include <numbers>

namespace {
constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kCameraNearPlane = .05f;
constexpr float kMinPhaseSeconds = .01f;
constexpr float kMinWanderRadius = .5f;
constexpr float kMaxDisappearDelaySeconds = 10.0f;
constexpr float kMaxDisappearNoiseSeconds = 2.0f;
constexpr float kMinPostDisappearHoldSeconds = .15f;
constexpr float kMaxVignetteStrength = .85f;
constexpr float kMaxBlurPixels = 3.0f;
constexpr float kMaxChromaticPixels = 2.0f;
constexpr float kMaxMosaicChangeRate = 120.0f;
constexpr float kStaggerDoubleExposure = .35f;
constexpr float kCollapseDoubleExposureIncrease = .65f;
constexpr float kBodyClearanceAboveEyes = .18f;
constexpr float kWanderTargetDrop = 10000.0f;
constexpr float kWanderHeadingResponse = 4.0f;
constexpr float kMaxUpdateSeconds = 30.0f;
constexpr float kMaxIntegrationStepSeconds = 1.0f / 60;
constexpr float kPhaseEndToleranceSeconds = 1e-6f;
const GameOverSequence::Settings kDefaultSettings{};

using Phase = GameOverSequence::State;
using Settings = GameOverSequence::Settings;
constexpr std::array kPhaseDurations{
    &Settings::staggerSeconds, &Settings::collapseSeconds, &Settings::floorHoldSeconds,
    &Settings::closeSeconds, &Settings::corpseSeconds, &Settings::openSeconds,
    &Settings::awakeSeconds, &Settings::riseSeconds, &Settings::possessSeconds,
};
static_assert(kPhaseDurations.size() == static_cast<size_t>(Phase::Wander) - static_cast<size_t>(Phase::Death));
yanEngine::Vector3 Mix(const yanEngine::Vector3& a,const yanEngine::Vector3& b,float t) { return a+(b-a)*t; }
yanEngine::Vector3 RollView(const yanEngine::Vector3& view,float roll,const yanEngine::Vector3& previous) {
    // Engine Euler order is X*Y*Z: adding Z would roll around world Z and
    // steer the view differently at each heading. Roll around local forward.
    const auto m=yanEngine::Matrix4x4::Multiply(yanEngine::Matrix4x4::RotateZ(roll),yanEngine::Matrix4x4::RotateXYZ(view.x,view.y,view.z));
    const float y=std::asin(std::clamp(-m.m[0][2],-1.0f,1.0f));
    yanEngine::Vector3 a{0,y,std::atan2(-m.m[1][0],m.m[1][1])};
    if (std::abs(std::cos(y))>1e-5f) {
        a.x=std::atan2(m.m[1][2],m.m[2][2]); a.z=std::atan2(m.m[0][1],m.m[0][0]);
    }
    yanEngine::Vector3 b{a.x+kPi,kPi-a.y,a.z+kPi};
    const auto unwrap=[&](const yanEngine::Vector3& r) {
        return previous+yanEngine::Vector3{std::remainder(r.x-previous.x,2*kPi),
            std::remainder(r.y-previous.y,2*kPi),std::remainder(r.z-previous.z,2*kPi)};
    };
    a=unwrap(a); b=unwrap(b);
    return StageLength(a-previous)<=StageLength(b-previous) ? a : b;
}
}

void GameOverSequence::Reset() {
    body_.reset(); state_=State::Inactive; death_={}; ai_={}; floorMotion_={};
    elapsed_=wanderTime_=0; phaseTime_=0; position_={}; bodyVisible_=false;
    enemiesHidden_=false;
}

void GameOverSequence::Begin(yanEngine::Object3dCommon* common,yanEngine::DirectXCommon* dx,yanEngine::Camera* camera,
    const EnemyDefinition* normal,const PlayerVisualSettings& visual,const DeathContext& death) {
    if (Active()) return;
    Reset(); death_=death; visual_=visual; position_=death.player.translate;
    // Keep the last rendered viewing direction, including ADS/pitch and wrapped yaw.
    heading_=death.camera.rotation.y;
    cameraPosition_=death.camera.position; cameraRotation_=death.camera.rotation;
    body_=std::make_unique<StartPlayerVisual>();
    body_->Initialize(common,dx,camera,normal,death.eyeHeight);
    // Native Normal forward is -X. A local Z tilt falls along its forward axis.
    auto pose=settings.pose;
    if (pose==DeathPose::FromImpact) {
        const yanEngine::Vector3 forward{std::sin(heading_),0,std::cos(heading_)};
        pose=StageDot(death.impactDirection,forward)>0 ? DeathPose::Prone : DeathPose::Supine;
    }
    switch (pose) {
    case DeathPose::Prone: fallRotation_={0,0,kPi*.5f}; break;
    case DeathPose::LeftSide: fallRotation_={kPi*.5f,0,0}; break;
    case DeathPose::RightSide: fallRotation_={-kPi*.5f,0,0}; break;
    default: fallRotation_={0,0,-kPi*.5f}; break;
    }
    rollSign_=pose==DeathPose::LeftSide || pose==DeathPose::Prone ? -1.0f : 1.0f;
    ai_={};
    if (normal) ai_.settings.senses=normal->senses;
    ai_.settings.moveSpeed=std::max(0.0f,settings.wanderSpeed);
    ai_.settings.senses.wanderSpeedMultiplier=1;
    ai_.settings.senses.wanderRadius=std::max(kMinWanderRadius,settings.wanderRadius);
    // This actor has no combat target. Retain EnemyAI's normal Wander/path logic.
    ai_.settings.senses.viewDistance=0;
    ai_.hasLastSeen=true; ai_.lastSeen=position_; ai_.BeginWander(position_);
    state_=State::Death;
    camera->SetNearZ(kCameraNearPlane);
}

float GameOverSequence::Duration() const { return Duration(state_); }

float GameOverSequence::EnemyDisappearDelay() const {
    return std::isfinite(settings.enemyDisappearDelaySeconds) ? std::clamp(settings.enemyDisappearDelaySeconds,0.0f,kMaxDisappearDelaySeconds) : kDefaultSettings.enemyDisappearDelaySeconds;
}

float GameOverSequence::EnemyDisappearNoiseDuration() const {
    return std::isfinite(settings.enemyDisappearNoiseSeconds) ? std::clamp(settings.enemyDisappearNoiseSeconds,kMinPhaseSeconds,kMaxDisappearNoiseSeconds) : kDefaultSettings.enemyDisappearNoiseSeconds;
}

float GameOverSequence::Duration(State state) const {
    if (state < State::Death || state >= State::Wander) return std::numeric_limits<float>::infinity();

    const auto index = static_cast<size_t>(state) - static_cast<size_t>(State::Death);
    float seconds = settings.*kPhaseDurations[index];
    if (state == State::Awake) {
        // Retiming the anomaly must leave time to observe it before Rising.
        const float noiseSeconds = EnemyDisappearNoiseDuration();
        seconds = std::max(std::isfinite(seconds) ? seconds : kDefaultSettings.awakeSeconds,
            EnemyDisappearDelay() + noiseSeconds + std::max(kMinPostDisappearHoldSeconds, noiseSeconds * .5f));
    }
    return std::isfinite(seconds) ? std::max(kMinPhaseSeconds, seconds) : kMinPhaseSeconds;
}

float GameOverSequence::MenuDelay() const {
    float time = 0;
    for (int32_t phase = static_cast<int>(State::Death); phase < static_cast<int>(State::Wander); ++phase) {
        time += Duration(static_cast<State>(phase));
    }
    return time;
}

double GameOverSequence::ElapsedSince(State firstPhase) const {
    double seconds = phaseTime_;
    for (int32_t phase = static_cast<int>(firstPhase); phase < static_cast<int>(state_); ++phase) {
        seconds += Duration(static_cast<State>(phase));
    }
    return seconds;
}

GameOverSequence::VisionState GameOverSequence::Vision() const {
    // Keep the entire fall and the following floor hold fully visible.
    if (state_==State::Closing) {
        const float t=std::clamp(static_cast<float>(phaseTime_/Duration()),0.0f,1.0f);
        const float closed=1-std::pow(1-t,std::clamp(settings.closeCurve,1.0f,4.0f));
        return {closed,1-closed}; // Ease-out: eyelids slow as consciousness fades.
    }
    if (state_==State::Corpse) return {1,0};
    if (state_!=State::Opening) return {};
    const float opening=Ease(static_cast<float>(phaseTime_/Duration()),settings.openCurve);
    return {1-opening,opening}; // A single irreversible awakening, without a human blink.
}

float GameOverSequence::RisePauseStart() const {
    return std::clamp(settings.risePauseStartSeconds/Duration(State::Rising),.02f,.95f);
}

yanEngine::DeathPostEffectParameters GameOverSequence::PostEffect() const {
    const auto& s=settings.post;
    yanEngine::DeathPostEffectParameters result;
    // Black eyelids already cover Corpse; skip scene processing entirely there.
    if (!s.enabled || !Active() || state_==State::Corpse || state_==State::Wander) return result;
    const float t=std::clamp(static_cast<float>(phaseTime_/Duration()),0.0f,1.0f);
    const auto blend=[](float a,float b,float p) { return a+(b-a)*p; };
    const auto ramp=[&](float p,float start) { start=std::clamp(start,0.0f,.95f); return Ease((p-start)/(1-start),s.curve); };
    const auto pulse=[](float time,float delay,float seconds) {
        if (!std::isfinite(seconds) || seconds<=0) return 0.0f;
        const float p=(time-std::max(0.0f,delay))/seconds;
        if (p<=0 || p>=1) return 0.0f;
        const float v=std::sin(kPi*p); return v*v;
    };
    // Keep the death tint underneath the opaque eyelids until full closure.
    // Opening starts with the existing black vignette; never revive the red.
    const float red=state_<=State::Closing ? 1.0f : 0.0f;
    if (state_==State::Death) {
        const float fadeSeconds=std::clamp(s.staggerVignetteFadeSeconds,kMinPhaseSeconds,Duration(State::Death));
        result.vignette=s.staggerVignette*Ease(static_cast<float>(phaseTime_)/fadeSeconds,s.curve);
        const float available=std::max(0.0f,Duration(State::Death)-std::max(0.0f,s.staggerPulseDelay));
        result.chromaticPixels=s.staggerChromaticPixels*pulse(static_cast<float>(phaseTime_),s.staggerPulseDelay,std::min(s.staggerPulseSeconds,available));
    } else if (state_==State::Collapse) {
        const float fall=CollapseProgress(), p=Ease(fall,s.curve);
        result.vignette=blend(s.staggerVignette,s.collapseVignette,p);
        result.desaturation=s.collapseDesaturation*ramp(fall,s.desaturationStart);
        result.blurPixels=s.collapseBlurPixels*ramp(fall,s.blurStart);
    } else if (state_==State::FloorHold || state_==State::Closing) {
        const float p=state_==State::Closing ? Ease(t,s.curve) : 0;
        result.vignette=blend(s.collapseVignette,s.closingVignette,p);
        result.desaturation=blend(s.collapseDesaturation,s.closingDesaturation,p);
        result.blurPixels=blend(s.collapseBlurPixels,s.closingBlurPixels,p);
    } else {
        const float p=state_==State::Opening ? Ease(t,s.curve) : 1;
        result.vignette=blend(s.closingVignette,s.openingVignette,p);
        result.desaturation=blend(s.closingDesaturation,s.openingDesaturation,p);
        result.blurPixels=blend(s.closingBlurPixels,s.openingBlurPixels,p);
        float remaining=1;
        if (state_==State::Rising) remaining=1-ramp(t,s.recoveryStart)*std::clamp(s.riseRecovery,0.0f,1.0f);
        if (state_==State::Possess) remaining=(1-std::clamp(s.riseRecovery,0.0f,1.0f))*(1-Ease(t,s.curve));
        result.vignette*=remaining; result.desaturation*=remaining; result.blurPixels*=remaining;
    }
    const float impact=pulse(LandingTime(),s.landingPulseDelay,s.landingPulseSeconds);
    result.chromaticPixels+=s.landingChromaticPixels*impact;
    result.blurPixels+=s.landingBlurPixels*impact;
    result.vignetteColor={s.red.x*red,s.red.y*red,s.red.z*red,1};
    result.vignette=s.vignetteEnabled ? std::clamp(result.vignette,0.0f,kMaxVignetteStrength) : 0;
    result.desaturation=s.desaturationEnabled ? std::clamp(result.desaturation,0.0f,1.0f) : 0;
    result.blurPixels=s.blurEnabled ? std::clamp(result.blurPixels,0.0f,kMaxBlurPixels) : 0;
    result.chromaticPixels=s.chromaticEnabled ? std::clamp(result.chromaticPixels,0.0f,kMaxChromaticPixels) : 0;
    result.edgeInner=std::clamp(s.edgeInner,0.0f,.95f);
    result.edgeOuter=std::clamp(s.edgeOuter,result.edgeInner+.05f,1.5f);
    float doubleExposure=0;
    if (state_==State::Death) doubleExposure=kStaggerDoubleExposure*Smooth(t);
    else if (state_==State::Collapse) doubleExposure=kStaggerDoubleExposure+kCollapseDoubleExposureIncrease*CollapseProgress();
    else if (state_==State::FloorHold || state_==State::Closing) {
        const float recovery=Duration(State::FloorHold)+Duration(State::Closing);
        doubleExposure=1-Smooth(LandingTime()/recovery);
    }
    const double viewTime = ElapsedSince(State::Death);
    yanEngine::ApplyViewPostEffects(result,yanEngine::EvaluateViewPostEffects(s.doubleVision,doubleExposure,s.impactBlur,
        state_<=State::Closing ? LandingTime() : -1,viewTime));
    if (s.mosaicEnabled && state_>=State::Opening) {
        // The strength envelope retains its existing opening/decay settings.
        const double awakeTime = ElapsedSince(State::Opening);
        const auto finite=[](float value,float fallback) { return std::isfinite(value) ? value : fallback; };
        const float risingAt=Duration(State::Opening)+Duration(State::Awake);
        const float start=std::clamp(finite(s.mosaicStartSeconds,kDefaultSettings.post.mosaicStartSeconds),0.0f,Duration(State::Opening)-.01f);
        const float peak=std::clamp(finite(s.mosaicPeakSeconds,kDefaultSettings.post.mosaicPeakSeconds),start+.01f,risingAt);
        // Even an excessively long configured fade finishes before Wander.
        const float decay=std::clamp(finite(s.mosaicDecaySeconds,kDefaultSettings.post.mosaicDecaySeconds),.01f,Duration(State::Rising)+Duration(State::Possess));
        const float time=static_cast<float>(awakeTime);
        result.mosaicStrength=std::clamp(finite(s.mosaicStrength,0),0.0f,1.0f)
            *Smooth((time-start)/(peak-start))*(1-Smooth((time-risingAt)/decay));
        // A smooth, luminance-preserving strength pulse; no white/black flash or new pass.
        // Its endpoint is the same boundary that latches the enemy draw gate below.
        if (state_==State::Awake && !enemiesHidden_)
            result.mosaicStrength=std::clamp(result.mosaicStrength+
                std::clamp(finite(s.enemyDisappearNoiseBoost,0),0.0f,1.0f)*
                pulse(static_cast<float>(phaseTime_),EnemyDisappearDelay(),EnemyDisappearNoiseDuration()),0.0f,1.0f);
        // Cover the actual cut, including frames immediately before/after it.
        // Short smooth edges surround a fully opaque plateau; its total width
        // is the configured noise duration and its center is the disappearance.
        if (state_==State::Awake) {
            const float cover=(static_cast<float>(phaseTime_)-EnemyDisappearDelay()-EnemyDisappearNoiseDuration())/EnemyDisappearNoiseDuration()+.5f;
            result.mosaicOcclusion=std::clamp(finite(s.enemyDisappearNoiseOcclusion,0),0.0f,1.0f)
                *Smooth(cover*6)*(1-Smooth((cover-5.0f/6)*6));
        }
        result.mosaicCellSize=std::clamp(finite(s.mosaicCellSize,kDefaultSettings.post.mosaicCellSize),.001f,.05f);
        result.mosaicColorStrength=std::clamp(finite(s.mosaicColorStrength,0),0.0f,1.0f);
        result.mosaicDensity=std::clamp(finite(s.mosaicDensity,1),0.0f,1.0f);
        result.mosaicChangeRate=std::clamp(finite(s.mosaicChangeRate,0),0.0f,kMaxMosaicChangeRate);
        // Analytically integrate the rate envelope, rather than multiplying
        // elapsed time by a falling rate (which could run epochs backwards).
        // Integral of smoothstep(x) on [0,1] is x^3 - x^4/2. No per-frame
        // accumulator: identical presentation time gives identical GPU seeds.
        const double riseDuration=Duration(State::Rising), possessDuration=Duration(State::Possess);
        const double riseTime=std::clamp(awakeTime-risingAt,0.0,riseDuration);
        const double possessTime=std::clamp(awakeTime-risingAt-riseDuration,0.0,possessDuration);
        const double rateScale=std::clamp(finite(s.mosaicRiseEndRateScale,kDefaultSettings.post.mosaicRiseEndRateScale),0.0f,1.0f);
        const auto integratedSmooth=[](double x) { return x*x*x*(1-x*.5); };
        result.mosaicTime=static_cast<float>(std::min(awakeTime,static_cast<double>(risingAt))
            +riseTime-(1-rateScale)*riseDuration*integratedSmooth(riseTime/riseDuration)
            +rateScale*(possessTime-possessDuration*integratedSmooth(possessTime/possessDuration)));
    }
    return result;
}
float GameOverSequence::RisePauseEnd() const {
    return std::clamp(RisePauseStart()+std::max(0.0f,settings.risePauseSeconds)/Duration(State::Rising),RisePauseStart(),.98f);
}
float GameOverSequence::RiseHeadEnd() const {
    // Leave a nonzero interpolation interval even when pause timing is moved
    // before the configured head motion ends and the two heights differ.
    return std::clamp(settings.riseHeadEnd,.01f,RisePauseStart()-.001f);
}

float GameOverSequence::CollapseProgress() const {
    const float t=std::clamp(static_cast<float>(phaseTime_/Duration(State::Collapse)),0.0f,1.0f);
    const float curve=std::clamp(settings.collapseCurve,2.0f,5.0f);
    // Zero velocity at both ends; accelerate until late in the fall, then brake.
    return std::pow(t,curve)*(curve+1-curve*t);
}

float GameOverSequence::LandingTime() const {
    if (state_<State::FloorHold) return -1;
    return static_cast<float>(ElapsedSince(State::FloorHold));
}

float GameOverSequence::RiseProgress() const {
    const float t=std::clamp(static_cast<float>(phaseTime_/Duration()),0.0f,1.0f);
    const float head=RiseHeadEnd(),pause=RisePauseStart(),resume=RisePauseEnd();
    const float lift=std::clamp(settings.riseHeadLift,0.0f,.2f);
    const float height=std::clamp(settings.risePauseHeight,lift,.9f);
    if (t<head) return lift*Ease(t/head,settings.riseCurve);
    if (t<pause) return lift+(height-lift)*Ease((t-head)/(pause-head),settings.riseCurve);
    if (t<resume) return height;
    return height+(1-height)*Ease((t-resume)/(1-resume),settings.riseCurve);
}

void GameOverSequence::Advance() {
    phaseTime_=0;
    state_=static_cast<State>(static_cast<int>(state_)+1);
    if (state_==State::Wander) { ai_.BeginWander(position_); ai_.wanderWait=0; }
}

void GameOverSequence::Step(float dt,const StageWorld& world) {
    if (state_!=State::Wander) {
        // Reuse the player's swept floor/gravity solver for airborne deaths.
        position_=world.MovePlayer(position_,position_,dt,floorMotion_,settings.collisionRadius,death_.eyeHeight+kBodyClearanceAboveEyes);
    }
    if (state_==State::Wander) {
        wanderTime_+=dt;
        auto rotation=yanEngine::Vector3{0,heading_+kPi*.5f,0};
        const auto before=position_;
        ai_.Update(position_,rotation,position_+yanEngine::Vector3{0,-kWanderTargetDrop,0},dt,false,&world,
            settings.collisionRadius,death_.eyeHeight+kBodyClearanceAboveEyes,death_.eyeHeight);
        position_=world.Move(before,position_,settings.collisionRadius,death_.eyeHeight+kBodyClearanceAboveEyes);
        const float target=rotation.y-kPi*.5f;
        heading_+=std::remainder(target-heading_,2*kPi)*(1-std::exp(-dt*kWanderHeadingResponse));
    }
}

void GameOverSequence::Update(float dt,const StageWorld& world,yanEngine::Camera& camera) {
    if (!Active()) return;
    dt=std::isfinite(dt) ? std::max(0.0f,dt) : 0;
    // Fixed maximum integration step; phase boundaries consume leftover time.
    // Bound pathological loading deltas without discarding normal frame time.
    float remaining=std::min(dt,kMaxUpdateSeconds);
    while (remaining>0) {
        const float step=std::min({remaining,kMaxIntegrationStepSeconds,static_cast<float>(Duration()-phaseTime_)});
        Step(step,world); elapsed_+=step; phaseTime_+=step; remaining=std::max(0.0f,remaining-step);
        // Latch once, independent of enemy count, visibility, post toggles or frame rate.
        if (state_==State::Awake && phaseTime_>=static_cast<double>(EnemyDisappearDelay())+EnemyDisappearNoiseDuration())
            enemiesHidden_=true;
        if (phaseTime_>=Duration()-kPhaseEndToleranceSeconds && state_!=State::Wander) Advance();
        // Sweep along the entire fall/rise path, also when one frame spans phases.
        UpdateCamera(world);
    }
    if (dt==0) UpdateCamera(world);
    Present(world,camera);
}

void GameOverSequence::UpdateCamera(const StageWorld& world) {
    const float p=Smooth(static_cast<float>(phaseTime_/Duration()));
    const yanEngine::Vector3 forward{std::sin(death_.camera.rotation.y),0,std::cos(death_.camera.rotation.y)};
    const yanEngine::Vector3 right{forward.z,0,-forward.x};
    const auto startEye=position_+(death_.camera.position-death_.player.translate);
    const auto loweredEye=startEye+yanEngine::Vector3{0,-std::max(0.0f,settings.staggerDip),0};
    const float radius=std::max(.1f,settings.cameraRadius);
    const auto floorEye=position_+right*(settings.fallDistance*rollSign_)+
        yanEngine::Vector3{0,std::max(radius+.04f,settings.floorEyeHeight),0};
    const auto eye=position_+yanEngine::Vector3{0,death_.eyeHeight,0};
    auto deathRotation=death_.camera.rotation, floorRotation=death_.camera.rotation;
    // Do not cross the vertical pole and reverse the horizontal view when the
    // player dies while looking almost straight up/down.
    deathRotation.x=std::clamp(deathRotation.x+settings.staggerPitch,-1.553343f,1.553343f);
    floorRotation.x=std::clamp(floorRotation.x+.26f,-1.553343f,1.553343f);
    const yanEngine::Vector3 risenRotation{death_.camera.rotation.x*.35f,death_.camera.rotation.y,0};
    yanEngine::Vector3 wanted{},view{}; float roll=0;
    if (state_==State::Death) {
        // A brief upright brace. The pulse vanishes at both boundaries, so the
        // fall starts from the same slightly lowered eye and viewing direction.
        wanted=Mix(startEye,loweredEye,p);
        view=Mix(death_.camera.rotation,deathRotation,p);
        const float t=static_cast<float>(phaseTime_/Duration());
        const float pulse=std::pow(std::sin(kPi*t),2.0f);
        const float wave=2*kPi*std::max(0.0f,settings.staggerShakeHz)*static_cast<float>(phaseTime_);
        view.x+=std::sin(wave)*settings.staggerShake*.5f*pulse;
        roll=std::sin(wave+kPi*.25f)*settings.staggerShake*pulse;
    } else if (state_==State::Collapse) {
        const float fall=CollapseProgress();
        wanted=Mix(loweredEye,floorEye,fall);
        view=Mix(deathRotation,floorRotation,fall);
        roll=settings.fallenRoll*fall*rollSign_;
    } else if (state_==State::FloorHold || state_==State::Closing || state_==State::Corpse || state_==State::Opening || state_==State::Awake || state_==State::Rising) {
        const float rise=state_==State::Rising ? RiseProgress() : 0;
        wanted=Mix(floorEye,eye,rise);
        view=Mix(floorRotation,risenRotation,rise); roll=settings.fallenRoll*rollSign_*(1-rise);
        if (state_==State::Rising) {
            const float head=RiseHeadEnd();
            const float t=static_cast<float>(phaseTime_/Duration());
            const float motion=t<head ? std::sin(kPi*Smooth(t/head)) : 0;
            view.x=std::clamp(view.x+settings.riseHeadPitch*motion,-1.553343f,1.553343f);
            roll+=settings.riseHeadRoll*motion*rollSign_;
        }
    } else {
        wanted=eye;
        view=state_==State::Possess ? Mix(risenRotation,{0,heading_,0},p) : yanEngine::Vector3{0,heading_,0};
        const float settling=state_==State::Possess ? p : std::exp(-wanderTime_/std::max(.01f,settings.settleSeconds));
        view+=yanEngine::Vector3{std::sin(elapsed_*7)*settings.shake*settling,
            std::sin(elapsed_*3.7f)*settings.shake*.5f*settling,0};
        roll=std::sin(elapsed_*5)*settings.shake*settling;
    }
    // Contact shake uses one clock across floor hold/closing/etc. Shortening
    // floorHoldSeconds never truncates the pulse or snaps the camera at Closing.
    const float contact=LandingTime();
    if (std::isfinite(settings.landingSeconds) && settings.landingSeconds>0 && contact>=0 && contact<settings.landingSeconds) {
        const float t=contact/settings.landingSeconds;
        const float envelope=std::pow(std::sin(kPi*t),2.0f)*(1-t);
        const float wave=2*kPi*std::max(0.0f,settings.landingShakeHz)*contact;
        wanted.y+=std::max(0.0f,settings.landingLift)*envelope;
        view.x+=std::sin(wave)*settings.landingShake*envelope;
        roll+=std::cos(wave)*settings.landingShake*.65f*envelope*rollSign_;
    }
    view.x=std::clamp(view.x,-1.553343f,1.553343f);
    cameraRotation_=RollView(view,roll,cameraRotation_);
    cameraPosition_=firstPersonCamera::Move(world,cameraPosition_,wanted,radius);
}

void GameOverSequence::Present(const StageWorld&,yanEngine::Camera& camera) {
    camera.SetTranslate(cameraPosition_); camera.SetRotate(cameraRotation_);
    camera.SetFovY(death_.camera.fov+(kPi/3-death_.camera.fov)*Smooth(elapsed_/Duration(State::Death)));
    camera.Update();
    const float rise=state_==State::Rising ? RiseProgress() : 0;
    const float tilt=state_==State::Collapse ? CollapseProgress() : state_==State::FloorHold || state_==State::Closing || state_==State::Corpse || state_==State::Opening || state_==State::Awake ? 1 : state_==State::Rising ? 1-rise : 0;
    const float whiten=state_==State::Rising ? rise : state_==State::Possess || state_==State::Wander ? 1 : 0;
    body_->UpdatePose(position_,{fallRotation_.x*tilt,visual_.WorldYaw(heading_),fallRotation_.z*tilt},
        {.22f+.78f*whiten,.28f+.72f*whiten,.36f+.64f*whiten,1});
    // The same reanimation actor/AI exists throughout, but its full body is never
    // rendered into its own eyes. No distance-dependent model pop or head clipping.
    bodyVisible_=false;
}

void GameOverSequence::Draw() { if (body_ && bodyVisible_) body_->Draw(); }
