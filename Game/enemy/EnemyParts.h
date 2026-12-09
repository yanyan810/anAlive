#pragma once
#include "Raycast.h"
#include <array>
#include <cstdint>
#include <algorithm>
#include <limits>
#include <vector>
#include <string>
#include <memory>

enum class EnemyPartType { None, Head, Body, LeftArm, RightArm, LeftLeg, RightLeg };
// Legacy tags remain readable. The runtime hit identity is partIndex.
enum class EnemyPartRole { Generic, Head, Body, Arm, Leg, Core, Armor };
inline constexpr std::array kEnemyPartRoles{EnemyPartRole::Generic,EnemyPartRole::Head,EnemyPartRole::Body,
    EnemyPartRole::Arm,EnemyPartRole::Leg,EnemyPartRole::Core,EnemyPartRole::Armor};

struct LegacyEnemyPartDefaults {
    const char* name;
    EnemyPartRole role;
    float maxHp;
};

inline constexpr auto kLegacyEnemyPartDefaults = std::to_array<LegacyEnemyPartDefaults>({
    {"None", EnemyPartRole::Generic, 0.0f},
    {"Head", EnemyPartRole::Head, 50.0f},
    {"Body", EnemyPartRole::Body, 100.0f},
    {"LeftArm", EnemyPartRole::Arm, 60.0f},
    {"RightArm", EnemyPartRole::Arm, 60.0f},
    {"LeftLeg", EnemyPartRole::Leg, 70.0f},
    {"RightLeg", EnemyPartRole::Leg, 70.0f},
});

inline const LegacyEnemyPartDefaults& EnemyPartDefaults(EnemyPartType type) {
    const auto index = static_cast<size_t>(type);
    return index < kLegacyEnemyPartDefaults.size() ? kLegacyEnemyPartDefaults[index] : kLegacyEnemyPartDefaults.front();
}

inline const char* EnemyPartName(EnemyPartType type) { return EnemyPartDefaults(type).name; }
inline EnemyPartRole LegacyPartRole(EnemyPartType type) { return EnemyPartDefaults(type).role; }
inline float EnemyPartMaxHp(EnemyPartType type) { return EnemyPartDefaults(type).maxHp; }

inline const char* EnemyPartRoleName(EnemyPartRole role) {
    static constexpr std::array kNames{"Generic", "Head", "Body", "Arm", "Leg", "Core", "Armor"};
    static_assert(kNames.size() == kEnemyPartRoles.size());
    const auto index = static_cast<size_t>(role);
    return index < kNames.size() ? kNames[index] : kNames.front();
}
class EnemyPartDamageMultipliers {
public:
    constexpr EnemyPartDamageMultipliers() { multipliers_.fill(1.0f); }
    void Set(EnemyPartRole role,float multiplier) { multipliers_.at(static_cast<size_t>(role))=multiplier; }
    float For(EnemyPartRole role) const {
        const auto index=static_cast<size_t>(role);
        return index<multipliers_.size() ? multipliers_[index] : multipliers_.front();
    }
private:
    std::array<float,kEnemyPartRoles.size()> multipliers_{};
};
inline EnemyPartType LegacyRoleType(EnemyPartRole role) {
    const auto part = std::ranges::find(kLegacyEnemyPartDefaults, role, &LegacyEnemyPartDefaults::role);
    return part == kLegacyEnemyPartDefaults.end()
        ? EnemyPartType::None
        : static_cast<EnemyPartType>(part - kLegacyEnemyPartDefaults.begin());
}
inline constexpr size_t kNoEnemyPart=std::numeric_limits<size_t>::max();
struct EnemyPartVertex { YanEngine::Vector3 position{},normal{0,1,0}; YanEngine::Vector2 uv{}; };
struct EnemyPartGeometry {
    std::vector<std::array<EnemyPartVertex,3>> triangles;
    std::vector<std::array<YanEngine::Vector3,3>> faces; // shared with Face Shatter; never copied per enemy
    std::vector<uint32_t> materials; // Per-triangle material for model-referenced assets.
};
inline auto PartitionEnemyChunks(const EnemyPartGeometry& geometry,const YanEngine::AABB& bounds) {
    std::array<std::vector<std::array<EnemyPartVertex,3>>,8> buckets;
    const auto center=(bounds.min+bounds.max)*.5f;
    for (const auto& tri:geometry.triangles) {
        const auto p=(tri[0].position+tri[1].position+tri[2].position)*(1.0f/3);
        const size_t bucket=(p.x>=center.x?1u:0u)|(p.y>=center.y?2u:0u)|(p.z>=center.z?4u:0u);
        buckets[bucket].push_back(tri);
    }
    return buckets;
}
struct EnemyHpGroup { std::string id; float maxHp=1,hp=1; bool deathOnZero=true; };
enum class EnemyPartDamageState { Normal, LightDamage, HeavyDamage, Critical, Destroyed };
inline const char* EnemyPartDamageStateName(EnemyPartDamageState state) {
    static constexpr std::array kStateNames{"Normal", "LightDamage", "HeavyDamage", "Critical", "Destroyed"};
    static_assert(kStateNames.size() == static_cast<size_t>(EnemyPartDamageState::Destroyed) + 1);
    const auto index = static_cast<size_t>(state);
    return index < kStateNames.size() ? kStateNames[index] : kStateNames.back();
}
struct EnemyPart {
    EnemyPartType type = EnemyPartType::None;
    YanEngine::AABB bounds{};
    float flashRemaining = 0.0f;
    float maxHp = EnemyPartMaxHp(type);
    float hp = maxHp;
    std::string name=EnemyPartName(type);
    EnemyPartRole role=LegacyPartRole(type);
    bool usesLocalHp=true,breakable=true;
    bool bulletCollision=true;
    bool deathOnZero=(role==EnemyPartRole::Head || role==EnemyPartRole::Body);
    size_t sharedGroup=kNoEnemyPart;
    float sharedDamageRate=1;
    std::shared_ptr<const EnemyPartGeometry> geometry;
    bool detachedOnDeath=false;
    bool Destroyed() const { return detachedOnDeath || (usesLocalHp && breakable && hp<=0); }
    float DamageRate() const { if (!usesLocalHp) return 0; return maxHp > 0 ? std::clamp(1.0f - hp / maxHp, 0.0f, 1.0f) : 1.0f; }
    EnemyPartDamageState DamageState() const {
        if (Destroyed()) return EnemyPartDamageState::Destroyed;
        if (!usesLocalHp) return EnemyPartDamageState::Normal;
        constexpr float kCriticalDamageRate = .75f;
        constexpr float kHeavyDamageRate = .50f;
        constexpr float kLightDamageRate = .25f;
        const float rate = DamageRate();
        if (rate >= kCriticalDamageRate) return EnemyPartDamageState::Critical;
        if (rate >= kHeavyDamageRate) return EnemyPartDamageState::HeavyDamage;
        if (rate >= kLightDamageRate) return EnemyPartDamageState::LightDamage;
        return EnemyPartDamageState::Normal;
    }
};
// Vector-compatible state container also owns this instance's shared HP.
struct EnemyParts : std::vector<EnemyPart> {
    using std::vector<EnemyPart>::vector;
    std::vector<EnemyHpGroup> hpGroups;
    bool deathProcessed=false;
};
// Latch death independently of HP rules (including invincible/nonbreakable parts).
// The state is copied with debug snapshots and fresh assets start alive.
inline bool BeginEnemyDeath(EnemyParts& parts) {
    if (parts.deathProcessed) return false;
    parts.deathProcessed=true;
    for (auto& part:parts) part.detachedOnDeath=true;
    return true;
}
inline void ApplyEnemyHpMultiplier(EnemyParts& parts, float multiplier) {
    for (auto& part : parts) part.hp = part.maxHp = EnemyPartMaxHp(part.type)*multiplier;
}
inline float ReduceEnemyHp(float& hp,float damage) {
    const float before=hp;
    hp=std::max(0.0f,before-damage);
    return before-hp;
}
inline float DamageEnemyPart(EnemyParts& parts,size_t index,float damage) {
    if (index>=parts.size() || !std::isfinite(damage) || damage<=0) return 0;
    auto& part=parts[index];
    if (part.Destroyed()) return 0;
    float localLost=0,sharedLost=0;
    if (part.usesLocalHp) localLost=ReduceEnemyHp(part.hp,damage);
    if (part.sharedGroup<parts.hpGroups.size()) {
        auto& group=parts.hpGroups[part.sharedGroup];
        sharedLost=ReduceEnemyHp(group.hp,damage*part.sharedDamageRate);
    }
    // Feedback counts the greater loss, not double the same impact in LocalAndShared.
    return std::max(localLost,sharedLost);
}
// Return actual HP lost (overkill and already-destroyed hits are clamped).
inline float DamageEnemyPart(EnemyParts& parts, EnemyPartType type, float damage) {
    if (!std::isfinite(damage) || damage <= 0 || type == EnemyPartType::None) return 0;
    for (size_t i=0;i<parts.size();++i)
        if (parts[i].type==type) return DamageEnemyPart(parts,i,damage);
    return 0;
}
struct EnemyPartHit {
    bool hit = false;
    float distance = 0.0f;
    YanEngine::Vector3 position{};
    EnemyPartType part = EnemyPartType::None;
    size_t partIndex=kNoEnemyPart;
};
inline YanEngine::Vector3 EnemyPartTransformPoint(const YanEngine::Vector3& p, const YanEngine::Matrix4x4& m) {
    return {p.x*m.m[0][0]+p.y*m.m[1][0]+p.z*m.m[2][0]+m.m[3][0],
        p.x*m.m[0][1]+p.y*m.m[1][1]+p.z*m.m[2][1]+m.m[3][1],
        p.x*m.m[0][2]+p.y*m.m[1][2]+p.z*m.m[2][2]+m.m[3][2]};
}
inline bool EnemyPartTransformIsInvertible(const YanEngine::Matrix4x4& world) {
    const float determinant=world.m[0][0]*(world.m[1][1]*world.m[2][2]-world.m[1][2]*world.m[2][1])
        -world.m[0][1]*(world.m[1][0]*world.m[2][2]-world.m[1][2]*world.m[2][0])
        +world.m[0][2]*(world.m[1][0]*world.m[2][1]-world.m[1][1]*world.m[2][0]);
    return std::isfinite(determinant) && std::abs(determinant)>=1e-8f;
}
inline bool RaycastEnemyTriangle(const YanEngine::Vector3& origin,const YanEngine::Vector3& direction,
    const std::array<YanEngine::Vector3,3>& triangle,float& nearest) {
    const auto edge1=triangle[1]-triangle[0],edge2=triangle[2]-triangle[0];
    const auto p=YanEngine::Matrix4x4::Cross(direction,edge2);
    const auto dot=[](const YanEngine::Vector3& a,const YanEngine::Vector3& b) { return a.x*b.x+a.y*b.y+a.z*b.z; };
    const float det=dot(edge1,p);
    if (std::abs(det)<1e-9f) return false;
    const auto delta=origin-triangle[0];
    const float u=dot(delta,p)/det;
    if (u<0 || u>1) return false;
    const auto q=YanEngine::Matrix4x4::Cross(delta,edge1);
    const float v=dot(direction,q)/det;
    if (v<0 || u+v>1) return false;
    const float distance=dot(edge2,q)/det;
    if (!(distance>=0 && distance<=nearest)) return false;
    nearest=distance;
    return true;
}
inline EnemyParts MakeEnemyParts(const YanEngine::AABB& model) {
    // Boss bind pose: local Y is up, Z is arm span, X is depth.
    // Left/right are the enemy's own sides (+Z = left), not camera-relative.
    const auto box = [&](float y0,float y1,float z0,float z1) {
        const YanEngine::Vector3 size=model.max-model.min;
        return YanEngine::AABB{{model.min.x,model.min.y+size.y*y0,model.min.z+size.z*z0},
            {model.max.x,model.min.y+size.y*y1,model.min.z+size.z*z1}};
    };
    return {{EnemyPartType::Head,box(.82f,1,.38f,.62f)},
        {EnemyPartType::Body,box(.45f,.82f,.38f,.62f)},
        {EnemyPartType::LeftArm,box(.70f,.86f,.62f,1)},
        {EnemyPartType::RightArm,box(.70f,.86f,0,.38f)},
        {EnemyPartType::LeftLeg,box(0,.45f,.50f,.64f)},
        {EnemyPartType::RightLeg,box(0,.45f,.36f,.50f)}};
}
// The provider returns each part's current render matrix, or nullptr when hidden.
template<class WorldForPart>
inline bool RaycastEnemyPartsTransformed(const EnemyParts& parts, WorldForPart&& worldForPart,
    const YanEngine::Vector3& origin,const YanEngine::Vector3& direction,float range,EnemyPartHit& hit) {
    hit = {};
    const float length=std::hypot(direction.x,direction.y,direction.z);
    if (!std::isfinite(length)||length<=0||!std::isfinite(range)||range<0) return false;
    const YanEngine::Vector3 unit=direction*(1.0f/length);
    float closest=range;
    for (size_t index=0;index<parts.size();++index) {
        const auto& part=parts[index];
        if (part.Destroyed()) continue;
        const auto* currentWorld=worldForPart(index);
        if (!currentWorld) continue;
        const auto& world=*currentWorld;
        // Reject singular transforms before inversion (including collapsed scale axes).
        if (!EnemyPartTransformIsInvertible(world)) continue;
        const auto inverse=YanEngine::Matrix4x4::Inverse(world);
        const YanEngine::Vector3 localOrigin=EnemyPartTransformPoint(origin,inverse);
        const YanEngine::Vector3 localDirection{unit.x*inverse.m[0][0]+unit.y*inverse.m[1][0]+unit.z*inverse.m[2][0],
            unit.x*inverse.m[0][1]+unit.y*inverse.m[1][1]+unit.z*inverse.m[2][1],
            unit.x*inverse.m[0][2]+unit.y*inverse.m[1][2]+unit.z*inverse.m[2][2]};
        const float factor=std::hypot(localDirection.x,localDirection.y,localDirection.z);
        if (!std::isfinite(factor)||factor<=0) continue;
        float localDistance;
        if (!YanEngine::RaycastAABB(localOrigin,localDirection,part.bounds,closest*factor,localDistance)) continue;
        if (part.geometry) {
            // Two-sided Moller-Trumbore in model space; t remains world distance.
            bool found=false;
            float nearest=closest;
            for (const auto& triangle:part.geometry->faces)
                if (RaycastEnemyTriangle(localOrigin,localDirection,triangle,nearest)) found=true;
            if (!found) continue;
            localDistance=nearest*factor;
        }
        const float distance=localDistance/factor;
        if (hit.hit && distance>=closest) continue;
        closest=distance;
        hit={true,distance,origin+unit*distance,part.type,index};
    }
    return hit.hit;
}
// Bind-pose/shared-transform adapter for tools and existing callers.
inline bool RaycastEnemyParts(const EnemyParts& parts, const YanEngine::Matrix4x4& world,
    const YanEngine::Vector3& origin,const YanEngine::Vector3& direction,float range,EnemyPartHit& hit) {
    return RaycastEnemyPartsTransformed(parts,[&world](size_t) { return &world; },origin,direction,range,hit);
}
