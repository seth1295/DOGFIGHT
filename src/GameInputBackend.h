#pragma once
#include <windows.h>
#include <wrl/client.h>
#include <v3/GameInput.h>
#include <mutex>
#include <cstdint>
#include "MenuModel.h"

namespace dogui {
class InputBackend {
    using GI=GameInput::v3::IGameInput;
    using DeviceInterface=GameInput::v3::IGameInputDevice;
    using Reading=GameInput::v3::IGameInputReading;
    Microsoft::WRL::ComPtr<GI> input;
    GameInput::v3::GameInputCallbackToken token=0;
    std::mutex mutex;
    struct Entry {std::string id;std::wstring name;Microsoft::WRL::ComPtr<DeviceInterface> dev;};
    std::vector<Entry> devices;
    int64_t lastX=0,lastY=0,lastWheelY=0; bool mouseValid=false,wheelValid=false;
    static std::wstring wide(const char* s){if(!s||!*s)return L"Controller";int n=MultiByteToWideChar(CP_UTF8,0,s,-1,nullptr,0);if(n<=0)return L"Controller";std::wstring w(size_t(n),L'\0');MultiByteToWideChar(CP_UTF8,0,s,-1,w.data(),n);w.pop_back();return w;}
    static void CALLBACK event(GameInput::v3::GameInputCallbackToken,void* context,DeviceInterface* d,uint64_t,GameInput::v3::GameInputDeviceStatus status,GameInput::v3::GameInputDeviceStatus) noexcept {
        using namespace GameInput::v3;
        auto& self=*static_cast<InputBackend*>(context);
        try {std::lock_guard lock(self.mutex);auto it=std::find_if(self.devices.begin(),self.devices.end(),[&](const Entry& e){return e.dev.Get()==d;});
            if(!(status&GameInputDeviceConnected)){if(it!=self.devices.end())self.devices.erase(it);return;}if(it!=self.devices.end())return;
            const GameInputDeviceInfo* info=nullptr;if(FAILED(d->GetDeviceInfo(&info))||!info)return;
            const unsigned char* bytes=reinterpret_cast<const unsigned char*>(&info->deviceId);static constexpr char hex[]="0123456789abcdef";std::string id;for(size_t i=0;i<sizeof(info->deviceId);++i){id+=hex[bytes[i]>>4];id+=hex[bytes[i]&15];}
            Entry e;e.id=id;e.name=wide(info->displayName);e.dev=d;self.devices.push_back(std::move(e));
        }catch(...){}
    }
public:
    float mouseDX=0,mouseDY=0,mousePanDX=0,mousePanDY=0,mouseWheelNotches=0;
    bool lookHeld=false,panHeld=false;
    bool initialize(){using namespace GameInput::v3;if(FAILED(GameInputCreate(input.GetAddressOf())))return false;return SUCCEEDED(input->RegisterDeviceCallback(nullptr,GameInputKindController,GameInputDeviceConnected,GameInputBlockingEnumeration,this,event,&token));}
    ~InputBackend(){if(input&&token)input->UnregisterCallback(token);}
    void poll(Snapshot& s,bool active){using namespace GameInput::v3;s.keys.fill(false);s.devices.clear();mouseDX=mouseDY=mousePanDX=mousePanDY=mouseWheelNotches=0;lookHeld=panHeld=false;if(!input||!active){mouseValid=wheelValid=false;return;}
        Microsoft::WRL::ComPtr<Reading> reading;
        if(SUCCEEDED(input->GetCurrentReading(GameInputKindKeyboard,nullptr,reading.GetAddressOf()))){std::array<GameInputKeyState,256> keys{};auto n=reading->GetKeyState(static_cast<uint32_t>(keys.size()),keys.data());for(uint32_t i=0;i<n&&i<keys.size();++i)s.keys[keys[i].virtualKey]=true;s.keys[VK_SHIFT]=s.keys[VK_SHIFT]||s.keys[VK_LSHIFT]||s.keys[VK_RSHIFT];s.keys[VK_CONTROL]=s.keys[VK_CONTROL]||s.keys[VK_LCONTROL]||s.keys[VK_RCONTROL];}
        reading.Reset();
        if(SUCCEEDED(input->GetCurrentReading(GameInputKindMouse,nullptr,reading.GetAddressOf()))){
            GameInputMouseState m{};
            if(reading->GetMouseState(&m)){
                lookHeld=(m.buttons&GameInputMouseRightButton)!=0;
                panHeld=(m.buttons&GameInputMouseMiddleButton)!=0;
                if(mouseValid){
                    const float dx=float(m.positionX-lastX),dy=float(m.positionY-lastY);
                    if(lookHeld){mouseDX=dx;mouseDY=dy;}
                    else if(panHeld){mousePanDX=dx;mousePanDY=dy;}
                }
                // GameInput mouse wheel readings are cumulative; WHEEL_DELTA units per notch.
                if(wheelValid)
                    mouseWheelNotches=std::clamp(float(m.wheelY-lastWheelY)/120.0f,-12.0f,12.0f);
                lastX=m.positionX;lastY=m.positionY;lastWheelY=m.wheelY;
                mouseValid=wheelValid=true;
            }else mouseValid=wheelValid=false;
        }else mouseValid=wheelValid=false;
        std::lock_guard lock(mutex);s.devices.reserve(devices.size());for(auto& e:devices){Device d;d.id=e.id;d.name=e.name;reading.Reset();if(SUCCEEDED(input->GetCurrentReading(GameInputKindController,e.dev.Get(),reading.GetAddressOf()))){std::array<float,512> a{};std::array<bool,512> b{};std::array<GameInputSwitchPosition,64> h{};uint32_t n=reading->GetControllerAxisState(static_cast<uint32_t>(a.size()),a.data());d.axes.assign(a.begin(),a.begin()+std::min<size_t>(n,a.size()));n=reading->GetControllerButtonState(static_cast<uint32_t>(b.size()),b.data());for(size_t i=0;i<std::min<size_t>(n,b.size());++i)d.buttons.push_back(b[i]);n=reading->GetControllerSwitchState(static_cast<uint32_t>(h.size()),h.data());for(size_t i=0;i<std::min<size_t>(n,h.size());++i)d.hats.push_back(static_cast<int>(h[i]));}s.devices.push_back(std::move(d));}
    }
};
} // namespace dogui