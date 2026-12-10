#include "Object3dCommon.h"
#include <cstdint>

namespace yanEngine {

void Object3dCommon::Initialize(DirectXCommon* dxCommon) {
	// 初期化処理

	dx_ = dxCommon;
    disabledLocalLight_.Initialize(*dx_);

    CreateGraphicsPipelineState();
    CreateEnvMapGraphicsPipelineState();
    CreateOutlineGraphicsPipelineState();

}

void Object3dCommon::CreateRootSignature() {
    rootSignature_ = CreateMeshRootSignature(*dx_->GetDevice(), D3D12_TEXTURE_ADDRESS_MODE_WRAP);
}

void Object3dCommon::CreateGraphicsPipelineState() {

    CreateRootSignature();

    // === Shaders ===
    Microsoft::WRL::ComPtr<IDxcBlob> vs = dx_->CompileShader(L"resources/shaders/Object3D.VS.hlsl", L"vs_6_0");
    Microsoft::WRL::ComPtr<IDxcBlob> ps = dx_->CompileShader(L"resources/shaders/Object3D.PS.hlsl", L"ps_6_0");

    for (int32_t i = 0; i < static_cast<int>(BlendMode::Count); ++i) {
        BlendMode mode = static_cast<BlendMode>(i);

        // === Blend ===
        const auto blend = MeshBlendDescription(mode);

        // === Rasterizer ===
        D3D12_RASTERIZER_DESC rast{};
        rast.CullMode = D3D12_CULL_MODE_NONE;
        rast.FillMode = D3D12_FILL_MODE_SOLID;

        // === Depth/Stencil ===
        D3D12_DEPTH_STENCIL_DESC ds{};
        ds.DepthEnable = TRUE;                    // 必要に応じて FALSE（UI最前面に）でもOK
        ds.DepthWriteMask = (mode == BlendMode::None || mode == BlendMode::Normal) ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
        ds.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;

        // === PSO ===
        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
        psoDesc.pRootSignature = rootSignature_.Get();
        psoDesc.InputLayout = inputLayout_;
        psoDesc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
        psoDesc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
        psoDesc.BlendState = blend;
        psoDesc.RasterizerState = rast;
        psoDesc.DepthStencilState = ds;
        psoDesc.NumRenderTargets = 1;
        psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;

        HRESULT hr = dx_->GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&pso_[i]));
        if (FAILED(hr)) {
            OutputDebugStringA("[PSO] CreateGraphicsPipelineState FAILED\n");
            dx_->ReportLiveObjects(); // 任意
            assert(false);
        }
        assert(SUCCEEDED(hr));
    }
}

void Object3dCommon::SetGraphicsPipelineState(BlendMode mode) {
    auto* cmd = dx_->GetCommandList();

    // ルートシグネチャ
    cmd->SetGraphicsRootSignature(rootSignature_.Get());
    // グラフィックスパイプラインステート（PSO）
    const int idx = static_cast<int>(mode);
    cmd->SetPipelineState(pso_[idx].Get());
    // プリミティブトポロジ（スプライトは三角形リスト）
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}


//環境マップ用
void Object3dCommon::CreateEnvMapGraphicsPipelineState() {

    // RootSignature は共通
    if (!rootSignature_) {
        CreateRootSignature();
    }

    Microsoft::WRL::ComPtr<IDxcBlob> vs =
        dx_->CompileShader(L"resources/shaders/Object3D.VS.hlsl", L"vs_6_0");

    Microsoft::WRL::ComPtr<IDxcBlob> ps =
        dx_->CompileShader(L"resources/shaders/Object3dEnvMap.PS.hlsl", L"ps_6_0");

    for (int32_t i = 0; i < static_cast<int>(BlendMode::Count); ++i) {
        BlendMode mode = static_cast<BlendMode>(i);

        const auto blend = MeshBlendDescription(mode);

        D3D12_RASTERIZER_DESC rast{};
        rast.CullMode = D3D12_CULL_MODE_NONE;
        rast.FillMode = D3D12_FILL_MODE_SOLID;

        D3D12_DEPTH_STENCIL_DESC ds{};
        ds.DepthEnable = TRUE;
        ds.DepthWriteMask = (mode == BlendMode::None || mode == BlendMode::Normal) ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
        ds.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;

        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
        psoDesc.pRootSignature = rootSignature_.Get();
        psoDesc.InputLayout = inputLayout_;
        psoDesc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
        psoDesc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
        psoDesc.BlendState = blend;
        psoDesc.RasterizerState = rast;
        psoDesc.DepthStencilState = ds;
        psoDesc.NumRenderTargets = 1;
        psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        psoDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

        HRESULT hr = dx_->GetDevice()->CreateGraphicsPipelineState(
            &psoDesc, IID_PPV_ARGS(&envMapPso_[i]));
        assert(SUCCEEDED(hr));
    }
}

void Object3dCommon::SetGraphicsPipelineStateEnvMap(BlendMode mode) {
    auto* cmd = dx_->GetCommandList();
    cmd->SetGraphicsRootSignature(rootSignature_.Get());
    const int idx = static_cast<int>(mode);
    cmd->SetPipelineState(envMapPso_[idx].Get());
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

void Object3dCommon::CreateOutlineGraphicsPipelineState() {
    if (!rootSignature_) {
        CreateRootSignature();
    }

    Microsoft::WRL::ComPtr<IDxcBlob> vs = dx_->CompileShader(L"resources/shaders/Object3dOutline.VS.hlsl", L"vs_6_0");
    Microsoft::WRL::ComPtr<IDxcBlob> ps = dx_->CompileShader(L"resources/shaders/Object3dOutline.PS.hlsl", L"ps_6_0");

    D3D12_BLEND_DESC blend{};
    blend.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    blend.RenderTarget[0].BlendEnable = TRUE;
    blend.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
    blend.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
    blend.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ZERO;
    blend.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
    blend.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ONE;

    D3D12_RASTERIZER_DESC rast{};
    rast.CullMode = D3D12_CULL_MODE_FRONT; // ★裏面だけを描画（インバースハル）
    rast.FillMode = D3D12_FILL_MODE_SOLID;

    D3D12_DEPTH_STENCIL_DESC ds{};
    ds.DepthEnable = TRUE;
    ds.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    ds.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;

    D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
    psoDesc.pRootSignature = rootSignature_.Get();
    psoDesc.InputLayout = inputLayout_;
    psoDesc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
    psoDesc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
    psoDesc.BlendState = blend;
    psoDesc.RasterizerState = rast;
    psoDesc.DepthStencilState = ds;
    psoDesc.NumRenderTargets = 1;
    psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    psoDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
    psoDesc.SampleDesc.Count = 1;
    psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
    psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

    HRESULT hr = dx_->GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&outlinePso_));
    assert(SUCCEEDED(hr));
}

void Object3dCommon::SetGraphicsPipelineStateOutline() {
    auto* cmd = dx_->GetCommandList();
    cmd->SetGraphicsRootSignature(rootSignature_.Get());
    cmd->SetPipelineState(outlinePso_.Get());
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

} // namespace yanEngine
