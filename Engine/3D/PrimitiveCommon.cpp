#include "PrimitiveCommon.h"
#include <cstdint>
#include "LocalLight.h"

namespace yanEngine {

void PrimitiveCommon::Initialize(DirectXCommon* dxCommon) {
    // 初期化処理

    dx_ = dxCommon;

    CreateGraphicsPipelineState();
    CreateEnvMapGraphicsPipelineState();

}

void PrimitiveCommon::CreateRootSignature() {
    rootSignature_ = CreateMeshRootSignature(*dx_->GetDevice(), D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
}

void PrimitiveCommon::CreateGraphicsPipelineState() {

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
        ds.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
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

void PrimitiveCommon::SetGraphicsPipelineState(BlendMode mode) {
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
void PrimitiveCommon::CreateEnvMapGraphicsPipelineState() {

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
        ds.DepthWriteMask = (mode == BlendMode::None) ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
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

void PrimitiveCommon::SetGraphicsPipelineStateEnvMap(BlendMode mode) {
    auto* cmd = dx_->GetCommandList();

    cmd->SetGraphicsRootSignature(rootSignature_.Get());
    const int idx = static_cast<int>(mode);
    cmd->SetPipelineState(envMapPso_[idx].Get());
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

} // namespace yanEngine
