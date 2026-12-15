#pragma once
#include "EnemyParts.h"
#include "EnemyMeleeMotion.h"
#include <cstdint>

enum class EnemyLocomotionPose { Normal, MissingLeftLeg, MissingRightLeg, Crawl };

// Rendering only. Distances are fractions of the bind-pose model height;
// angles are radians. Boss coordinates: up +Y, left +Z, forward -X.
struct EnemyProceduralAnimationSettings {
    bool enabled = true, bridgeGait=false;
    float walkHz = 1.6f, crawlHz = 1.1f;
    float walkBob = .008f, armSwing = .10f, legSwing = .065f;
    float armLowerAngle = 1.25f; // About 72 degrees down from the horizontal T pose.
    float missingLegLean = .075f, missingLegSway = .025f;
    float remainingLegSwing = .09f;
    float crawlGroundClearance = .015f, crawlForwardLean = 1.48f; // Prone, about 85 degrees.
    float crawlBob = .006f, crawlSway = .025f;
    float crawlArmReach = 1.10f, crawlArmStroke = .30f, crawlArmPlant = .22f;
};

class EnemyProceduralAnimation {
public:
    EnemyProceduralAnimationSettings settings{};
    struct RenderTransform { yanEngine::Vector3 rotate{}, translate{}; };
    struct Pose {
        yanEngine::Matrix4x4 root = yanEngine::Matrix4x4::MakeIdentity4x4(); // After model scale, before world placement.
        yanEngine::Matrix4x4 upperBody = yanEngine::Matrix4x4::MakeIdentity4x4();
        float swing = 0;
        float drawBack=0, strike=0;
        EnemyPartType strikingArm=EnemyPartType::None;
        bool enabled = false, guard=false;
        EnemyLocomotionPose mode = EnemyLocomotionPose::Normal;
    };

    void Reset() { phase_ = 0; moving_ = false; breakRemaining_=breakDuration_=breakTilt_=0; }
    void ReactToBreak(EnemyPartType part,float duration,float angle) {
        if (duration<=0 || angle<=0) return;
        breakDuration_=breakRemaining_=duration;
        const bool right=part==EnemyPartType::RightArm || part==EnemyPartType::RightLeg;
        breakTilt_=(right ? -1.0f : 1.0f)*angle;
    }
    bool IsReactingToBreak() const { return breakRemaining_>0; }
    static EnemyPartType AnimationPart(const EnemyPart& part) {
        // Generic Arm/Leg roles can share legacy type tags. Only canonical names
        // identify a left/right limb; arbitrary face parts retain the root motion.
        for (auto type : {EnemyPartType::LeftArm, EnemyPartType::RightArm,
                          EnemyPartType::LeftLeg, EnemyPartType::RightLeg})
            if (part.name == EnemyPartName(type)) return type;
        return EnemyPartType::None;
    }
    static EnemyLocomotionPose Classify(const EnemyParts& parts) {
        bool hasLegs = false, left = false, right = false;
        for (const auto& part : parts) {
            const auto type = AnimationPart(part);
            if (type == EnemyPartType::LeftLeg) { hasLegs = true; left |= !part.Destroyed(); }
            if (type == EnemyPartType::RightLeg) { hasLegs = true; right |= !part.Destroyed(); }
        }
        if (!hasLegs || (left && right)) return EnemyLocomotionPose::Normal;
        if (!left && !right) return EnemyLocomotionPose::Crawl;
        return left ? EnemyLocomotionPose::MissingRightLeg : EnemyLocomotionPose::MissingLeftLeg;
    }
    void Advance(float dt, bool moving, const EnemyParts& parts) {
        if (!std::isfinite(dt) || dt <= 0) return; // Zero-time refresh never advances or clears a pose.
        breakRemaining_=std::max(0.0f,breakRemaining_-dt);
        moving_ = moving;
        if (!moving || !settings.enabled) return;
        const float hz = Classify(parts) == EnemyLocomotionPose::Crawl ? settings.crawlHz : settings.walkHz;
        constexpr double kRadiansPerTurn = 6.283185307179586;
        phase_ = std::fmod(phase_ + static_cast<double>(dt) * std::max(0.0f, hz) * kRadiansPerTurn, kRadiansPerTurn);
    }
    Pose Sample(const EnemyParts& parts, const yanEngine::Vector3& scale, bool alive,
                const EnemyMeleeMotion& melee={}) const {
        Pose pose;
        if (!settings.enabled || !alive || parts.empty()) return pose;
        pose.enabled = true;
        pose.mode = settings.bridgeGait ? EnemyLocomotionPose::Normal : Classify(parts);
        yanEngine::AABB bounds = parts.front().bounds;
        const EnemyPart* body = nullptr;
        const bool attacking=!settings.bridgeGait && (melee.windup>0 || melee.recovery>0);
        const bool leadLeft=melee.recovery>0 ? !melee.nextLeft : melee.nextLeft;
        const auto leadArm=leadLeft ? EnemyPartType::LeftArm : EnemyPartType::RightArm;
        for (const auto& part : parts) {
            bounds.min.y = std::min(bounds.min.y, part.bounds.min.y);
            bounds.max.y = std::max(bounds.max.y, part.bounds.max.y);
            if (!body && part.role == EnemyPartRole::Body) body = &part;
            if (attacking && !part.Destroyed() && pose.strikingArm!=leadArm) {
                const auto type=AnimationPart(part);
                if (type==EnemyPartType::LeftArm || type==EnemyPartType::RightArm) pose.strikingArm=type;
            }
        }
        const float height = std::max(0.0f, bounds.max.y - bounds.min.y) * std::abs(scale.y);
        const yanEngine::Vector3 pivot = body ? yanEngine::Vector3{(body->bounds.min.x + body->bounds.max.x) * .5f,
            body->bounds.min.y, (body->bounds.min.z + body->bounds.max.z) * .5f} : yanEngine::Vector3{};
        const float wave = moving_ ? static_cast<float>(std::sin(phase_)) : 0;
        const float bob = moving_ ? static_cast<float>(std::sin(phase_ * 2)) : 0;
        yanEngine::Vector3 tilt{}, offset{0, height * settings.walkBob * bob, 0};
        pose.swing = wave;
        if (pose.mode == EnemyLocomotionPose::Crawl) {
            tilt.z = settings.crawlForwardLean;
            tilt.y = settings.crawlSway * wave;
        } else if (pose.mode != EnemyLocomotionPose::Normal) {
            const float side = pose.mode == EnemyLocomotionPose::MissingLeftLeg ? 1.0f : -1.0f;
            tilt.x = side * settings.missingLegLean + settings.missingLegSway * wave;
        }
        if (IsReactingToBreak()) {
            const float rate=breakRemaining_/breakDuration_;
            tilt.x+=breakTilt_*rate*rate;
        }
        if (attacking) {
            // Pull back for the first two thirds, then sweep forward. Keep the
            // extended pose for the first few recovery frames, including impact.
            const auto smooth=[](float t) {
                t=std::clamp(t,0.0f,1.0f);
                return t*t*(3.0f-2.0f*t);
            };
            const float swing=smooth((melee.windup-.65f)/.35f);
            pose.drawBack=smooth(melee.windup/.65f)*(1.0f-swing);
            pose.strike=std::max(swing,smooth(melee.recovery*1.25f));
            const bool noArms=pose.strikingArm==EnemyPartType::None;
            const float side=noArms ? 0.f : (pose.strikingArm==EnemyPartType::LeftArm ? 1.f : -1.f);
            const float twist=side*(.32f*pose.drawBack-.28f*pose.strike);
            // A torso lunge remains readable with no arms. Rotate only above
            // the hips, keeping planted legs and the movement cylinder fixed.
            const float lean=(noArms ? .43f : .25f)*pose.strike-.13f*pose.drawBack;
            const auto hip=Scaled(pivot,scale);
            if (pose.mode==EnemyLocomotionPose::Crawl) {
                pose.upperBody=AroundPivot(hip,{twist*.45f,0,-lean*.55f});
                pose.upperBody.m[3][1]+=height*(.085f*pose.strike-.03f*pose.drawBack);
            } else pose.upperBody=AroundPivot(hip,{0,twist,lean});
        }
        pose.root = AroundPivot(Scaled(pivot, scale), tilt);
        if (pose.mode == EnemyLocomotionPose::Crawl) {
            // Fit the visual pose above the enemy's base plane. This is a bind
            // bounds estimate, with no physics queries or IK. Include surviving
            // arms so their strokes don't drive the hands beneath the floor.
            float lowest = std::numeric_limits<float>::max();
            for (const auto& part : parts) {
                if (part.Destroyed()) continue;
                const auto matrix = yanEngine::Matrix4x4::Multiply(LocalFor(pose, part, scale), pose.root);
                for (int32_t corner = 0; corner < 8; ++corner) {
                    const yanEngine::Vector3 point{(corner & 1) ? part.bounds.max.x : part.bounds.min.x,
                        (corner & 2) ? part.bounds.max.y : part.bounds.min.y,
                        (corner & 4) ? part.bounds.max.z : part.bounds.min.z};
                    lowest = std::min(lowest, EnemyPartTransformPoint(Scaled(point, scale), matrix).y);
                }
            }
            if (lowest != std::numeric_limits<float>::max())
                pose.root.m[3][1] += height * (settings.crawlGroundClearance + settings.crawlBob * (bob + 1) * .5f) - lowest;
        } else pose.root.m[3][1] += offset.y;
        return pose;
    }
    RenderTransform TransformFor(const Pose& pose, const EnemyPart* part, const yanEngine::Vector3& scale,
                                 const yanEngine::Vector3& rotation, const yanEngine::Vector3& position) const {
        const auto local = part ? LocalFor(pose, *part, scale) : pose.upperBody;
        // Rotate scaled vertices about their shoulder/hip, then the body pivot.
        // Keeping scale outside the rigid correction also supports nonuniform scale.
        const auto world = yanEngine::Matrix4x4::Multiply(yanEngine::Matrix4x4::Multiply(local, pose.root),
            yanEngine::Matrix4x4::MakeAffineMatrix({1,1,1}, rotation, position));
        const float y = std::asin(std::clamp(-world.m[0][2], -1.0f, 1.0f));
        yanEngine::Vector3 angles{0, y, 0};
        if (std::abs(std::cos(y)) > 1e-5f) {
            angles.x = std::atan2(world.m[1][2], world.m[2][2]);
            angles.z = std::atan2(world.m[0][1], world.m[0][0]);
        } else angles.z = std::atan2(-world.m[1][0], world.m[1][1]);
        return {angles, {world.m[3][0], world.m[3][1], world.m[3][2]}};
    }
private:
    yanEngine::Matrix4x4 LocalFor(const Pose& pose, const EnemyPart& part, const yanEngine::Vector3& scale) const {
        auto local = yanEngine::Matrix4x4::MakeIdentity4x4();
        if (pose.enabled && !part.Destroyed()) {
            const auto type = AnimationPart(part);
            auto pivot = (part.bounds.min + part.bounds.max) * .5f;
            yanEngine::Vector3 swing{};
            if ((type == EnemyPartType::LeftLeg || type == EnemyPartType::RightLeg) && pose.mode != EnemyLocomotionPose::Crawl) {
                pivot.y = part.bounds.max.y;
                const float amount = pose.mode == EnemyLocomotionPose::Normal ? settings.legSwing : settings.remainingLegSwing;
                swing.z = pose.swing * amount * (type == EnemyPartType::LeftLeg ? 1.0f : -1.0f);
                local = AroundPivot(Scaled(pivot, scale), swing);
            } else if (type == EnemyPartType::LeftArm || type == EnemyPartType::RightArm) {
                pivot.z = type == EnemyPartType::LeftArm ? part.bounds.min.z : part.bounds.max.z;
                const float side = type == EnemyPartType::LeftArm ? 1.0f : -1.0f;
                const auto shoulder = Scaled(pivot, scale);
                if (pose.guard) {
                    local=AroundPivot(shoulder,{side*1.43f,0,-.95f});
                } else if (settings.bridgeGait) {
                    pivot.y=part.bounds.max.y;
                    local=AroundPivot(Scaled(pivot,scale),{0,0,side*pose.swing*settings.armSwing});
                } else if (pose.mode == EnemyLocomotionPose::Crawl) {
                    // In a prone body, bind +Y points ahead and bind -X points
                    // down. Reach towards the head, then alternate each arm's
                    // reach/pull and support/lift while keeping its shoulder fixed.
                    const float stroke = side * pose.swing;
                    const bool striking=type==pose.strikingArm;
                    const float reach=striking ? .42f*pose.strike-.55f*pose.drawBack : 0;
                    const float lift=striking ? .36f*pose.strike+.18f*pose.drawBack : 0;
                    local = AroundPivot(shoulder, {-side * (settings.crawlArmReach + settings.crawlArmStroke * stroke + reach),
                        -side * (settings.crawlArmPlant - settings.crawlArmStroke * .25f * stroke - lift), 0});
                } else {
                    const bool striking=type==pose.strikingArm;
                    const float lower=striking ? settings.armLowerAngle*(1-pose.drawBack-pose.strike)
                        +.38f*pose.drawBack+1.82f*pose.strike : settings.armLowerAngle;
                    const float sweep=striking ? .48f*pose.drawBack-1.78f*pose.strike : -.30f*pose.drawBack+.26f*pose.strike;
                    const float walk=-side*pose.swing*settings.armSwing*(1-pose.drawBack-pose.strike);
                    local=AroundPivot(shoulder,{side*lower,0,walk+sweep});
                }
            }
            if ((pose.drawBack>0 || pose.strike>0) && part.role!=EnemyPartRole::Leg)
                local=yanEngine::Matrix4x4::Multiply(local,pose.upperBody);
        }
        return local;
    }
    static yanEngine::Vector3 Scaled(const yanEngine::Vector3& p, const yanEngine::Vector3& scale) {
        return {p.x * scale.x, p.y * scale.y, p.z * scale.z};
    }
    static yanEngine::Matrix4x4 AroundPivot(const yanEngine::Vector3& pivot, const yanEngine::Vector3& angles) {
        return yanEngine::Matrix4x4::Multiply(yanEngine::Matrix4x4::Multiply(yanEngine::Matrix4x4::Translation(pivot * -1),
            yanEngine::Matrix4x4::RotateXYZ(angles.x, angles.y, angles.z)), yanEngine::Matrix4x4::Translation(pivot));
    }
    double phase_ = 0;
    bool moving_ = false;
    float breakRemaining_=0, breakDuration_=0, breakTilt_=0;
};
