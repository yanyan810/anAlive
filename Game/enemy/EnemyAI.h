#pragma once
#include <cstdint>
#include "EnemyParts.h"
#include "EnemyMeleeMotion.h"
#include "EnemySenses.h"
#include "EnemyNavigation.h"
#include "EnemyObservationMemory.h"

enum class EnemyState { Idle, Chase, Investigate, Search, Wander, Attack, Dead };
inline const char* EnemyStateName(EnemyState state) {
    static constexpr std::array kStateNames{"Idle", "Chase", "Investigate", "Search", "Wander", "Attack", "Dead"};
    static_assert(kStateNames.size() == static_cast<size_t>(EnemyState::Dead) + 1);
    const auto index = static_cast<size_t>(state);
    return index < kStateNames.size() ? kStateNames[index] : kStateNames.back();
}
inline bool EnemyPartsDead(const EnemyParts& parts) {
    if (parts.deathProcessed) return true;
    for (const auto& group:parts.hpGroups) if (group.deathOnZero && group.hp<=0) return true;
    for (const auto& part : parts)
        if (part.deathOnZero && part.usesLocalHp && part.hp<=0) return true;
    return false;
}
// Symmetric correction per enemy; radius sum defines minimum XZ separation.
inline yanEngine::Vector3 EnemySeparationOffset(const yanEngine::Vector3& a,float radiusA,const yanEngine::Vector3& b,float radiusB,float dt) {
    const yanEngine::Vector3 delta{a.x-b.x,0,a.z-b.z};
    const float minimum=radiusA+radiusB;
    if (std::abs(delta.x)>=minimum || std::abs(delta.z)>=minimum || !std::isfinite(dt) || dt<=0) return {};
    const float distance=std::hypot(delta.x,delta.z);
    if (distance>=minimum) return {};
    constexpr float kCoincidentDistance = 1e-5f;
    constexpr float kMaxSeparationSpeed = .6f;
    const auto direction=distance>kCoincidentDistance ? delta*(1/distance) : yanEngine::Vector3{1,0,0};
    return direction*std::min((minimum-distance)*.5f,dt*kMaxSeparationSpeed);
}
struct EnemyAISettings {
    float detectionRange = 20;
    float attackRange = 1.5f;
    float moveSpeed = 2.5f;
    float attackDamage = 10;
    float attackInterval = 1;
    bool ranged = false;
    float minRange = 7, maxRange = 16;
    EnemySenses senses{};
    float preferredRange = 12;
    bool telegraphMelee=false; // Enabled by ordinary game enemies, not scripted special attacks.
};
struct EnemyAI {
    EnemyState state = EnemyState::Idle;
    EnemyAISettings settings{};
    float distance = 0;
    float cooldown = 0;
    uint32_t attacksThisUpdate = 0;
    EnemyMeleeMotion melee{};
    bool pursuitOrdered=false; // Latched by recognition or an alert; cleared only on AI reset/respawn.
    bool rangedRetreating=false;
    bool hasHeardSound=false, investigatingSound=false;
    yanEngine::Vector3 lastHeard{};
    float HearingRange(float capability=1) const {
        return settings.senses.hearingRange*settings.senses.hearingSensitivity*capability;
    }
    const yanEngine::Vector3& InvestigationTarget() const { return investigatingSound ? lastHeard : lastSeen; }
    bool HearSound(const yanEngine::Vector3& position,const yanEngine::Vector3& source,float capability=1) {
        const float range=HearingRange(capability);
        const float soundDistance=StageLength(source-position);
        if (paused || state==EnemyState::Dead || !std::isfinite(range) || range<=0 ||
            !std::isfinite(soundDistance) || soundDistance>range) return false;
        // A burst from the same spot must not reset an investigation/search or its route budget.
        if (!pursuitOrdered && investigatingSound && hasHeardSound &&
            StageLength(source-lastHeard)<=settings.senses.arrivalDistance) return true;
        hasHeardSound=true;
        lastHeard=source;
        if (pursuitOrdered) return true; // Never downgrade established visual/ally pursuit.
        investigatingSound=true;
        state=EnemyState::Investigate;
        moveTarget=source;
        navigation.CancelPlan();
        navigation={};
        lostTime=0;
        lastSeenReached=false;
        investigateUnreachable=false;
        investigateBlockedTime=0;
        investigateFailure=EnemyPathState::None;
        investigateFailureReason=EnemyPathFailure::None;
        return true;
    }
    bool paused=false, hasLastSeen=false, inFov=false, occluded=false, visible=false;
    float detection=0, lostTime=0, wanderWait=0;
    float searchElapsed=0, searchRetry=0, investigateBlockedTime=0, currentSpeed=0;
    bool lastSeenReached=false, investigateUnreachable=false, searchFinishing=false;
    EnemyPathState investigateFailure=EnemyPathState::None;
    EnemyPathFailure investigateFailureReason=EnemyPathFailure::None, searchFailure=EnemyPathFailure::None;
    uint32_t searchCandidatesRejected=0;
    uint32_t searchPointsVisited=0;
    yanEngine::Vector3 searchCenter{}, wanderCenter{}, rejectedSearchGoal{};
    std::array<yanEngine::Vector3,8> checkedSearchPoints{};
    size_t checkedSearchCount=0;
    size_t searchCandidateOffset=0;
    EnemyObservationMemory memory;
    yanEngine::Vector3 lastSeen{}, moveTarget{}, eye{}, sightTarget{};
    EnemyNavigation navigation;
    uint32_t random=0x9e3779b9u;
    float RandomUnit() { random=random*1664525u+1013904223u; return static_cast<float>(random>>8)/16777216.0f; }
    float SearchRemaining() const { return state==EnemyState::Search ? std::max(0.0f,settings.senses.searchDuration-searchElapsed) : 0; }
    bool CanShareAlert(const yanEngine::Vector3& position,float height,const yanEngine::Vector3& ally,float allyHeight,const StageWorld* world) const {
        if (StageLength(ally-position)>settings.senses.viewDistance) return false;
        const auto origin=position+yanEngine::Vector3{0,height*.85f,0};
        for (float fraction:{.85f,.5f}) {
            const auto target=ally+yanEngine::Vector3{0,allyHeight*fraction,0};
            StageHit hit;
            if (!world || !world->Raycast(origin,target-origin,StageLength(target-origin),hit,0,true)) return true;
        }
        return false;
    }
    void OrderPursuit(const yanEngine::Vector3& target) {
        if (!pursuitOrdered) { navigation={}; state=EnemyState::Chase; }
        investigatingSound=false;
        pursuitOrdered=true; hasLastSeen=true; lastSeen=moveTarget=target; lostTime=0;
        lastSeenReached=false; investigateUnreachable=false; investigateBlockedTime=0;
    }
    void BeginSearch(const yanEngine::Vector3& position,bool unreachable) {
        state=EnemyState::Search; searchElapsed=0; searchRetry=0; searchPointsVisited=0; searchFinishing=false;
        lastSeenReached=!investigatingSound && !unreachable; investigateUnreachable=unreachable;
        searchCenter=unreachable ? position : InvestigationTarget(); moveTarget=searchCenter; navigation={};
        searchFailure=EnemyPathFailure::None; searchCandidatesRejected=0;
        checkedSearchCount=1; checkedSearchPoints[0]=position;
        searchCandidateOffset=0;
    }
    void BeginWander(const yanEngine::Vector3& position) {
        investigatingSound=false;
        wanderCenter=position;
        state=EnemyState::Wander; wanderWait=settings.senses.wanderWaitTime; navigation={};
    }
    bool PickSearchGoal(const yanEngine::Vector3& position,const StageWorld* world,float radius,float height,float moveSpeed) {
        const auto& s=settings.senses;
        // Short successive legs let a zombie inspect several places within four
        // seconds, while the complete search stays inside the configured circle.
        const float leg=std::min(s.searchRadius,std::max(.5f,moveSpeed*s.searchSpeedMultiplier*.75f));
        struct Candidate { yanEngine::Vector3 point{}; float score=0; };
        std::array<Candidate,16> candidates{}; size_t count=0;
        const float priority=!investigatingSound && memory.hasDirection ? std::clamp(s.searchDirectionPriority,0.0f,1.0f) : 0;
        const float yaw=std::atan2(memory.escapeDirection.x,memory.escapeDirection.z);
        constexpr float kSearchCandidateAngles[]={0,.5235988f,-.5235988f,1.0471976f,-1.0471976f,1.5707963f,-1.5707963f,3.14159265f};
        for (int32_t attempt=0;attempt<16;++attempt) {
            const float angle=priority>0 ? yaw+kSearchCandidateAngles[attempt%8] : RandomUnit()*6.28318530718f;
            const float range=leg*(priority>0 ? (attempt<8 ? 1.0f : .6f) : .6f+.4f*RandomUnit());
            const auto candidate=position+yanEngine::Vector3{std::sin(angle)*range,0,std::cos(angle)*range};
            if (DistanceXZ(candidate,searchCenter)>s.searchRadius || DistanceXZ(position,candidate)<.1f) continue;
            if (!EnemyNavigation::Clear(world,candidate,candidate,radius,height)) {
                ++searchCandidatesRejected; rejectedSearchGoal=candidate;
                searchFailure=EnemyNavigation::Supported(world,candidate) ? EnemyPathFailure::GoalOccupied : EnemyPathFailure::MissingFloor;
                continue;
            }
            const auto delta=candidate-position;
            const float alignment=range>0 ? (delta.x*memory.escapeDirection.x+delta.z*memory.escapeDirection.z)/range : 0;
            const auto fromMemory=candidate-lastSeen;
            const float progress=(fromMemory.x*memory.escapeDirection.x+fromMemory.z*memory.escapeDirection.z)/std::max(1.0f,s.searchRadius);
            float score=priority*(4*alignment+progress)+(1-priority)*RandomUnit()*2;
            for (size_t i=0;i<checkedSearchCount;++i) {
                const float visitedDistance=DistanceXZ(candidate,checkedSearchPoints[i]);
                if (visitedDistance<.7f) score-=(1-visitedDistance/.7f)*3;
            }
            candidates[count++]={candidate,score};
        }
        std::sort(candidates.begin(),candidates.begin()+count,[](const Candidate& a,const Candidate& b) { return a.score>b.score; });
        // Bound repeated A* work; try forward and nearby alternatives before stopping.
        const size_t first=count>0 ? searchCandidateOffset%count : 0;
        const size_t attempts=std::min(count,size_t{6});
        for (size_t attempt=0;attempt<attempts;++attempt) {
            const auto candidate=candidates[(first+attempt)%count].point;
            if (navigation.Plan(world,position,candidate,radius,height)) {
                float length=0; auto previous=position;
                for (const auto& point:navigation.path) { length+=StageLength(point-previous); previous=point; }
                if (length<=std::max(leg*5,s.searchRadius*2)) { moveTarget=candidate; searchCandidateOffset=0; return true; }
                navigation.path.clear(); navigation.next=0; navigation.state=EnemyPathState::NoPath;
                navigation.failure=EnemyPathFailure::ExcessiveDetour;
            }
            ++searchCandidatesRejected; rejectedSearchGoal=candidate; searchFailure=navigation.failure;
        }
        // Continue with other directions on the next retry. A low-ranked but
        // reachable fallback must not be starved by the same six failed goals.
        if (count>0) searchCandidateOffset=(first+attempts)%count;
        if (navigation.state==EnemyPathState::None || navigation.state==EnemyPathState::Direct ||
            navigation.state==EnemyPathState::Following || navigation.state==EnemyPathState::Arrived) navigation.state=EnemyPathState::NoPath;
        navigation.failure=searchFailure==EnemyPathFailure::None ? EnemyPathFailure::NoCandidate : searchFailure;
        return false;
    }
    float Update(yanEngine::Vector3& position,yanEngine::Vector3& rotation,const yanEngine::Vector3& target,float dt,bool dead,
        const StageWorld* world=nullptr,float radius=.4f,float height=1.8f,float playerEyeHeight=1.65f,
        int32_t navigationBudget=std::numeric_limits<int32_t>::max(),float speedMultiplier=1.0f);
    static float DistanceXZ(const yanEngine::Vector3& a,const yanEngine::Vector3& b) { return std::hypot(a.x-b.x,a.z-b.z); }
    // Returns pending damage. Scene applies it after shooting, so lethal shots win this frame.
    float Combat(yanEngine::Vector3& position, yanEngine::Vector3& rotation, const yanEngine::Vector3& target, float dt, bool dead,
        float speedMultiplier=1.0f) {
        attacksThisUpdate = 0;
        const float moveSpeed=settings.moveSpeed*speedMultiplier;
        const yanEngine::Vector3 delta{target.x-position.x,0,target.z-position.z};
        distance = std::hypot(delta.x,delta.z);
        if (dead) { state=EnemyState::Dead; return 0; }
        dt = std::isfinite(dt) ? std::max(dt,0.0f) : 0;
        const float attackRange=std::max(settings.attackRange,0.0f);
        float reachTime=0;
        if (distance > 1e-6f) {
            // Boss glTF front +X becomes engine -X during import.
            rotation={0,std::atan2(delta.x,delta.z)+1.57079632679f,0};
        }
        if (settings.ranged) {
            const float minimum=std::max(0.0f,settings.minRange);
            const float maximum=std::max(minimum,settings.maxRange);
            const float retreatRange=std::clamp(settings.preferredRange,minimum,maximum);
            rangedRetreating=distance<minimum || (rangedRetreating && distance<retreatRange);
            if (rangedRetreating || distance>maximum) {
                const float desired=rangedRetreating ? retreatRange : maximum;
                const float remaining=std::abs(distance-desired);
                const float travel=std::min(std::max(moveSpeed,0.0f)*dt,remaining);
                const yanEngine::Vector3 direction=distance>1e-6f ? delta*(1.0f/distance) : yanEngine::Vector3{0,0,1};
                position+=direction*(rangedRetreating ? -travel : travel);
                rangedRetreating=rangedRetreating && travel<remaining;
                distance=std::hypot(target.x-position.x,target.z-position.z);
                state=EnemyState::Chase; cooldown=std::max(0.0f,cooldown-dt); return 0;
            }
            state=EnemyState::Attack;
            cooldown=std::max(0.0f,cooldown-dt);
            if (dt>0 && cooldown<=0 && distance<=attackRange) {
                attacksThisUpdate=1; cooldown=std::max(.05f,settings.attackInterval);
            }
            return 0; // Scene emits a projectile after resolving player shots.
        }
        if (distance > attackRange) {
            const float speed=std::max(moveSpeed,0.0f);
            const float travel=std::min(speed*dt,distance-attackRange);
            position=position+delta*(travel/distance);
            reachTime = speed > 0 ? (distance-attackRange)/speed : std::numeric_limits<float>::infinity();
            distance-=travel;
            if (reachTime > dt) {
                state=EnemyState::Chase; cooldown=std::max(0.0f,cooldown-dt); return 0;
            }
        }
        state=EnemyState::Attack;
        const float interval=std::max(.05f,settings.attackInterval);
        // The first strike needs an in-range tell. Later tells fit *inside*
        // the existing cooldown, so the configured hit-to-hit cadence is unchanged.
        const float lead=settings.telegraphMelee ? EnemyMeleeMotion::Lead(interval) : 0.0f;
        const float first=std::max(reachTime+lead*(1.0f-melee.windup),cooldown);
        if (dt<=0) return 0;
        if (first>dt+1e-6f) {
            if (settings.telegraphMelee) melee.Advance(dt,interval,first-dt,0);
            cooldown=std::max(0.0f,cooldown-dt);
            return 0;
        }
        const float remaining=dt-first;
        const float attacks=1+std::floor((remaining+1e-6f)/interval);
        cooldown=std::max(0.0f,first+attacks*interval-dt);
        attacksThisUpdate = static_cast<uint32_t>(attacks);
        if (settings.telegraphMelee) melee.Advance(dt,interval,cooldown,attacksThisUpdate);
        return attacks*std::max(0.0f,settings.attackDamage);
    }

private:
    struct Frame;
    class Behavior;
    class IdleState;
    class PursuitState;
    class InvestigateState;
    class SearchState;
    class WanderState;
    class DeadState;
    static const Behavior& BehaviorFor(EnemyState phase);
    bool Observe(const Frame& frame,float playerEyeHeight);
};

#include "EnemyAIStates.inl"
