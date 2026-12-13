#pragma once
#include "MeridianMesh.h"
#include "MeridianWake.h"
#include <windows.h>
#include <d3d12.h>
#include "../ShaderLoader.h"
#include <DirectXMath.h>
#include <wrl/client.h>
#include <cstring>
#include <iostream>

namespace meridian {
using Microsoft::WRL::ComPtr;
using namespace DirectX;
class Renderer {
    ComPtr<ID3D12RootSignature> root_;
    ComPtr<ID3D12PipelineState> pso_;
    ComPtr<ID3D12Resource> vb_;
    D3D12_VERTEX_BUFFER_VIEW vbView_{};
    ComPtr<ID3D12Resource> wetBuffer_;          // b1: wet-hull heights, rewritten each frame
    void* wetMapped_=nullptr;                   // one copy: main.cpp waits for the GPU each frame
    uint32_t vertices_=0, parts_=0;
    float waterline_=8.2f;
    static void Check(HRESULT h,const char* operation) {
        if(FAILED(h))throw std::runtime_error(std::string("MERIDIAN: ")+operation);
    }
public:
    bool Ready() const noexcept {return vertices_>0;}
    uint32_t VertexCount() const noexcept{return vertices_;}
    uint32_t PartCount() const noexcept{return parts_;}
    float Waterline() const noexcept{return waterline_;}
    void Initialize(ID3D12Device* device,
        const D3D12_GRAPHICS_PIPELINE_STATE_DESC& oceanDesc,
        const std::filesystem::path& file) {
        if(!std::filesystem::exists(file)){
            std::cerr<<"[MERIDIAN] Ship asset not found: "<<file.string()<<"\n";
            return;
        }
        const Mesh asset=Load(file);
        waterline_=asset.referenceWaterline;
        parts_=static_cast<uint32_t>(asset.parts.size());
        vertices_=static_cast<uint32_t>(asset.vertices.size());
        const uint64_t bytes=uint64_t(vertices_)*sizeof(Vertex);

        D3D12_HEAP_PROPERTIES hp{};
        hp.Type=D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC rd{};
        rd.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        rd.Width=bytes;
        rd.Height=1;
        rd.DepthOrArraySize=1;
        rd.MipLevels=1;
        rd.SampleDesc.Count=1;
        rd.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        Check(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&rd,
              D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&vb_)),
              "Create ship vertex buffer");
        void* mapped=nullptr;
        D3D12_RANGE noRead{0,0};
        Check(vb_->Map(0,&noRead,&mapped),"Map ship mesh");
        std::memcpy(mapped,asset.vertices.data(),size_t(bytes));
        vb_->Unmap(0,nullptr);
        vbView_={vb_->GetGPUVirtualAddress(),UINT(bytes),UINT(sizeof(Vertex))};

        rd.Width=(sizeof(HullWetCB)+255)&~uint64_t(255);
        Check(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&rd,
              D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&wetBuffer_)),
              "Create wet hull buffer");
        Check(wetBuffer_->Map(0,&noRead,&wetMapped_),"Map wet hull buffer");

        // HLSL source: src/Shaders/Meridian.hlsl
        // Shader compilation uses the shared executable-relative source loader.
        auto vs=dogshaders::Compile(L"Meridian.hlsl","VSMain","vs_5_0");
        auto ps=dogshaders::Compile(L"Meridian.hlsl","PSMain","ps_5_0");
        D3D12_ROOT_PARAMETER param[2]{};
        param[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        param[0].Constants.ShaderRegister=0;
        param[0].Constants.Num32BitValues=32;
        param[0].ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
        param[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;
        param[1].Descriptor.ShaderRegister=1;
        param[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC sig{};
        sig.NumParameters=2;sig.pParameters=param;
        sig.Flags=D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        ComPtr<ID3DBlob> sigCode,sigError;
        Check(D3D12SerializeRootSignature(&sig,D3D_ROOT_SIGNATURE_VERSION_1,
              &sigCode,&sigError),"Serialize ship root");
        Check(device->CreateRootSignature(0,sigCode->GetBufferPointer(),
              sigCode->GetBufferSize(),IID_PPV_ARGS(&root_)),"Create ship root");

        D3D12_INPUT_ELEMENT_DESC layout[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,
             D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,
             D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,24,
             D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}};
        auto desc=oceanDesc;
        desc.pRootSignature=root_.Get();
        desc.InputLayout={layout,3};
        desc.VS={vs->GetBufferPointer(),vs->GetBufferSize()};
        desc.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
        desc.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        Check(device->CreateGraphicsPipelineState(&desc,IID_PPV_ARGS(&pso_)),
              "Create ship pipeline");
        std::cout<<"[MERIDIAN] Ready: "<<parts_<<" independently identified components, "
                 <<vertices_<<" vertices, reference waterline "<<waterline_
                 <<" m; source "<<file.string()<<"\n";
    }

    void Draw(ID3D12GraphicsCommandList* cmd,
              const XMMATRIX& cameraRelativeVP,
              double camX,double camY,double camZ,
              const FloatState& state,
              const HullWetCB& wet) const {
        if(!Ready())return;
        std::memcpy(wetMapped_,&wet,sizeof(wet));
        const auto rotation=XMMatrixRotationZ(float(state.roll))
                          * XMMatrixRotationX(float(state.pitch))
                          * XMMatrixRotationY(float(state.headingRad));
        const auto model=XMMatrixTranslation(0,-waterline_,0)*rotation
                   * XMMatrixTranslation(float(state.x),float(state.heave),float(state.z));
        XMFLOAT4X4 mvp{},normal{};
        XMStoreFloat4x4(&mvp,model*
            XMMatrixTranslation(float(-camX),float(-camY),float(-camZ))*cameraRelativeVP);
        XMStoreFloat4x4(&normal,rotation);
        cmd->SetPipelineState(pso_.Get());
        cmd->SetGraphicsRootSignature(root_.Get());
        cmd->SetGraphicsRoot32BitConstants(0,16,&mvp,0);
        cmd->SetGraphicsRoot32BitConstants(0,16,&normal,16);
        cmd->SetGraphicsRootConstantBufferView(1,wetBuffer_->GetGPUVirtualAddress());
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->IASetVertexBuffers(0,1,&vbView_);
        cmd->DrawInstanced(vertices_,1,0,0);
    }
};
}
