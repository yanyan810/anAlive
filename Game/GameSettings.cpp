#include "GameSettings.h"

#include <Windows.h>
#include <fstream>
#include <nlohmann/json.hpp>

void GameSettings::Load() {
    mouseSensitivity_ = kDefaultMouseSensitivity;
    path_.clear();
    wchar_t localAppData[MAX_PATH]{};
    const auto length = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH);
    if (length > 0 && length < MAX_PATH) {
        path_ = std::filesystem::path(localAppData) / L"FPS Foundation" / L"settings.json";
        std::ifstream file(path_);
        if (file) {
            const auto data = nlohmann::json::parse(file, nullptr, false);
            if (data.is_object() && data.contains("mouseSensitivity") && data["mouseSensitivity"].is_number()) {
                const auto value = data["mouseSensitivity"].get<float>();
                if (value >= kMinMouseSensitivity && value <= kMaxMouseSensitivity) {
                    SetMouseSensitivity(value);
                }
            }
        }
    }
    savedMouseSensitivity_ = mouseSensitivity_;
}

void GameSettings::SetMouseSensitivity(float value) {
    if (std::isfinite(value)) {
        mouseSensitivity_ = std::clamp(value, kMinMouseSensitivity, kMaxMouseSensitivity);
    }
}

bool GameSettings::Save() {
    if (mouseSensitivity_ == savedMouseSensitivity_) return true;
    if (path_.empty()) return false;

    std::error_code error;
    std::filesystem::create_directories(path_.parent_path(), error);
    if (error) return false;

    auto temporary = path_;
    temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream file(temporary, std::ios::trunc);
    file << nlohmann::json{{"mouseSensitivity", mouseSensitivity_}}.dump(2) << '\n';
    file.close();
    if (file && MoveFileExW(temporary.c_str(), path_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        savedMouseSensitivity_ = mouseSensitivity_;
        return true;
    }
    std::filesystem::remove(temporary, error);
    return false;
}
