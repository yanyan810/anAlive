#pragma once

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl.h>
#include"Logger.h"
#include "StringUtility.h"
#include "WinApp.h"
#include <array>
#include <dxcapi.h>
#include <chrono>
#include <stdexcept>
#include <thread>
#include <vector>
#include "MathStruct.h"

namespace yanEngine { class GameApp; }
inline void RunEnemyPlacementEditorTests(yanEngine::GameApp& app);
inline void RunClothRuntimeTests(yanEngine::GameApp& app);

namespace yanEngine {

class DirectXCommon{

public:
	void	Initialize(WinApp* winApp);

	//描画前処理
	void PreDraw(bool clearDepth = true);
	//描画後処理
	void PostDraw();
	void WaitForGPU();
	void CheckDevice();

	// Rendering cannot resume after this failure. Asset-loading fallbacks catch std::exception.
	struct FatalError {};

	~DirectXCommon(); // デストラクタを宣言

	/// <summary>
	/// 指定番号のCPUでスクリプタハンドルを取得する
	/// </summary>
	D3D12_CPU_DESCRIPTOR_HANDLE GetSRVCPUDescriptorHandle(uint32_t index);

	D3D12_CPU_DESCRIPTOR_HANDLE GetRTVCPUDescriptorHandle(uint32_t index);

	D3D12_CPU_DESCRIPTOR_HANDLE GetDSVCPUDescriptorHandle(uint32_t index);

	/// <summary>
	/// 指定番号のGPUでスクリプタハンドルを取得する
	/// </summary>
	D3D12_GPU_DESCRIPTOR_HANDLE GetSRVGPUDescriptorHandle(uint32_t index);

	D3D12_GPU_DESCRIPTOR_HANDLE GetRTVGPUDescriptorHandle(uint32_t index);

	D3D12_GPU_DESCRIPTOR_HANDLE GetDSVGPUDescriptorHandle(uint32_t index);

	/// <summary>
/// SRVディスクリプタヒープをコマンドリストにセットする
/// </summary>
	void SetDescriptorHeaps(ID3D12DescriptorHeap* srvHeap);

	//getter
	ID3D12Device* GetDevice() const { return device_.Get(); }
	ID3D12CommandQueue* GetCommandQueue() const { return commandQueue_.Get(); }
	ID3D12GraphicsCommandList* GetCommandList() const { return commandList_.Get(); }
	ID3D12GraphicsCommandList* GetComputeCommandList() const { return computeCommandList_.Get(); }
	ID3D12Resource* GetDepthStencilResource() const { return depthStencilResource_.Get(); }



	void ReportLiveObjects();

	Microsoft::WRL::ComPtr<IDxcBlob> CompileShader(
		//CompilerするSharderファイルへのパス
		const std::wstring& filePath,
		//Compilerにする使用するProfile
		const wchar_t* profile);

	Microsoft::WRL::ComPtr<ID3D12Resource>CreateBufferResource(size_t sizeInBytes);

	template<class T>
	Microsoft::WRL::ComPtr<ID3D12Resource> CreateMappedBuffer(T*& mapped) {
		auto resource = CreateBufferResource(sizeof(T));
		if (!resource) throw std::runtime_error("Failed to create an upload buffer");

		void* data = nullptr;
		const HRESULT hr = resource->Map(0, nullptr, &data);
		if (FAILED(hr) || !data) {
			CheckDevice();
			throw std::runtime_error("Failed to map an upload buffer");
		}
		mapped = static_cast<T*>(data);
		return resource;
	}
	Microsoft::WRL::ComPtr<ID3D12Resource>CreateTextureResource(const DirectX::TexMetadata& metadata);

	void UploadTextureData(const Microsoft::WRL::ComPtr<ID3D12Resource>& texture, const DirectX::ScratchImage& mipImages);
	void BeginTextureUploadBatch();
	void EndTextureUploadBatch();
	void FlushTextureUploads();
	size_t GetTextureUploadSubmissions() const { return textureUploadSubmissions_; }
	// Nestable, render-thread-only scope. A dedicated list never resets pending draw commands.
	class TextureUploadBatch {
		DirectXCommon* dx_;
	public:
		explicit TextureUploadBatch(DirectXCommon* dx) : dx_(dx) { dx_->BeginTextureUploadBatch(); }
		~TextureUploadBatch() noexcept(false);
		TextureUploadBatch(const TextureUploadBatch&) = delete;
		TextureUploadBatch& operator=(const TextureUploadBatch&) = delete;
	};

	// 現在のFPSを取得
	float GetFPS() const { return fps_; }

	//最大SRV数(最大テクスチャ枚数)
	static const uint32_t kMaxSRVCount;

	// ====== PSO 用 Getter ======
	D3D12_BLEND_DESC GetBlendDesc() const;
	D3D12_RASTERIZER_DESC GetRasterizerDesc() const;
	D3D12_DEPTH_STENCIL_DESC GetDepthStencilDesc() const;

	DXGI_FORMAT GetRTVFormat() const { return rtvDesc_.Format; }
	DXGI_FORMAT GetDSVFormat() const { return dsvDesc_.Format; }

	Microsoft::WRL::ComPtr <ID3D12DescriptorHeap>CreateDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE heapType,
		UINT numDescripters, bool shaderVisible);

	Microsoft::WRL::ComPtr<ID3D12Resource>
		CreateDepthStencilResource(int32_t width, int32_t height);


	/// <summary>
/// 指定番号のCPUでスクリプタハンドルを取得する
/// </summary>
	static	D3D12_CPU_DESCRIPTOR_HANDLE GetCPUDescriptorHandle(const Microsoft::WRL::ComPtr < ID3D12DescriptorHeap>& descriptorHeap, uint32_t descriporSize, uint32_t index);

	/// <summary>
	/// 指定番号のGPUでスクリプタハンドルを取得する
	/// </summary>
	static	D3D12_GPU_DESCRIPTOR_HANDLE GetGPUDescriptorHandle(const Microsoft::WRL::ComPtr < ID3D12DescriptorHeap>& descriptorHeap, uint32_t descriporSize, uint32_t index);

	//===========================
	//レンダー用
	//===========================

	//RenderTextureの関数
	Microsoft::WRL::ComPtr<ID3D12Resource> CreateRenderTextureResource(
		uint32_t width,
		uint32_t height,
		DXGI_FORMAT format,
		const Vector4& clearColor
	);

	// RenderTexture用RTVの作成
	void CreateRenderTextureRTV(
		ID3D12Resource* resource,
		uint32_t rtvIndex,
		DXGI_FORMAT format);

	// RenderTextureをPostEffect用に設定（DSVなし、クリアなし）
	void PreDrawPostEffectBuffer(uint32_t rtvIndex);
	void PreDrawPostEffectBuffer(uint32_t rtvIndex, const Vector4& clearColor);

	// BackBufferをPostEffect用に設定（DSVなし）
	void SetBackBufferRenderTargetForPostEffect();

	void PreDrawRenderTexture(uint32_t rtvIndex, const Vector4& clearColor);
	void PreDrawRenderTextureNoDepthClear(uint32_t rtvIndex, const Vector4& clearColor);
	void SetBackBufferRenderTarget();

	// RenderTexture用DSVの作成
	void TransitionResource(
		ID3D12Resource* resource,
		D3D12_RESOURCE_STATES before,
		D3D12_RESOURCE_STATES after);

private:

    friend void ::RunEnemyPlacementEditorTests(GameApp& app);

	void CheckGpuResult(HRESULT hr, const char* operation);
	[[noreturn]] void FailGpu(HRESULT hr, HRESULT reason, const char* operation);
	bool gpuFailed_ = false;
	bool deviceRemoved_ = false;

	void DeviceInitialize();
	void CommandInitialize();
	void SwapChainSpawn();
	void DepthBufferSpawn();
	void DethCriptorHeapSpawn();
	void RenderTargetViewInitialize();
	void DepthStencilViewInitialize();
	void FanceInitialize();
	void ViewPortInitialize();
	void SizeringInitialize();
	void DXCCompilerSpawn();   // ★正しい綴り（リンクエラー側）
	void DXCCompilierSpawn();  // ★今あるやつ（残す）
	//void ImGuiInitialize();

	//FPS固定初期化
	void InitializeFixFPS();
	//FPS固定更新
	void UpdateFixFPS();


private:

#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
	friend void ::RunClothRuntimeTests(GameApp& app);
#endif

	//WindowsApi
	WinApp* winApp_ = nullptr;

	//DXGIファクトリーの生成
	Microsoft::WRL::ComPtr<IDXGIFactory7> dxgiFactory_;
	Microsoft::WRL::ComPtr<ID3D12Device> device_;

	//コマンド関連の変数
	Microsoft::WRL::ComPtr < ID3D12CommandQueue> commandQueue_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList_ = nullptr;
	Microsoft::WRL::ComPtr < ID3D12CommandAllocator> commandAllocator_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> textureUploadList_;
	Microsoft::WRL::ComPtr<ID3D12CommandAllocator> textureUploadAllocator_;
	std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> textureUploadStaging_;
	size_t textureUploadBytes_=0,textureUploadSubmissions_=0;
	int32_t textureUploadBatchDepth_ =0;

	Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> computeCommandList_ = nullptr;
	Microsoft::WRL::ComPtr < ID3D12CommandAllocator> computeCommandAllocator_ = nullptr;

	//スワップチェーン
	Microsoft::WRL::ComPtr <IDXGISwapChain4> swapChain_ = nullptr;
	DXGI_SWAP_CHAIN_DESC1 swapChainDesc_;
	//スワップチェーンリソース
	std::array<Microsoft::WRL::ComPtr < ID3D12Resource>, 2 > swapChainResources_;

	//各種デスクリプタヒープの生成
	uint32_t descriptorSizeRTV_;
	uint32_t descriptorSizeDSV_;

	//アインドバッファの生成
	Microsoft::WRL::ComPtr<ID3D12Resource> depthStencilResource_;
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> dsvDescriptorHeap_;

	//RTV用のヒープでディスクリプタの数は2。RTVはshader内で触るものではないので、ShaderVisibleはfalse
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtvDescriptorHeap_;
	//SRV用のヒープでディスクリプタの数は128。SRVはShader内で触るものなので、ShaderVisibleはtrue

	//DSVの設定
	D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc_{};
	D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle_;

	//設定するRTV
	D3D12_RENDER_TARGET_VIEW_DESC rtvDesc_{};
	std::array<D3D12_CPU_DESCRIPTOR_HANDLE, 2> rtvHandles_;

	//フェンスの設定
	Microsoft::WRL::ComPtr < ID3D12Fence> fence_ = nullptr;
	UINT64 fenceValue_ = 0;
	HANDLE fenceEvent_ = CreateEvent(nullptr, FALSE, FALSE, nullptr);

	//ビューポート
	D3D12_VIEWPORT viewport_{};

	//シザー
	D3D12_RECT scissorRect_{};

	//DXCの初期化
	IDxcUtils* dxcUtils_ = nullptr;
	IDxcCompiler3* dxcCompiler_ = nullptr;
	IDxcIncludeHandler* includeHandler_ = nullptr;

	//記録時間
	std::chrono::steady_clock::time_point reference_;

	// 現在のFPS
	float fps_ = 0.0f;

};

} // namespace yanEngine
