#pragma once
#include "Vector3.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace fpsMotion {
struct Settings {
    float cameraHeight = 1.6f;
    float mouseSensitivity = 0.0025f; // radians per mouse pixel (not per second)
    float moveSpeed = 5.0f;          // world units per second
    float crouchEyeRatio = .625f;    // 1.6 -> 1.0 m
    float crouchHeight = 1.15f;
    float crouchSpeedMultiplier = .5f;
    float crouchTransitionTime = .15f;
    float jumpHeight = .65f;
};
inline void Look(
    YanEngine::Transform& transform,
    float dx,
    float dy,
    const Settings& settings,
    float sensitivityMultiplier = 1.0f)
{
    constexpr float kPitchLimit =
        89.0f * std::numbers::pi_v<float> / 180.0f;

    const float sensitivity =
        settings.mouseSensitivity *
        std::max(0.0f, sensitivityMultiplier);

    transform.rotate.y =
        std::remainder(
            transform.rotate.y + dx * sensitivity,
            2.0f * std::numbers::pi_v<float>);

    transform.rotate.x =
        std::clamp(
            transform.rotate.x + dy * sensitivity,
            -kPitchLimit,
            kPitchLimit);
}
inline void Move(YanEngine::Transform& transform, float right, float forward, float dt, const Settings& settings) {
    const float length = std::sqrt(right * right + forward * forward);
    if (length == 0.0f || dt <= 0.0f) return;
    right /= length;
    forward /= length;
    // Matches Camera's MakeAffineMatrix / RotateXYZ convention. Pitch never moves Y.
    const float sine = std::sin(transform.rotate.y);
    const float cosine = std::cos(transform.rotate.y);
    const float distance = settings.moveSpeed * dt;
    transform.translate.x += (right * cosine + forward * sine) * distance;
    transform.translate.z += (-right * sine + forward * cosine) * distance;
}
}
