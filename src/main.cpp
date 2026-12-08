#include <windows.h>
#include <windowsx.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <d3dcompiler.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include "ocean/OceanCPU.h"
#include "JetShowcase.h"
#include "JetEngineAudio.h"

using Microsoft::WRL::ComPtr;
using namespace DirectX;

static constexpr UINT kWidth = 1280;
static constexpr UINT kHeight = 720;
static constexpr UINT kFrameCount = 2;
static constexpr UINT kMaxTiles = 8192;
static constexpr UINT kMaxHudVerts = 32768;

struct HudVertex {
    float x, y;
    float r, g, b, a;
};

static const char* kHudShaderSource = R"(
struct VSIn {
    float2 pos   : POSITION;
    float4 color : COLOR;
};
struct PSIn {
    float4 pos   : SV_POSITION;
    float4 color : COLOR;
};
PSIn VSMain(VSIn input) {
    PSIn o;
    o.pos = float4(input.pos, 0.0f, 1.0f);
    o.color = input.color;
    return o;
}
float4 PSMain(PSIn input) : SV_TARGET {
    return input.color;
}
)";

// Minimal 5x7 uppercase/numeric bitmap font (each row is 5 bits, MSB on left)
static const uint8_t* GetGlyph5x7(char c) {
    static const uint8_t kBlank[7] = {0,0,0,0,0,0,0};
    static const uint8_t kDigits[10][7] = {
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, // 0
        {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, // 1
        {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, // 2
        {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}, // 3
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, // 4
        {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, // 5
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, // 6
        {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, // 7
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, // 8
        {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, // 9
    };
    static const uint8_t kLetters[26][7] = {
        {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, // A
        {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, // B
        {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, // C
        {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, // D
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, // E
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, // F
        {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, // G
        {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, // H
        {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, // I
        {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, // J
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, // K
        {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, // L
        {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, // M
        {0x11,0x19,0x15,0x13,0x11,0x11,0x11}, // N
        {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, // O
        {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, // P
        {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, // Q
        {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, // R
        {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, // S
        {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, // T
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, // U
        {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, // V
        {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, // W
        {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, // X
        {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, // Y
        {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, // Z
    };
    static const uint8_t kColon[7]  = {0x00,0x04,0x04,0x00,0x04,0x04,0x00};
    static const uint8_t kDot[7]    = {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C};
    static const uint8_t kDash[7]   = {0x00,0x00,0x00,0x1F,0x00,0x00,0x00};
    static const uint8_t kSlash[7]  = {0x01,0x02,0x02,0x04,0x08,0x08,0x10};
    static const uint8_t kComma[7]  = {0x00,0x00,0x00,0x00,0x04,0x04,0x08};
    static const uint8_t kLParen[7] = {0x02,0x04,0x08,0x08,0x08,0x04,0x02};
    static const uint8_t kRParen[7] = {0x08,0x04,0x02,0x02,0x02,0x04,0x08};

    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    if (c >= '0' && c <= '9') return kDigits[c - '0'];
    if (c >= 'A' && c <= 'Z') return kLetters[c - 'A'];
    switch (c) {
        case ':': return kColon;
        case '.': return kDot;
        case '-': return kDash;
        case '/': return kSlash;
        case ',': return kComma;
        case '(': return kLParen;
        case ')': return kRParen;
        default:  return kBlank;
    }
}

static void PushHudQuad(std::vector<HudVertex>& verts, float x, float y, float w, float h,
                        float r, float g, float b, float a) {
    if (verts.size() + 6 > kMaxHudVerts) return;
    const float x0 = (x / kWidth) * 2.0f - 1.0f;
    const float y0 = 1.0f - (y / kHeight) * 2.0f;
    const float x1 = ((x + w) / kWidth) * 2.0f - 1.0f;
    const float y1 = 1.0f - ((y + h) / kHeight) * 2.0f;
    verts.push_back({ x0, y0, r, g, b, a });
    verts.push_back({ x1, y0, r, g, b, a });
    verts.push_back({ x1, y1, r, g, b, a });
    verts.push_back({ x0, y0, r, g, b, a });
    verts.push_back({ x1, y1, r, g, b, a });
    verts.push_back({ x0, y1, r, g, b, a });
}

static void PushHudText(std::vector<HudVertex>& verts, float x, float y, float scale,
                        const std::string& text, float r, float g, float b, float a = 1.0f) {
    float cursorX = x;
    for (char c : text) {
        const uint8_t* glyph = GetGlyph5x7(c);
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if (glyph[row] & (1 << (4 - col))) {
                    PushHudQuad(verts, cursorX + col * scale, y + row * scale, scale, scale, r, g, b, a);
                }
            }
        }
        cursorX += 6.0f * scale;
    }
}

struct InputState {
    bool rmbDown = false;
    int lastMouseX = 0;
    int lastMouseY = 0;
    float mouseDeltaX = 0.0f;
    float mouseDeltaY = 0.0f;
    float baseSpeed = 120.0f;
    bool vsync = true;
};

static InputState gInput;

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                PostQuitMessage(0);
                return 0;
            }
            if (wParam == 'V' && !(lParam & (1 << 30))) {
                gInput.vsync = !gInput.vsync;
                return 0;
            }
            break;
        case WM_RBUTTONDOWN:
            gInput.rmbDown = true;
            gInput.lastMouseX = GET_X_LPARAM(lParam);
            gInput.lastMouseY = GET_Y_LPARAM(lParam);
            SetCapture(hwnd);
            return 0;
        case WM_RBUTTONUP:
            gInput.rmbDown = false;
            ReleaseCapture();
            return 0;
        case WM_MOUSEMOVE:
            if (gInput.rmbDown) {
                int mx = GET_X_LPARAM(lParam);
                int my = GET_Y_LPARAM(lParam);
                gInput.mouseDeltaX += static_cast<float>(mx - gInput.lastMouseX);
                gInput.mouseDeltaY += static_cast<float>(my - gInput.lastMouseY);
                gInput.lastMouseX = mx;
                gInput.lastMouseY = my;
            }
            return 0;
        case WM_MOUSEWHEEL: {
            const float notches = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / WHEEL_DELTA;
            gInput.baseSpeed = std::clamp(gInput.baseSpeed * std::pow(1.25f, notches), 10.0f, 5000.0f);
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void CheckHR(HRESULT hr, const char* step) {
    if (FAILED(hr)) {
        std::cerr << "[DX12 Error] " << step << " (HRESULT 0x" << std::hex << hr << ")\n";
        std::exit(-1);
    }
}

static std::vector<uint8_t> LoadBinary(const char* path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        std::cerr << "[Error] Failed to open shader: " << path << "\n";
        std::exit(-1);
    }
    const std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> data(static_cast<size_t>(size));
    file.read(reinterpret_cast<char*>(data.data()), size);
    return data;
}

static ComPtr<ID3D12Resource> CreateUploadBuffer(ID3D12Device* device, UINT64 sizeBytes) {
    D3D12_HEAP_PROPERTIES heapProps{};
    heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;

    D3D12_RESOURCE_DESC resDesc{};
    resDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    resDesc.Width = sizeBytes;
    resDesc.Height = 1;
    resDesc.DepthOrArraySize = 1;
    resDesc.MipLevels = 1;
    resDesc.SampleDesc.Count = 1;
    resDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    ComPtr<ID3D12Resource> buf;
    CheckHR(device->CreateCommittedResource(
        &heapProps, D3D12_HEAP_FLAG_NONE, &resDesc,
        D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&buf)), "CreateUploadBuffer");
    return buf;
}

int main() {
    HINSTANCE hInstance = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"DogfightWindowClass";
    RegisterClassExW(&wc);

    RECT rect{ 0, 0, static_cast<LONG>(kWidth), static_cast<LONG>(kHeight) };
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);

    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"DOGFIGHT - DX12 Infinite Ocean",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left, rect.bottom - rect.top,
        nullptr, nullptr, hInstance, nullptr);
    ShowWindow(hwnd, SW_SHOW);

#if defined(_DEBUG)
    ComPtr<ID3D12Debug> debugController;
    if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController)))) {
        debugController->EnableDebugLayer();
        std::cout << "[DX12] Debug layer enabled.\n";
    }
#endif

    UINT dxgiFactoryFlags = 0;
#if defined(_DEBUG)
    dxgiFactoryFlags |= DXGI_CREATE_FACTORY_DEBUG;
#endif

    ComPtr<IDXGIFactory6> factory;
    CheckHR(CreateDXGIFactory2(dxgiFactoryFlags, IID_PPV_ARGS(&factory)), "CreateDXGIFactory2");

    ComPtr<IDXGIAdapter1> adapter;
    CheckHR(factory->EnumAdapterByGpuPreference(
        0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&adapter)), "EnumAdapterByGpuPreference");

    ComPtr<ID3D12Device> device;
    CheckHR(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)), "D3D12CreateDevice");

    // Command Queue
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> commandQueue;
    CheckHR(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&commandQueue)), "CreateCommandQueue");

    // Swap Chain
    DXGI_SWAP_CHAIN_DESC1 swapDesc{};
    swapDesc.BufferCount = kFrameCount;
    swapDesc.Width = kWidth;
    swapDesc.Height = kHeight;
    swapDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    swapDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    swapDesc.SampleDesc.Count = 1;

    ComPtr<IDXGISwapChain1> swapChain1;
    CheckHR(factory->CreateSwapChainForHwnd(
        commandQueue.Get(), hwnd, &swapDesc, nullptr, nullptr, &swapChain1), "CreateSwapChainForHwnd");
    factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);

    ComPtr<IDXGISwapChain3> swapChain;
    CheckHR(swapChain1.As(&swapChain), "SwapChain3");
    UINT frameIndex = swapChain->GetCurrentBackBufferIndex();

    // RTV Heap
    D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc{};
    rtvHeapDesc.NumDescriptors = kFrameCount;
    rtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    ComPtr<ID3D12DescriptorHeap> rtvHeap;
    CheckHR(device->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(&rtvHeap)), "CreateRTVHeap");
    const UINT rtvDescriptorSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    ComPtr<ID3D12Resource> renderTargets[kFrameCount];
    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = rtvHeap->GetCPUDescriptorHandleForHeapStart();
    for (UINT i = 0; i < kFrameCount; ++i) {
        CheckHR(swapChain->GetBuffer(i, IID_PPV_ARGS(&renderTargets[i])), "GetBuffer");
        device->CreateRenderTargetView(renderTargets[i].Get(), nullptr, rtvHandle);
        rtvHandle.ptr += rtvDescriptorSize;
    }

    // Depth Buffer + DSV Heap
    D3D12_DESCRIPTOR_HEAP_DESC dsvHeapDesc{};
    dsvHeapDesc.NumDescriptors = 1;
    dsvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
    ComPtr<ID3D12DescriptorHeap> dsvHeap;
    CheckHR(device->CreateDescriptorHeap(&dsvHeapDesc, IID_PPV_ARGS(&dsvHeap)), "CreateDSVHeap");

    D3D12_HEAP_PROPERTIES defaultHeap{};
    defaultHeap.Type = D3D12_HEAP_TYPE_DEFAULT;

    D3D12_RESOURCE_DESC depthDesc{};
    depthDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    depthDesc.Width = kWidth;
    depthDesc.Height = kHeight;
    depthDesc.DepthOrArraySize = 1;
    depthDesc.MipLevels = 1;
    depthDesc.Format = DXGI_FORMAT_D32_FLOAT;
    depthDesc.SampleDesc.Count = 1;
    depthDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

    D3D12_CLEAR_VALUE depthClear{};
    depthClear.Format = DXGI_FORMAT_D32_FLOAT;
    depthClear.DepthStencil.Depth = 0.0f;

    ComPtr<ID3D12Resource> depthBuffer;
    CheckHR(device->CreateCommittedResource(
        &defaultHeap, D3D12_HEAP_FLAG_NONE, &depthDesc,
        D3D12_RESOURCE_STATE_DEPTH_WRITE, &depthClear, IID_PPV_ARGS(&depthBuffer)), "CreateDepthBuffer");
    device->CreateDepthStencilView(depthBuffer.Get(), nullptr, dsvHeap->GetCPUDescriptorHandleForHeapStart());

    ComPtr<ID3D12CommandAllocator> commandAllocator;
    CheckHR(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&commandAllocator)), "CreateCommandAllocator");

    // Ocean Root Signature (CBV at b0)
    D3D12_ROOT_PARAMETER rootParam{};
    rootParam.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rootParam.Descriptor.ShaderRegister = 0;
    rootParam.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    D3D12_ROOT_SIGNATURE_DESC rootSigDesc{};
    rootSigDesc.NumParameters = 1;
    rootSigDesc.pParameters = &rootParam;
    rootSigDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    ComPtr<ID3DBlob> sigBlob, errBlob;
    CheckHR(D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &errBlob), "SerializeOceanRootSig");
    ComPtr<ID3D12RootSignature> oceanRootSig;
    CheckHR(device->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(), IID_PPV_ARGS(&oceanRootSig)), "CreateOceanRootSig");

    // HUD Root Signature (empty)
    D3D12_ROOT_SIGNATURE_DESC hudRootDesc{};
    hudRootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    ComPtr<ID3DBlob> hudSigBlob;
    CheckHR(D3D12SerializeRootSignature(&hudRootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &hudSigBlob, &errBlob), "SerializeHudRootSig");
    ComPtr<ID3D12RootSignature> hudRootSig;
    CheckHR(device->CreateRootSignature(0, hudSigBlob->GetBufferPointer(), hudSigBlob->GetBufferSize(), IID_PPV_ARGS(&hudRootSig)), "CreateHudRootSig");

    // Load Ocean Shaders
    const auto oceanVS = LoadBinary("build/ocean_vs.cso");
    const auto oceanPS = LoadBinary("build/ocean_ps.cso");
    const auto hskyVS  = LoadBinary("build/hsky_vs.cso");
    const auto hskyPS  = LoadBinary("build/hsky_ps.cso");

    // Ocean PSO
    D3D12_INPUT_ELEMENT_DESC oceanLayout[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,   0 },
        { "TILE",     0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
    };

    D3D12_GRAPHICS_PIPELINE_STATE_DESC oceanPsoDesc{};
    oceanPsoDesc.InputLayout = { oceanLayout, _countof(oceanLayout) };
    oceanPsoDesc.pRootSignature = oceanRootSig.Get();
    oceanPsoDesc.VS = { oceanVS.data(), oceanVS.size() };
    oceanPsoDesc.PS = { oceanPS.data(), oceanPS.size() };
    oceanPsoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    oceanPsoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
    oceanPsoDesc.RasterizerState.FrontCounterClockwise = FALSE;
    oceanPsoDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    oceanPsoDesc.DepthStencilState.DepthEnable = TRUE;
    oceanPsoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    oceanPsoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_GREATER;
    oceanPsoDesc.SampleMask = UINT_MAX;
    oceanPsoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    oceanPsoDesc.NumRenderTargets = 1;
    oceanPsoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    oceanPsoDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
    oceanPsoDesc.SampleDesc.Count = 1;

    ComPtr<ID3D12PipelineState> oceanPso;
    CheckHR(device->CreateGraphicsPipelineState(&oceanPsoDesc, IID_PPV_ARGS(&oceanPso)), "CreateOceanPSO");

    D3D12_GRAPHICS_PIPELINE_STATE_DESC hskyPsoDesc{};
    hskyPsoDesc.pRootSignature = oceanRootSig.Get();
    hskyPsoDesc.VS = { hskyVS.data(), hskyVS.size() };
    hskyPsoDesc.PS = { hskyPS.data(), hskyPS.size() };
    hskyPsoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    hskyPsoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    hskyPsoDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    hskyPsoDesc.DepthStencilState.DepthEnable = FALSE;
    hskyPsoDesc.SampleMask = UINT_MAX;
    hskyPsoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    hskyPsoDesc.NumRenderTargets = 1;
    hskyPsoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    hskyPsoDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
    hskyPsoDesc.SampleDesc.Count = 1;

    ComPtr<ID3D12PipelineState> hskyPso;
    CheckHR(device->CreateGraphicsPipelineState(&hskyPsoDesc, IID_PPV_ARGS(&hskyPso)), "CreateHorizonSkyPSO");

    // HUD Shaders & PSO (alpha blended, depth off)
    ComPtr<ID3DBlob> hudVS, hudPS;
    CheckHR(D3DCompile(kHudShaderSource, std::strlen(kHudShaderSource), nullptr, nullptr, nullptr, "VSMain", "vs_5_0", 0, 0, &hudVS, &errBlob), "CompileHudVS");
    CheckHR(D3DCompile(kHudShaderSource, std::strlen(kHudShaderSource), nullptr, nullptr, nullptr, "PSMain", "ps_5_0", 0, 0, &hudPS, &errBlob), "CompileHudPS");

    D3D12_INPUT_ELEMENT_DESC hudLayout[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 8, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    };

    D3D12_GRAPHICS_PIPELINE_STATE_DESC hudPsoDesc{};
    hudPsoDesc.InputLayout = { hudLayout, _countof(hudLayout) };
    hudPsoDesc.pRootSignature = hudRootSig.Get();
    hudPsoDesc.VS = { hudVS->GetBufferPointer(), hudVS->GetBufferSize() };
    hudPsoDesc.PS = { hudPS->GetBufferPointer(), hudPS->GetBufferSize() };
    hudPsoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    hudPsoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    hudPsoDesc.BlendState.RenderTarget[0].BlendEnable = TRUE;
    hudPsoDesc.BlendState.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
    hudPsoDesc.BlendState.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    hudPsoDesc.BlendState.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
    hudPsoDesc.BlendState.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
    hudPsoDesc.BlendState.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ZERO;
    hudPsoDesc.BlendState.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
    hudPsoDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    hudPsoDesc.DepthStencilState.DepthEnable = FALSE;
    hudPsoDesc.SampleMask = UINT_MAX;
    hudPsoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    hudPsoDesc.NumRenderTargets = 1;
    hudPsoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    hudPsoDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
    hudPsoDesc.SampleDesc.Count = 1;

    ComPtr<ID3D12PipelineState> hudPso;
    CheckHR(device->CreateGraphicsPipelineState(&hudPsoDesc, IID_PPV_ARGS(&hudPso)), "CreateHudPSO");

    jetshowcase::Scene jetShowcase;
    float showcaseThrottle = 0.25f;
    jetengineaudio::EngineAudio showcaseAudio;
    showcaseAudio.Initialize();
    jetShowcase.Initialize(device.Get(), oceanPsoDesc);
    ComPtr<ID3D12GraphicsCommandList> commandList;
    CheckHR(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, commandAllocator.Get(), oceanPso.Get(), IID_PPV_ARGS(&commandList)), "CreateCommandList");
    CheckHR(commandList->Close(), "Close CommandList");

    // Ocean Buffers
    ocean::Waves waves;
    waves.Generate(12.0f, 3.6f, 1.0f);

    std::vector<float> gridXY;
    std::vector<uint16_t> gridIdx;
    ocean::BuildGrid(gridXY, gridIdx);

    const UINT vbSize = static_cast<UINT>(gridXY.size() * sizeof(float));
    const UINT ibSize = static_cast<UINT>(gridIdx.size() * sizeof(uint16_t));
    const UINT indexCount = static_cast<UINT>(gridIdx.size());

    ComPtr<ID3D12Resource> gridVB = CreateUploadBuffer(device.Get(), vbSize);
    ComPtr<ID3D12Resource> gridIB = CreateUploadBuffer(device.Get(), ibSize);
    ComPtr<ID3D12Resource> tileBuffer = CreateUploadBuffer(device.Get(), kMaxTiles * sizeof(ocean::Tile));
    constexpr UINT64 cbAlignedSize = (sizeof(ocean::OceanCB) + 255) & ~255ULL;
    ComPtr<ID3D12Resource> cbBuffer = CreateUploadBuffer(device.Get(), cbAlignedSize);
    ComPtr<ID3D12Resource> hudVB = CreateUploadBuffer(device.Get(), kMaxHudVerts * sizeof(HudVertex));

    D3D12_RANGE noRead{ 0, 0 };
    void* ptr = nullptr;
    CheckHR(gridVB->Map(0, &noRead, &ptr), "Map GridVB");
    std::memcpy(ptr, gridXY.data(), vbSize);
    gridVB->Unmap(0, nullptr);

    CheckHR(gridIB->Map(0, &noRead, &ptr), "Map GridIB");
    std::memcpy(ptr, gridIdx.data(), ibSize);
    gridIB->Unmap(0, nullptr);

    void* tileMapped = nullptr;
    CheckHR(tileBuffer->Map(0, &noRead, &tileMapped), "Map TileBuffer");
    void* cbMapped = nullptr;
    CheckHR(cbBuffer->Map(0, &noRead, &cbMapped), "Map CBBuffer");
    void* hudMapped = nullptr;
    CheckHR(hudVB->Map(0, &noRead, &hudMapped), "Map HudVB");

    D3D12_VERTEX_BUFFER_VIEW gridVBView{ gridVB->GetGPUVirtualAddress(), vbSize, sizeof(float) * 2 };
    D3D12_INDEX_BUFFER_VIEW gridIBView{ gridIB->GetGPUVirtualAddress(), ibSize, DXGI_FORMAT_R16_UINT };

    // Fence
    ComPtr<ID3D12Fence> fence;
    CheckHR(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)), "CreateFence");
    UINT64 fenceValue = 1;
    HANDLE fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    auto waitForGpu = [&]() {
        const UINT64 currentFence = fenceValue++;
        CheckHR(commandQueue->Signal(fence.Get(), currentFence), "Signal");
        if (fence->GetCompletedValue() < currentFence) {
            CheckHR(fence->SetEventOnCompletion(currentFence, fenceEvent), "SetEventOnCompletion");
            WaitForSingleObject(fenceEvent, INFINITE);
        }
        frameIndex = swapChain->GetCurrentBackBufferIndex();
    };

    // Camera state
    double camX = 0.0, camY = 31.0, camZ = -38.0;
    const double seaLevel = 0.0;
    float yaw = 0.0f;
    float pitch = -0.24f;
    bool showcaseCockpit=false;
    int showcaseJet=0;
    bool prevF1=false,prevF2=false,prevC=false,firstShowcaseView=true;

    const float fovY = XMConvertToRadians(60.0f);
    const float aspect = static_cast<float>(kWidth) / static_cast<float>(kHeight);
    const float tanHalfFov = std::tan(fovY * 0.5f);
    // Projection is calculated per frame.

    const XMVECTOR sunDirVec = XMVector3Normalize(XMVectorSet(0.25f, 0.28f, 0.93f, 0.0f));
    XMFLOAT3 sunDir{};
    XMStoreFloat3(&sunDir, sunDirVec);

    std::vector<ocean::Tile> tiles;
    tiles.reserve(kMaxTiles);
    std::vector<HudVertex> hudVerts;
    hudVerts.reserve(8192);

    const auto startTime = std::chrono::steady_clock::now();
    auto lastFrameTime = startTime;
    double fpsAccum = 0.0;
    int fpsFrames = 0;
    float displayFps = 0.0f;
    float displayMs = 0.0f;

    D3D12_VIEWPORT viewport{ 0.0f, 0.0f, static_cast<float>(kWidth), static_cast<float>(kHeight), 0.0f, 1.0f };
    D3D12_RECT scissorRect{ 0, 0, static_cast<LONG>(kWidth), static_cast<LONG>(kHeight) };

    std::cout << "[DX12] F1 = Blue | F2 = Red | C = Cockpit/Chase | RMB+Mouse = Look | Shift/Ctrl = Throttle +/- | V = VSync | ESC = Exit\n";

    MSG msg{};
    while (msg.message != WM_QUIT) {
        if (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            continue;
        }

        const auto now = std::chrono::steady_clock::now();
        const float dt = std::clamp(std::chrono::duration<float>(now - lastFrameTime).count(), 0.0001f, 0.1f);
        lastFrameTime = now;
        const double timeSec = std::chrono::duration<double>(now - startTime).count();

        fpsAccum += dt;
        fpsFrames++;
        if (fpsAccum >= 0.25) {
            displayFps = static_cast<float>(fpsFrames / fpsAccum);
            displayMs = static_cast<float>((fpsAccum / fpsFrames) * 1000.0);
            fpsAccum = 0.0;
            fpsFrames = 0;
        }

        // Mouse look (while RMB held)
        constexpr float kMouseSens = 0.003f;
        yaw += gInput.mouseDeltaX * kMouseSens;
        pitch = std::clamp(pitch - gInput.mouseDeltaY * kMouseSens, -1.55f, 1.55f);
        gInput.mouseDeltaX = 0.0f;
        gInput.mouseDeltaY = 0.0f;

        const bool f1=(GetAsyncKeyState(VK_F1)&0x8000)!=0;
        const bool f2=(GetAsyncKeyState(VK_F2)&0x8000)!=0;
        const bool c=(GetAsyncKeyState('C')&0x8000)!=0;
        bool resetView=firstShowcaseView;
        firstShowcaseView=false;
        if(f1&&!prevF1){showcaseJet=0;resetView=true;}
        if(f2&&!prevF2){showcaseJet=1;resetView=true;}
        if(c&&!prevC){showcaseCockpit=!showcaseCockpit;resetView=true;}
        prevF1=f1;prevF2=f2;prevC=c;
        const float aircraftYaw=showcaseJet==0?2.48f:-2.48f;
        if(resetView){yaw=aircraftYaw;pitch=-.24f;}
        const XMVECTOR forward = XMVectorSet(
            std::cos(pitch) * std::sin(yaw),
            std::sin(pitch),
            std::cos(pitch) * std::cos(yaw),
            0.0f);
        const XMVECTOR worldUp = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
        const XMVECTOR right = XMVector3Normalize(XMVector3Cross(worldUp, forward));
        const XMVECTOR up = XMVector3Cross(forward, right);

        // Keyboard flight
        const float throttleUp = (GetAsyncKeyState(VK_SHIFT) & 0x8000) ? 1.0f : 0.0f;
        const float throttleDown = (GetAsyncKeyState(VK_CONTROL) & 0x8000) ? 1.0f : 0.0f;
        showcaseThrottle = std::clamp(showcaseThrottle + (throttleUp - throttleDown) * dt * 0.55f, 0.0f, 1.0f);
        const float speed = gInput.baseSpeed;
        XMVECTOR move = XMVectorZero();
        if (GetAsyncKeyState('W') & 0x8000) move = XMVectorAdd(move, forward);
        if (GetAsyncKeyState('S') & 0x8000) move = XMVectorSubtract(move, forward);
        if (GetAsyncKeyState('D') & 0x8000) move = XMVectorAdd(move, right);
        if (GetAsyncKeyState('A') & 0x8000) move = XMVectorSubtract(move, right);
        if ((GetAsyncKeyState(VK_SPACE) & 0x8000) || (GetAsyncKeyState('E') & 0x8000)) move = XMVectorAdd(move, worldUp);
        if (GetAsyncKeyState('Q') & 0x8000) move = XMVectorSubtract(move, worldUp);

        if (XMVectorGetX(XMVector3LengthSq(move)) > 0.0f) {
            XMFLOAT3 delta{};
            XMStoreFloat3(&delta, XMVectorScale(XMVector3Normalize(move), speed * dt));
            camX += delta.x;
            camY = std::max(2.0, camY + delta.y);
            camZ += delta.z;
        }

        // Audio listener follows the existing free camera, not either aircraft.
        // Camera transform uses the same stationary model positions and yaw.
        const float localZ=showcaseCockpit?(showcaseJet==0?1.12f:1.05f):-25.f;
        const float localY=showcaseCockpit?1.33f:7.f;
        camX=(showcaseJet==0?-12.0:12.0)+std::sin(aircraftYaw)*localZ;
        camY=13.0+localY;
        camZ=5.0+std::cos(aircraftYaw)*localZ;
        showcaseAudio.Update(showcaseThrottle, dt, camX, camY, camZ,
            XMVectorGetX(right), XMVectorGetY(right), XMVectorGetZ(right), showcaseCockpit);
        const XMMATRIX viewNoTrans = XMMatrixLookToLH(XMVectorZero(), forward, up);
                const double altitude =
            std::max(0.0, camY - seaLevel);

        const double focalPixels =
            static_cast<double>(kHeight) /
            (2.0 * static_cast<double>(tanHalfFov));

        const double oceanReach = std::max(
            50000.0,
            altitude * focalPixels / 0.125
        );

        const float farZ =
            static_cast<float>(oceanReach * 2.0);

        // Reverse-Z: distant geometry retains depth precision.
        const XMMATRIX proj =
            XMMatrixPerspectiveFovLH(
                fovY,
                aspect,
                farZ,
                0.5f
            );

        const XMMATRIX viewProj = viewNoTrans * proj;

        ocean::OceanCB cb{};
        XMStoreFloat4x4(reinterpret_cast<XMFLOAT4X4*>(cb.viewProj), viewProj);

        cb.sunDir[0] = sunDir.x; cb.sunDir[1] = sunDir.y; cb.sunDir[2] = sunDir.z;
        cb.cameraHeight = static_cast<float>(camY - seaLevel);

        cb.sunColor[0] = 4.0f; cb.sunColor[1] = 3.3f; cb.sunColor[2] = 2.5f;
        cb.choppiness = 0.85f;

        cb.deepColor[0] = 0.004f; cb.deepColor[1] = 0.022f; cb.deepColor[2] = 0.036f;
        cb.roughness = 0.08f;

        cb.scatterColor[0] = 0.02f; cb.scatterColor[1] = 0.20f; cb.scatterColor[2] = 0.18f;
        cb.fogDensity = 0.0f;

        cb.waveOrigin[0] = ocean::WrapOrigin(camX);
        cb.waveOrigin[1] = ocean::WrapOrigin(camZ);
        cb.foamThreshold = 0.55f;
        cb.foamStrength = 3.5f;

        XMFLOAT3 rVec{}, uVec{}, fVec{};
        XMStoreFloat3(&rVec, XMVectorScale(right, tanHalfFov * aspect));
        XMStoreFloat3(&uVec, XMVectorScale(up, tanHalfFov));
        XMStoreFloat3(&fVec, forward);
        cb.camRight   = { rVec.x, rVec.y, rVec.z, 0.0f };
        cb.camUp      = { uVec.x, uVec.y, uVec.z, 0.0f };
        cb.camForward = { fVec.x, fVec.y, fVec.z, 0.0f };

        waves.Fill(timeSec, cb.waves);
        ocean::SelectTiles(camX, camY - seaLevel, camZ, tiles, ocean::Frustum{ cb.viewProj, cb.cameraHeight }, oceanReach * 4.0);

        const UINT tileCount = static_cast<UINT>(std::min<size_t>(tiles.size(), kMaxTiles));
        std::memcpy(cbMapped, &cb, sizeof(cb));
        if (tileCount > 0) {
            std::memcpy(tileMapped, tiles.data(), tileCount * sizeof(ocean::Tile));
        }

        // Build Performance Overlay HUD
        hudVerts.clear();
        PushHudQuad(hudVerts, 12.0f, 12.0f, 340.0f, 122.0f, 0.0f, 0.0f, 0.0f, 0.72f);

        char line[96];
        std::snprintf(line, sizeof(line), "FPS: %.1f (%.2f MS)", displayFps, displayMs);
        PushHudText(hudVerts, 22.0f, 22.0f, 2.0f, line, 0.2f, 1.0f, 0.4f);

        std::snprintf(line, sizeof(line), "TILES: %u / %u", tileCount, kMaxTiles);
        PushHudText(hudVerts, 22.0f, 44.0f, 2.0f, line, 0.85f, 0.9f, 0.95f);

        std::snprintf(line, sizeof(line), "ALT: %.1f M", camY);
        PushHudText(hudVerts, 22.0f, 66.0f, 2.0f, line, 0.85f, 0.9f, 0.95f);

        std::snprintf(line, sizeof(line), "POS: %.0f, %.0f", camX, camZ);
        PushHudText(hudVerts, 22.0f, 88.0f, 2.0f, line, 0.85f, 0.9f, 0.95f);

        std::snprintf(line, sizeof(line), "THR: %.0f%%  VSYNC: %s", showcaseThrottle * 100.0f, gInput.vsync ? "ON" : "OFF");
        PushHudText(hudVerts, 22.0f, 110.0f, 2.0f, line, 0.7f, 0.8f, 0.9f);

        const UINT hudVertCount = static_cast<UINT>(hudVerts.size());
        if (hudVertCount > 0) {
            std::memcpy(hudMapped, hudVerts.data(), hudVertCount * sizeof(HudVertex));
        }

        CheckHR(commandAllocator->Reset(), "Reset Allocator");
        CheckHR(commandList->Reset(commandAllocator.Get(), oceanPso.Get()), "Reset CommandList");

        commandList->RSSetViewports(1, &viewport);
        commandList->RSSetScissorRects(1, &scissorRect);

        D3D12_RESOURCE_BARRIER toRT{};
        toRT.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        toRT.Transition.pResource = renderTargets[frameIndex].Get();
        toRT.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        toRT.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        toRT.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        commandList->ResourceBarrier(1, &toRT);

        D3D12_CPU_DESCRIPTOR_HANDLE currentRtv = rtvHeap->GetCPUDescriptorHandleForHeapStart();
        currentRtv.ptr += static_cast<SIZE_T>(frameIndex) * rtvDescriptorSize;
        D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = dsvHeap->GetCPUDescriptorHandleForHeapStart();

        commandList->OMSetRenderTargets(1, &currentRtv, FALSE, &dsvHandle);
        const float clearColor[] = { 0.0f, 0.0f, 0.0f, 1.0f };
        commandList->ClearRenderTargetView(currentRtv, clearColor, 0, nullptr);
        commandList->ClearDepthStencilView(dsvHandle, D3D12_CLEAR_FLAG_DEPTH, 0.0f, 0, 0, nullptr);

        // 0. Horizon-up Atmosphere Pass
        commandList->SetPipelineState(hskyPso.Get());
        commandList->SetGraphicsRootSignature(oceanRootSig.Get());
        commandList->SetGraphicsRootConstantBufferView(0, cbBuffer->GetGPUVirtualAddress());
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        commandList->DrawInstanced(3, 1, 0, 0);

        // 1. Ocean Pass
        commandList->SetPipelineState(oceanPso.Get());
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        if (tileCount > 0) {
            commandList->SetGraphicsRootSignature(oceanRootSig.Get());
            commandList->SetGraphicsRootConstantBufferView(0, cbBuffer->GetGPUVirtualAddress());
            D3D12_VERTEX_BUFFER_VIEW vbViews[2] = {
                gridVBView,
                { tileBuffer->GetGPUVirtualAddress(), tileCount * sizeof(ocean::Tile), sizeof(ocean::Tile) }
            };
            commandList->IASetVertexBuffers(0, 2, vbViews);
            commandList->IASetIndexBuffer(&gridIBView);
            commandList->DrawIndexedInstanced(indexCount, tileCount, 0, 0, 0);
        }

        // Static aircraft showcase: same camera, render target and depth buffer.
        jetShowcase.Draw(commandList.Get(), viewProj, camX, camY, camZ, showcaseThrottle, static_cast<float>(timeSec));

        // 2. Performance Overlay HUD Pass
        if (hudVertCount > 0) {
            commandList->SetPipelineState(hudPso.Get());
            commandList->SetGraphicsRootSignature(hudRootSig.Get());
            D3D12_VERTEX_BUFFER_VIEW hudVBView{ hudVB->GetGPUVirtualAddress(), hudVertCount * sizeof(HudVertex), sizeof(HudVertex) };
            commandList->IASetVertexBuffers(0, 1, &hudVBView);
            commandList->DrawInstanced(hudVertCount, 1, 0, 0);
        }

        D3D12_RESOURCE_BARRIER toPresent = toRT;
        toPresent.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        toPresent.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
        commandList->ResourceBarrier(1, &toPresent);

        CheckHR(commandList->Close(), "Close CommandList");
        ID3D12CommandList* lists[] = { commandList.Get() };
        commandQueue->ExecuteCommandLists(1, lists);

        CheckHR(swapChain->Present(gInput.vsync ? 1 : 0, 0), "Present");
        waitForGpu();
    }

    waitForGpu();
    CloseHandle(fenceEvent);
    return 0;
}
