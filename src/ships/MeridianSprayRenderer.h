#pragma once
// Draws WakeSim droplets (src/Shaders/Spray.hlsl). One upload buffer is enough
// because main.cpp waits for the GPU every frame.
#include "MeridianWake.h"
#include <windows.h>
#include <d3d12.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <cstring>
#include <stdexcept>
#include "../ShaderLoader.h"

namespace meridian {
class SprayRenderer {
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> pso_;
    Microsoft::WRL::ComPtr<ID3D12Resource> buffer_;
    SprayInstance* mapped_ = nullptr;
    struct Constants { float viewProj[16], camRight[4], camUp[4], light[4]; };
    static void Check(HRESULT h, const char* what) {
        if (FAILED(h)) throw std::runtime_error(std::string("MERIDIAN spray: ") + what);
    }
public:
    void Initialize(ID3D12Device* device, const D3D12_GRAPHICS_PIPELINE_STATE_DESC& oceanDesc) {
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[0].Constants.ShaderRegister = 0;
        params[0].Constants.Num32BitValues = sizeof(Constants) / 4;
        params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
        params[1].Descriptor.ShaderRegister = 0;
        params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
        D3D12_ROOT_SIGNATURE_DESC sig{};
        sig.NumParameters = 2; sig.pParameters = params;
        Microsoft::WRL::ComPtr<ID3DBlob> code, error;
        Check(D3D12SerializeRootSignature(&sig, D3D_ROOT_SIGNATURE_VERSION_1, &code, &error), "serialize root");
        Check(device->CreateRootSignature(0, code->GetBufferPointer(), code->GetBufferSize(),
              IID_PPV_ARGS(&root_)), "create root");

        auto vs = dogshaders::Compile(L"Spray.hlsl", "VSMain", "vs_5_0");
        auto ps = dogshaders::Compile(L"Spray.hlsl", "PSMain", "ps_5_0");
        auto desc = oceanDesc;
        desc.pRootSignature = root_.Get();
        desc.InputLayout = { nullptr, 0 };
        desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
        desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
        desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;   // test only
        auto& blend = desc.BlendState.RenderTarget[0];
        blend.BlendEnable = TRUE;
        blend.SrcBlend = D3D12_BLEND_SRC_ALPHA; blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        blend.BlendOp = D3D12_BLEND_OP_ADD;
        blend.SrcBlendAlpha = D3D12_BLEND_ONE; blend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
        blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        Check(device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pso_)), "create pipeline");

        D3D12_HEAP_PROPERTIES heap{}; heap.Type = D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC rd{};
        rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        rd.Width = kSprayMax * sizeof(SprayInstance);
        rd.Height = 1; rd.DepthOrArraySize = 1; rd.MipLevels = 1; rd.SampleDesc.Count = 1;
        rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        Check(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &rd,
              D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&buffer_)), "create buffer");
        D3D12_RANGE none{ 0, 0 };
        void* p = nullptr;
        Check(buffer_->Map(0, &none, &p), "map buffer");
        mapped_ = static_cast<SprayInstance*>(p);
    }

    void Draw(ID3D12GraphicsCommandList* cmd, const WakeSim& wake,
              const DirectX::XMMATRIX& cameraRelativeVP, DirectX::FXMVECTOR right,
              DirectX::FXMVECTOR up, double camX, double camY, double camZ) {
        if (!mapped_) return;
        const int count = wake.FillSpray(mapped_, camX, camY, camZ);
        if (count <= 0) return;
        Constants c{};
        DirectX::XMStoreFloat4x4(reinterpret_cast<DirectX::XMFLOAT4X4*>(c.viewProj), cameraRelativeVP);
        DirectX::XMStoreFloat4(reinterpret_cast<DirectX::XMFLOAT4*>(c.camRight), right);
        DirectX::XMStoreFloat4(reinterpret_cast<DirectX::XMFLOAT4*>(c.camUp), up);
        c.light[0] = 0.86f; c.light[1] = 0.90f; c.light[2] = 0.93f; c.light[3] = 1.f;
        cmd->SetPipelineState(pso_.Get());
        cmd->SetGraphicsRootSignature(root_.Get());
        cmd->SetGraphicsRoot32BitConstants(0, sizeof(Constants) / 4, &c, 0);
        cmd->SetGraphicsRootShaderResourceView(1, buffer_->GetGPUVirtualAddress());
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->DrawInstanced(6, UINT(count), 0, 0);
    }
};
}
