#pragma once
#include "Player.h"

inline void AimPickupTestCamera(Player& player, Camera& camera, const Vector3& target) {
    player.RefreshVisuals();
    const auto direction=target-camera.GetTranslate();
    camera.SetRotate({std::atan2(-direction.y,std::hypot(direction.x,direction.z)),
        std::atan2(direction.x,direction.z),0});
    camera.Update();
}
