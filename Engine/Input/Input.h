#pragma once

#include <dinput.h>
#include <Xinput.h>
#include <Windows.h>
#include "WinApp.h"

namespace yanEngine { class GameApp; }
inline void RunGameOverSequenceRuntimeTests(yanEngine::GameApp& app);
inline void RunTitleGameOverDemoTests(yanEngine::GameApp& app);
inline void RunCameraSequenceRuntimeTests(yanEngine::GameApp& app);
inline void RunUpperHotelRuntimeTests(yanEngine::GameApp& app);
inline void RunMuzzleLightRuntimeTests(yanEngine::GameApp& app);
inline void RunWeaponReloadRuntimeTests(yanEngine::GameApp& app);

namespace yanEngine {

class Input {
public:
    ~Input();
    enum class GamepadButton {
        A,
        B,
    };

    // 初期化
    void Initialize(WinApp* winApp);

    // 更新処理（毎フレーム呼び出し）
    void Update(bool allowCameraToggle = true);
    void SuppressMouseButtonsUntilRelease();
    uint64_t MouseButtonResetCount() const { return mouseButtonResetCount_; }

    // トリガー（今回押されたが前回押されていない）
    bool IsKeyTrigger(BYTE keyCode) const;

    // 押しっぱなし
    bool IsKeyPressed(BYTE keyCode) const;

    // 離した瞬間
    bool IsKeyReleased(BYTE keyCode) const;

    bool IsGamepadConnected() const { return gamepadConnected_; }
    bool IsGamepadButtonPressed(GamepadButton button) const;
    bool IsGamepadButtonTrigger(GamepadButton button) const;
    bool IsGamepadButtonReleased(GamepadButton button) const;
    float GetLeftStickX() const;
    float GetLeftStickY() const;
    bool IsLeftStickUpTrigger(float threshold = 0.25f) const;

    int MouseWheelSteps() const { return wheelSteps_; } // Positive = up. One frame only.
    POINT GetMouseDelta() const { return mouseDelta_; }
    void SetCameraControlEnabled(bool enabled);
    bool IsCameraControlEnabled() const { return cameraControlEnabled_; }
    bool HasFocus() const;
    bool IsLeftMouseTrigger() const { return leftMouseDown_ && !prevLeftMouseDown_; }
    bool IsLeftMousePressed() const { return leftMouseDown_; }

    bool IsRightMouseTrigger() const { return rightMouseDown_ && !prevRightMouseDown_; }
    bool IsRightMousePressed() const { return rightMouseDown_; }

    // Optional screen-space viewport; nullptr uses the entire client area.
    void SetMouseCaptureRect(const RECT* rect);
    void SetCameraToggleKeyEnabled(bool enabled) { cameraToggleKeyEnabled_ = enabled; }

 /*   bool IsKeyPressed(BYTE keyCode) const;
    bool IsKeyReleased(BYTE keyCode) const;*/

private:
    int wheelSteps_=0, wheelRemainder_=0;
    POINT prevMousePos_{};
    POINT mouseDelta_{};
    void UpdateMouseDelta();
    friend void ::RunGameOverSequenceRuntimeTests(GameApp& app);
    friend void ::RunTitleGameOverDemoTests(GameApp& app);
    friend void ::RunCameraSequenceRuntimeTests(GameApp& app);
    friend void ::RunUpperHotelRuntimeTests(GameApp& app);
    friend void ::RunMuzzleLightRuntimeTests(GameApp& app);
    friend void ::RunWeaponReloadRuntimeTests(GameApp& app);
    IDirectInput8* directInput_ = nullptr;
    IDirectInputDevice8* keyboardDevice_ = nullptr;
    BYTE keys_[256]{};
    BYTE prevKeys_[256]{};
    bool firstMouseUpdate_ = true;
    bool cameraControlEnabled_ = false;
    bool prevToggleKeyState_ = false; // トグル用
    bool justEnteredCameraMode_ = false;
    bool cameraToggleKeyEnabled_ = true;

    bool leftMouseDown_ = false;
    bool prevLeftMouseDown_ = false;

    uint64_t mouseButtonResetCount_ = 0;
    bool suppressLeftMouse_ = false;
    bool suppressRightMouse_ = false;
    bool rightMouseDown_ = false;
    bool prevRightMouseDown_ = false;


    bool hasCaptureRect_ = false;
    RECT captureRect_{};
    int cursorHideCalls_ = 0;
    bool GetCaptureRect(RECT& rect) const;
    XINPUT_STATE gamepadState_{};
    XINPUT_STATE prevGamepadState_{};
    bool gamepadConnected_ = false;

    WinApp* winApp_ = nullptr;

};

} // namespace yanEngine
