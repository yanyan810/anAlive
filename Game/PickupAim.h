#pragma once
#include "StageWorld.h"
#include <optional>

enum class PickupKind { Weapon, Throwable };

struct AimedPickup {
    PickupKind kind;
    size_t index;
    bool operator==(const AimedPickup&) const = default;
};

class PickupAim {
public:
    static constexpr float kDefaultRange = 2.2f;
    static constexpr float kDefaultPadding = .045f;

    PickupAim(const StageWorld& world, const YanEngine::Vector3& eye, const YanEngine::Vector3& direction, float range = kDefaultRange)
        : world_(world), eye_(eye), range_(range) {
        const float length = StageLength(direction);
        if (!std::isfinite(length) || length <= 0 || !std::isfinite(range) || range <= 0) return;
        direction_ = direction * (1 / length);
        StageHit obstruction;
        if (world_.Raycast(eye_, direction_, range_, obstruction)) obstruction_ = obstruction.distance;
        valid_ = true;
    }

    void Consider(const AimedPickup& pickup, const YanEngine::AABB& bounds, const YanEngine::Matrix4x4& transform,
        float padding = kDefaultPadding) {
        if (!valid_) return;
        StageCollider box;
        box.local = bounds;
        box.inverse = YanEngine::Matrix4x4::Inverse(transform);
        StageHit hit;
        const bool assisted = !StageWorld::CastBox(box, eye_, direction_, range_, {}, hit);
        if (assisted) {
            if (best_ && !assisted_) return;
            const auto& inverse = box.inverse.m;
            const YanEngine::Vector3 localPadding{
                padding * std::hypot(inverse[0][0], inverse[1][0], inverse[2][0]),
                padding * std::hypot(inverse[0][1], inverse[1][1], inverse[2][1]),
                padding * std::hypot(inverse[0][2], inverse[1][2], inverse[2][2])};
            if (!StageWorld::CastBox(box, eye_, direction_, range_, localPadding, hit)) return;
        }
        if (hit.distance >= obstruction_ || (best_ && assisted_ == assisted && hit.distance >= distance_)) return;
        if (assisted) {
            // The padded box can stick through a thin surface. Require a clear path to the real box as well.
            const auto point = StagePoint(eye_ + direction_ * hit.distance, box.inverse);
            const YanEngine::Vector3 nearest{std::clamp(point.x, bounds.min.x, bounds.max.x),
                std::clamp(point.y, bounds.min.y, bounds.max.y), std::clamp(point.z, bounds.min.z, bounds.max.z)};
            const auto toSurface = StagePoint(nearest, transform) - eye_;
            const float distance = StageLength(toSurface);
            StageHit obstruction;
            if (distance > range_ || world_.Raycast(eye_, toSurface, distance, obstruction)) return;
        }
        best_ = pickup;
        assisted_ = assisted;
        distance_ = hit.distance;
    }

    std::optional<AimedPickup> Target() const { return best_; }

private:
    const StageWorld& world_;
    YanEngine::Vector3 eye_, direction_{};
    float range_;
    float obstruction_ = std::numeric_limits<float>::infinity();
    float distance_ = 0;
    bool valid_ = false, assisted_ = false;
    std::optional<AimedPickup> best_;
};
