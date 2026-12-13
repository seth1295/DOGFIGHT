#pragma once
#include <windows.h>
#include <d3d12.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <stdexcept>
#include <cstring>
#include "MenuModel.h"
namespace dogui {
class NativeMenu {
    using Wic=IWICImagingFactory;
    Microsoft::WRL::ComPtr<Wic> wic;
    Microsoft::WRL::ComPtr<IWICBitmap> bitmap;
    Microsoft::WRL::ComPtr<ID2D1Factory> d2d;
    Microsoft::WRL::ComPtr<ID2D1RenderTarget> target;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
    Microsoft::WRL::ComPtr<IDWriteFactory> write;
    Microsoft::WRL::ComPtr<ID3D12Resource> upload;
    std::map<std::pair<int,bool>,Microsoft::WRL::ComPtr<IDWriteTextFormat>> formats;
    unsigned char* mapped=nullptr;
    bool com=false;
    static constexpr UINT stride=(Width*4+255)&~255;
    static void check(HRESULT h){if(FAILED(h))throw std::runtime_error("Native menu initialization or rendering failed");}
    static D2D1_COLOR_F color(unsigned c){return D2D1::ColorF(float((c>>16)&255)/255,float((c>>8)&255)/255,float(c&255)/255,1.f);}
    IDWriteTextFormat* format(float size,bool bold){auto& f=formats[{int(size),bold}];if(!f){check(write->CreateTextFormat(L"Segoe UI",nullptr,bold?DWRITE_FONT_WEIGHT_SEMI_BOLD:DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,L"en-AU",f.GetAddressOf()));f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);}return f.Get();}
public:
    ~NativeMenu(){if(upload&&mapped)upload->Unmap(0,nullptr);formats.clear();brush.Reset();target.Reset();bitmap.Reset();write.Reset();d2d.Reset();wic.Reset();if(com)CoUninitialize();}
    void initialize(ID3D12Device* device){auto h=CoInitializeEx(nullptr,COINIT_MULTITHREADED);com=SUCCEEDED(h);if(!com&&h!=RPC_E_CHANGED_MODE)check(h);
        check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(wic.GetAddressOf())));
        check(wic->CreateBitmap(Width,Height,GUID_WICPixelFormat32bppPBGRA,WICBitmapCacheOnLoad,bitmap.GetAddressOf()));
        check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,d2d.GetAddressOf()));
        auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
        check(d2d->CreateWicBitmapRenderTarget(bitmap.Get(),props,target.GetAddressOf()));target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        check(target->CreateSolidColorBrush(D2D1::ColorF(0.f,0.f,0.f),brush.GetAddressOf()));
        check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(write.GetAddressOf())));
        D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_UPLOAD;heap.CreationNodeMask=heap.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC r{};r.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;r.Width=UINT64(stride)*Height;r.Height=1;r.DepthOrArraySize=1;r.MipLevels=1;r.SampleDesc.Count=1;r.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        check(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&r,D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(upload.GetAddressOf())));D3D12_RANGE noRead{0,0};check(upload->Map(0,&noRead,reinterpret_cast<void**>(&mapped)));
    }
    void rasterize(const std::vector<Draw>& draws){target->BeginDraw();target->Clear(color(0x0B121C));for(auto& d:draws){auto r=D2D1::RectF(d.r.x,d.r.y,d.r.x+d.r.w,d.r.y+d.r.h);brush->SetColor(color(d.color));if(d.size==0)target->FillRectangle(r,brush.Get());else target->DrawText(d.text.c_str(),static_cast<UINT32>(d.text.size()),format(d.size,d.bold),r,brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);}
        check(target->EndDraw());WICRect rect{0,0,Width,Height};Microsoft::WRL::ComPtr<IWICBitmapLock> lock;check(bitmap->Lock(&rect,WICBitmapLockRead,lock.GetAddressOf()));UINT pitch=0,bytes=0;BYTE* p=nullptr;check(lock->GetStride(&pitch));check(lock->GetDataPointer(&bytes,&p));if(pitch<Width*4||bytes<UINT64(pitch)*(Height-1)+Width*4)throw std::runtime_error("Invalid WIC bitmap layout");for(int y=0;y<Height;++y){auto src=p+size_t(y)*pitch;auto dst=mapped+size_t(y)*stride;for(int x=0;x<Width;++x){dst[x*4]=src[x*4+2];dst[x*4+1]=src[x*4+1];dst[x*4+2]=src[x*4];dst[x*4+3]=255;}}}
    void copy(ID3D12GraphicsCommandList* cl,ID3D12Resource* back){D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;b.Transition.pResource=back;b.Transition.StateBefore=D3D12_RESOURCE_STATE_PRESENT;b.Transition.StateAfter=D3D12_RESOURCE_STATE_COPY_DEST;b.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;cl->ResourceBarrier(1,&b);D3D12_TEXTURE_COPY_LOCATION src{},dst{};src.pResource=upload.Get();src.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;src.PlacedFootprint.Footprint={DXGI_FORMAT_R8G8B8A8_UNORM,Width,Height,1,stride};dst.pResource=back;dst.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;dst.SubresourceIndex=0;cl->CopyTextureRegion(&dst,0,0,0,&src,nullptr);std::swap(b.Transition.StateBefore,b.Transition.StateAfter);cl->ResourceBarrier(1,&b);}
};
} // namespace dogui