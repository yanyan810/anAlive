#include "Input.h"
#include <array>
#include <cassert>
#include <cstring>
#include <limits>

#include <dinput.h>
#pragma comment(lib, "dinput8.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "xinput.lib")

namespace yanEngine {

namespace {

constexpr DWORD kPrimaryGamepadIndex = 0;
constexpr DWORD kKeyboardAcquireIntervalMs = 1000;
constexpr BYTE kDirectInputKeyDownMask = 0x80;
constexpr unsigned int kAsyncKeyDownMask = 0x8000;

WORD ToXInputButton(Input::GamepadButton button) {
    static constexpr std::array<WORD, 2> kNativeMasks{XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B};
    static_assert(kNativeMasks.size() == static_cast<size_t>(Input::GamepadButton::B) + 1);
    const auto index = static_cast<size_t>(button);
    return index < kNativeMasks.size() ? kNativeMasks[index] : 0;
}

POINT CaptureCenter(const RECT& rect) {
    return {(rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2};
}

float NormalizeThumbAxis(SHORT value, SHORT deadZone) {
    const int magnitude = value < 0 ? -static_cast<int>(value) : static_cast<int>(value);
    if (magnitude <= deadZone) {
        return 0.0f;
    }

    const float sign = value < 0 ? -1.0f : 1.0f;
    const float range = static_cast<float>(std::numeric_limits<SHORT>::max() - deadZone);
    const float normalized = static_cast<float>(magnitude - deadZone) / range;
    return sign * (normalized > 1.0f ? 1.0f : normalized);
}

} // namespace



void Input::Initialize  (WinApp* winApp) {
    HRESULT hr;

    //借りてきたWinAppのインスタンスを記録
    this->winApp_ = winApp;

    // DirectInputの初期化
    hr = DirectInput8Create(winApp->GetHInstance(), DIRECTINPUT_VERSION, IID_IDirectInput8, (void**)&directInput_, nullptr);
    assert(SUCCEEDED(hr));

    // キーボードデバイスの作成
    hr = directInput_->CreateDevice(GUID_SysKeyboard, &keyboardDevice_, nullptr);
    assert(SUCCEEDED(hr));

    // データフォーマットを設定（標準のキーボードフォーマット）
    hr = keyboardDevice_->SetDataFormat(&c_dfDIKeyboard);
    assert(SUCCEEDED(hr));

    // 協調レベルの設定
    hr = keyboardDevice_->SetCooperativeLevel(winApp->GetHwnd(), DISCL_FOREGROUND | DISCL_NONEXCLUSIVE | DISCL_NOWINKEY);
    assert(SUCCEEDED(hr));

    // デバイスの取得開始
    keyboardDevice_->Acquire();
}

Input::~Input() {
    SetCameraControlEnabled(false);
    if (keyboardDevice_) { keyboardDevice_->Unacquire(); keyboardDevice_->Release(); }
    if (directInput_) directInput_->Release();
}

bool Input::HasFocus() const {
    return winApp_ && GetForegroundWindow() == winApp_->GetHwnd() && !IsIconic(winApp_->GetHwnd());
}

bool Input::GetCaptureRect(RECT& rect) const {
    if (!winApp_ || !GetClientRect(winApp_->GetHwnd(), &rect)) return false;
    POINT corners[2]{{rect.left, rect.top}, {rect.right, rect.bottom}};
    ClientToScreen(winApp_->GetHwnd(), &corners[0]);
    ClientToScreen(winApp_->GetHwnd(), &corners[1]);
    rect = {corners[0].x, corners[0].y, corners[1].x, corners[1].y};
    if (hasCaptureRect_) {
        RECT intersection{};
        if (!IntersectRect(&intersection, &rect, &captureRect_)) return false;
        rect = intersection;
    }
    return rect.right > rect.left && rect.bottom > rect.top;
}

void Input::SetMouseCaptureRect(const RECT* rect) {
    const bool changed = hasCaptureRect_ != (rect != nullptr) ||
        (rect && !EqualRect(rect, &captureRect_));
    hasCaptureRect_ = rect != nullptr;
    if (rect) captureRect_ = *rect;
    if (changed) { firstMouseUpdate_ = true; mouseDelta_ = {}; }
}

void Input::UpdateMouseDelta() {
    mouseDelta_ = {};
    if (!cameraControlEnabled_) return;
    RECT rect{};
    if (!HasFocus() || !GetCaptureRect(rect)) {
        SetCameraControlEnabled(false);
        return;
    }
    // Reapply confinement after window movement/resizing. Never clip another app.
    if (!ClipCursor(&rect)) { SetCameraControlEnabled(false); return; }
    POINT cursor{};
    if (!GetCursorPos(&cursor)) return;
    const POINT center = CaptureCenter(rect);
    if (!firstMouseUpdate_) {
        mouseDelta_ = {cursor.x - prevMousePos_.x, cursor.y - prevMousePos_.y};
    }
    firstMouseUpdate_ = false;
    SetCursorPos(center.x, center.y);
    prevMousePos_ = center;
}

void Input::Update(bool allowCameraToggle) {
    // 前フレームの状態を保存
    memcpy(prevKeys_, keys_, sizeof(keys_));
    prevGamepadState_ = gamepadState_;
    XINPUT_STATE newGamepadState{};
    gamepadConnected_ = XInputGetState(kPrimaryGamepadIndex, &newGamepadState) == ERROR_SUCCESS;
    gamepadState_ = gamepadConnected_ ? newGamepadState : XINPUT_STATE{};

    HRESULT hr = keyboardDevice_->GetDeviceState(sizeof(keys_), keys_);
    if (FAILED(hr)) {
        // Acquireを毎フレーム実行すると極めて重くなるため、1秒のインターバルを設ける
        static DWORD lastAcquireTime = 0;
        DWORD currentTime = GetTickCount();
        if (currentTime - lastAcquireTime > kKeyboardAcquireIntervalMs) {
            keyboardDevice_->Acquire();
            lastAcquireTime = currentTime;
        }
        memset(keys_, 0, sizeof(keys_));
    }
    prevLeftMouseDown_ = leftMouseDown_;
    prevRightMouseDown_ = rightMouseDown_;

    const bool focused = HasFocus();
    const int wheel=winApp_->ConsumeWheelDelta();
    // High-resolution wheels can report a single notch over several frames.
    wheelRemainder_=focused && cameraControlEnabled_ ? wheelRemainder_+wheel : 0;
    wheelSteps_=wheelRemainder_/WHEEL_DELTA;
    wheelRemainder_%=WHEEL_DELTA;

    const bool leftHeld = (GetAsyncKeyState(VK_LBUTTON) & kAsyncKeyDownMask) != 0;
    const bool rightHeld = (GetAsyncKeyState(VK_RBUTTON) & kAsyncKeyDownMask) != 0;
    leftMouseDown_ = focused && leftHeld && !suppressLeftMouse_;
    rightMouseDown_ = focused && rightHeld && !suppressRightMouse_;
    suppressLeftMouse_ &= leftHeld;
    suppressRightMouse_ &= rightHeld;

    if (!focused) {
        memset(keys_, 0, sizeof(keys_));
    }

    UpdateMouseDelta();

    // === 修正済み：トグル処理は1回だけ ===
    bool toggleKey = keys_[DIK_F1];
    if (allowCameraToggle && cameraToggleKeyEnabled_ && focused && toggleKey && !prevToggleKeyState_) {
        SetCameraControlEnabled(!cameraControlEnabled_);
        justEnteredCameraMode_ = cameraControlEnabled_; // 初回だけtrue

    }
    prevToggleKeyState_ = toggleKey;
}

void Input::SuppressMouseButtonsUntilRelease() {
    ++mouseButtonResetCount_;
    suppressLeftMouse_ = true;
    suppressRightMouse_ = true;
    leftMouseDown_ = prevLeftMouseDown_ = false;
    rightMouseDown_ = prevRightMouseDown_ = false;
}

void Input::SetCameraControlEnabled(bool enabled) {
    if (enabled && !HasFocus()) return;
    if (cameraControlEnabled_ == enabled) return;
    RECT rect{};
    if (enabled && (!GetCaptureRect(rect) || !ClipCursor(&rect))) return;
    cameraControlEnabled_ = enabled;
    wheelSteps_=wheelRemainder_=0;
    firstMouseUpdate_ = true;
    mouseDelta_ = {};
    if (enabled) {
        const POINT center = CaptureCenter(rect);
        SetCursorPos(center.x, center.y);
        prevMousePos_ = center;
        // Balance our ShowCursor calls exactly when releasing control.
        int count;
        do { count = ShowCursor(FALSE); ++cursorHideCalls_; } while (count >= 0);
    } else {
        ClipCursor(nullptr);
        while (cursorHideCalls_ > 0) { ShowCursor(TRUE); --cursorHideCalls_; }
    }
}

bool Input::IsKeyTrigger(BYTE keyCode) const {
    // DirectInput は 0x80 が押下
    return (keys_[keyCode] & kDirectInputKeyDownMask) && !(prevKeys_[keyCode] & kDirectInputKeyDownMask);
}

bool Input::IsKeyPressed(BYTE keyCode) const {
    return (keys_[keyCode] & kDirectInputKeyDownMask) != 0;
}

bool Input::IsKeyReleased(BYTE keyCode) const {
    return !(keys_[keyCode] & kDirectInputKeyDownMask) && (prevKeys_[keyCode] & kDirectInputKeyDownMask);
}

bool Input::IsGamepadButtonPressed(GamepadButton button) const {
    const WORD mask = ToXInputButton(button);
    return gamepadConnected_ && (gamepadState_.Gamepad.wButtons & mask) != 0;
}

bool Input::IsGamepadButtonTrigger(GamepadButton button) const {
    const WORD mask = ToXInputButton(button);
    return gamepadConnected_ &&
        (gamepadState_.Gamepad.wButtons & mask) != 0 &&
        (prevGamepadState_.Gamepad.wButtons & mask) == 0;
}

bool Input::IsGamepadButtonReleased(GamepadButton button) const {
    const WORD mask = ToXInputButton(button);
    return gamepadConnected_ &&
        (gamepadState_.Gamepad.wButtons & mask) == 0 &&
        (prevGamepadState_.Gamepad.wButtons & mask) != 0;
}

float Input::GetLeftStickX() const {
    return gamepadConnected_
        ? NormalizeThumbAxis(gamepadState_.Gamepad.sThumbLX, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE)
        : 0.0f;
}

float Input::GetLeftStickY() const {
    return gamepadConnected_
        ? NormalizeThumbAxis(gamepadState_.Gamepad.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE)
        : 0.0f;
}

bool Input::IsLeftStickUpTrigger(float threshold) const {
    if (!gamepadConnected_) {
        return false;
    }

    const float currentY =
        NormalizeThumbAxis(gamepadState_.Gamepad.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
    const float previousY =
        NormalizeThumbAxis(prevGamepadState_.Gamepad.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
    return currentY > threshold && previousY <= threshold;
}

//
//bool Input::IsKeyPressed(BYTE keyCode) const {
//    return (keys_[keyCode] & kDirectInputKeyDownMask) != 0;
//}
//bool Input::IsKeyReleased(BYTE keyCode) const {
//    return (keys_[keyCode] & kDirectInputKeyDownMask) == 0;
//}

} // namespace yanEngine
