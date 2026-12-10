#pragma once

#include "player/FPSMotion.h"
#include <filesystem>

class GameSettings {
public:
    static constexpr float kDefaultMouseSensitivity = fpsMotion::Settings{}.mouseSensitivity;
    static constexpr float kMinMouseSensitivity = 0.0005f;
    static constexpr float kMaxMouseSensitivity = 0.01f;

    void Load();
    bool Save();
    float MouseSensitivity() const { return mouseSensitivity_; }
    void SetMouseSensitivity(float value);

private:
    std::filesystem::path path_;
    float mouseSensitivity_ = kDefaultMouseSensitivity;
    float savedMouseSensitivity_ = kDefaultMouseSensitivity;
};
