#include "WinApp.h"

#pragma comment(lib,"winmm.lib")



extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace yanEngine {

bool WinApp::ProcessMessage() {

	MSG msg{};

	while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
        // Tab belongs to the settings menu, including when an editor has keyboard focus.
        if (msg.hwnd == hwnd && msg.wParam == VK_TAB &&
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
        if (closeGuard_ && !closeGuard_()) return 0;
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
	wc.lpfnWndProc = WindowProc;

	//ウィンドウクラス名
	wc.lpszClassName = L"CG2WindowClass";

	//インスタンスハンドル
	wc.hInstance = GetModuleHandle(nullptr);

	//カーソル
	wc.hCursor = LoadCursor(nullptr, IDC_ARROW);

	//ウィンドウクラスを登録する
	RegisterClass(&wc);

	RECT wrc = { 0, 0, kClientWidth, kClientHeight };

	//クライアント領域をもとに実際のサイズにwcrを変更してもらう
	AdjustWindowRect(&wrc, WS_OVERLAPPEDWINDOW, FALSE);

	 hwnd = CreateWindow(
		wc.lpszClassName, //ウィンドウクラス名
		L"アンアライブ", //ウィンドウ名
		WS_OVERLAPPEDWINDOW, //ウィンドウスタイル
		CW_USEDEFAULT, //x座標
		CW_USEDEFAULT, //y座標
		wrc.right - wrc.left, //幅
		wrc.bottom - wrc.top, //高さ
		nullptr, //親ウィンドウハンドル
		nullptr, //メニューハンドル
		wc.hInstance, //インスタンスハンドル
		nullptr); //オプション

	//ウィンドウを表示する
	ShowWindow(hwnd, SW_SHOW);


}

void WinApp::Update() {



}

void WinApp::Finalize() {
    closeGuard_={};

	CloseWindow(hwnd);
	CoUninitialize();
}

} // namespace yanEngine
