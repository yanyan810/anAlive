#include "WinApp.h"

#pragma comment(lib,"winmm.lib")



extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace yanEngine {

bool WinApp::ProcessMessage() {

	MSG msg{};

	while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
        // Observe, but still dispatch the event so editor scrolling keeps working.
        if (msg.hwnd==hwnd_ && msg.message==WM_MOUSEWHEEL)
            wheelDelta_+=GET_WHEEL_DELTA_WPARAM(msg.wParam);
        // Tab belongs to the settings menu, including when an editor has keyboard focus.
        if (msg.hwnd == hwnd_ && msg.wParam == VK_TAB &&
            (msg.message == WM_KEYDOWN || msg.message == WM_KEYUP)) {
            if (msg.message == WM_KEYDOWN && (msg.lParam & (1L << 30)) == 0) {
                settingsTogglePending_ = !settingsTogglePending_;
            }
            continue;
        }
		TranslateMessage(&msg);
		DispatchMessage(&msg);

		if (msg.message == WM_QUIT) {
			return true;
		}
	}

	return false;

}

bool WinApp::ConsumeSettingsToggle() {
    const bool pending = settingsTogglePending_;
    settingsTogglePending_ = false;
    return pending;
}

// ウィンドウプロシーシャ
LRESULT CALLBACK WinApp::WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
	if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam)) {
		return true;
	}

	//メッセージに応じてゲーム固有の処理を行う
	switch (msg) {
    case WM_CLOSE:
        if (sCloseGuard_ && !sCloseGuard_()) return 0;
        break;
		//ウィンドウが破棄された
	case WM_DESTROY:
		//OSに対して、アプリの終了を伝える
		PostQuitMessage(0);
		return 0;
	}

	//標準のメッセージ処理を行う
	return DefWindowProc(hwnd, msg, wparam, lparam);


}

void WinApp::Initialize() {


	//システムタイマーの分解能を上げる
	timeBeginPeriod(1);

	HRESULT hr = CoInitializeEx(0, COINIT_MULTITHREADED);

	//ウィンドプロシージャ
	wc_.lpfnWndProc = WindowProc;

	//ウィンドウクラス名
	wc_.lpszClassName = L"CG2WindowClass";

	//インスタンスハンドル
	wc_.hInstance = GetModuleHandle(nullptr);

	//カーソル
	wc_.hCursor = LoadCursor(nullptr, IDC_ARROW);

	//ウィンドウクラスを登録する
	RegisterClass(&wc_);

	RECT wrc = { 0, 0, kClientWidth, kClientHeight };

	//クライアント領域をもとに実際のサイズにwcrを変更してもらう
	AdjustWindowRect(&wrc, WS_OVERLAPPEDWINDOW, FALSE);

	 hwnd_ = CreateWindow(
		wc_.lpszClassName, //ウィンドウクラス名
		L"アンアライブ", //ウィンドウ名
		WS_OVERLAPPEDWINDOW, //ウィンドウスタイル
		CW_USEDEFAULT, //x座標
		CW_USEDEFAULT, //y座標
		wrc.right - wrc.left, //幅
		wrc.bottom - wrc.top, //高さ
		nullptr, //親ウィンドウハンドル
		nullptr, //メニューハンドル
		wc_.hInstance, //インスタンスハンドル
		nullptr); //オプション

	//ウィンドウを表示する
	ShowWindow(hwnd_, SW_SHOW);


}

void WinApp::Update() {



}

void WinApp::Finalize() {
    sCloseGuard_={};

	CloseWindow(hwnd_);
	CoUninitialize();
}

} // namespace yanEngine
