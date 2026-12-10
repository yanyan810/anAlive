#pragma once
#include "LocalLight.h"
#include <array>
#include <cassert>

namespace YanEngine {

enum class MeshBlendMode { None, Normal, Add, Subtract, Multiply, Screen, Count };

inline D3D12_BLEND_DESC MeshBlendDescription(MeshBlendMode mode) {
    struct Factors {
        D3D12_BLEND source;
        D3D12_BLEND destination;
        D3D12_BLEND_OP operation;
    };
    static constexpr std::array<Factors, static_cast<size_t>(MeshBlendMode::Count)> kFactors{{
        {}, // None uses no color or alpha blend factors.
        {D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD},
        {D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD},
        {D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_ONE, D3D12_BLEND_OP_REV_SUBTRACT},
        {D3D12_BLEND_ZERO, D3D12_BLEND_SRC_COLOR, D3D12_BLEND_OP_ADD},
        {D3D12_BLEND_INV_DEST_COLOR, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD},
    }};

    D3D12_BLEND_DESC description{};
    auto& target = description.RenderTarget[0];
    target.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    if (mode == MeshBlendMode::None) return description;
    const auto& factors = kFactors[static_cast<size_t>(mode)];
    target.BlendEnable = TRUE;
    target.SrcBlend = factors.source;
    target.DestBlend = factors.destination;
    target.BlendOp = factors.operation;
    target.SrcBlendAlpha = D3D12_BLEND_ZERO;
    target.DestBlendAlpha = D3D12_BLEND_ONE;
    target.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    return description;
}

inline Microsoft::WRL::ComPtr<ID3D12RootSignature> CreateMeshRootSignature(
    ID3D12Device& device, D3D12_TEXTURE_ADDRESS_MODE textureAddress) {
    D3D12_DESCRIPTOR_RANGE rangeTexture{};
    rangeTexture.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    rangeTexture.NumDescriptors = 1;
    rangeTexture.BaseShaderRegister = 1;
    rangeTexture.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    D3D12_DESCRIPTOR_RANGE rangeEnv{};
    rangeEnv.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    rangeEnv.NumDescriptors = 1;
    rangeEnv.BaseShaderRegister = 2;
    rangeEnv.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    D3D12_DESCRIPTOR_RANGE rangeMask{};
    rangeMask.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    rangeMask.NumDescriptors = 1;
    rangeMask.BaseShaderRegister = 3; // t3
    rangeMask.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    D3D12_ROOT_PARAMETER params[localLighting::kObjectRootIndex + 1]{};

    // b0 material
    params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    params[0].Descriptor.ShaderRegister = 0;

    // b0 vertex transform
    params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
    params[1].Descriptor.ShaderRegister = 0;

    // t1 normal texture
    params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    params[2].DescriptorTable.NumDescriptorRanges = 1;
    params[2].DescriptorTable.pDescriptorRanges = &rangeTexture;

    // b1 directional
    params[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    params[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    params[3].Descriptor.ShaderRegister = 1;

    // b2 camera
    params[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    params[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    params[4].Descriptor.ShaderRegister = 2;

    // b3 point
    params[5].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    params[5].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    params[5].Descriptor.ShaderRegister = 3;

    // b4 spot
    params[6].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    params[6].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    params[6].Descriptor.ShaderRegister = 4;

    // t2 env texture
    params[7].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[7].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    params[7].DescriptorTable.NumDescriptorRanges = 1;
    params[7].DescriptorTable.pDescriptorRanges = &rangeEnv;

    // b5 effect param
    params[8].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    params[8].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    params[8].Descriptor.ShaderRegister = 5;

    // t3 mask texture
    params[9].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[9].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    params[9].DescriptorTable.NumDescriptorRanges = 1;
    params[9].DescriptorTable.pDescriptorRanges = &rangeMask;

    D3D12_DESCRIPTOR_RANGE rangeShadow{};
    rangeShadow.RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    rangeShadow.NumDescriptors=1; rangeShadow.BaseShaderRegister=4;
    rangeShadow.OffsetInDescriptorsFromTableStart=D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
    params[10].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[10].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
    params[10].DescriptorTable.NumDescriptorRanges=1;
    params[10].DescriptorTable.pDescriptorRanges=&rangeShadow;

    auto& localLight = params[localLighting::kObjectRootIndex];
    localLight.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    localLight.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    localLight.Descriptor.ShaderRegister = localLighting::kShaderRegister;

    D3D12_STATIC_SAMPLER_DESC samp{};
    samp.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    samp.AddressU = textureAddress;
    samp.AddressV = textureAddress;
    samp.AddressW = textureAddress;
    samp.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    samp.MaxLOD = D3D12_FLOAT32_MAX;
    samp.ShaderRegister = 0;
    samp.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_STATIC_SAMPLER_DESC samplers[2]{samp,samp};
    samplers[1].Filter=D3D12_FILTER_MIN_MAG_MIP_POINT;
    samplers[1].ShaderRegister=1;
    samplers[1].AddressU=D3D12_TEXTURE_ADDRESS_MODE_BORDER;
    samplers[1].AddressV=D3D12_TEXTURE_ADDRESS_MODE_BORDER;
    samplers[1].AddressW=D3D12_TEXTURE_ADDRESS_MODE_BORDER;
    samplers[1].BorderColor=D3D12_STATIC_BORDER_COLOR_OPAQUE_WHITE;
    D3D12_ROOT_SIGNATURE_DESC desc{};
    desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    desc.NumParameters = _countof(params);
    desc.pParameters = params;
    desc.NumStaticSamplers = _countof(samplers);
    desc.pStaticSamplers = samplers;

    Microsoft::WRL::ComPtr<ID3DBlob> sig;
    Microsoft::WRL::ComPtr<ID3DBlob> err;
    HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err);
    assert(SUCCEEDED(hr));

    Microsoft::WRL::ComPtr<ID3D12RootSignature> signature;
    hr = device.CreateRootSignature(
        0, sig->GetBufferPointer(), sig->GetBufferSize(),
        IID_PPV_ARGS(&signature));
    assert(SUCCEEDED(hr));

    return signature;
}

} // namespace YanEngine
