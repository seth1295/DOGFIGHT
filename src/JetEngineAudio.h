#pragma once
#include <windows.h>
#include <objbase.h>
#include <xaudio2.h>
#include <array>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <limits>
#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "ole32.lib")

namespace jetengineaudio {
// Recorded audio; source credits are in assets/audio/jet-recordings/CREDITS.txt.
class EngineAudio {
    static constexpr unsigned rate = 48000;
    static constexpr float pi = 3.14159265358979323846f;
    struct V { float x,y,z; };
    struct Layer {
        std::vector<float> pcm;
        IXAudio2SourceVoice* voice = nullptr;
    };
    struct Engine {
        V position{};
        Layer core, air;
    };
    std::array<Engine,3> engines{};
    IXAudio2* audio = nullptr;
    IXAudio2MasteringVoice* master = nullptr;
    UINT32 channels = 0;
    bool comOwned = false;
    bool ready = false;
    std::array<float,3> spools{.25f,.25f,.25f};
    float enclosure = 0.f;
    float masterVolume=1.f,engineVolume=1.f,cockpitVolume=1.f;

    static float sat(float x) { return std::clamp(x,0.f,1.f); }
    // Decode is done by the installer. Select a sustained, relatively stable
    // 5-second window using block RMS; these are not calibrated engine RPMs.
    static std::vector<float> recordedLoop(const char* path, bool high) {
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f) {
            // Prefer the existing project-relative asset, but also support launching
            // a packaged Dogfight.exe from any working directory.
            wchar_t executablePath[MAX_PATH]{};
            const DWORD chars = GetModuleFileNameW(nullptr, executablePath, MAX_PATH);
            if (chars != 0 && chars < MAX_PATH) {
                const auto bundled = std::filesystem::path(executablePath).parent_path()
                    / L"audio" / L"jet-recordings" / std::filesystem::path(path).filename();
                f.clear();
                f.open(bundled, std::ios::binary | std::ios::ate);
            }
        }
        if (!f) {
            std::cerr << "[EngineAudio] Recorded asset not found: " << path << "\n";
            return {};
        }
        const auto bytes = static_cast<std::streamoff>(f.tellg());
        if (bytes < 6LL*rate*sizeof(float) || bytes > 100LL*1024*1024 || bytes%4) return {};
        std::vector<float> raw(static_cast<size_t>(bytes/4));
        f.seekg(0); f.read(reinterpret_cast<char*>(raw.data()), bytes);
        if (!f) return {};
        constexpr size_t block=rate/10, blocks=50, fade=rate/5;
        std::vector<double> rms(raw.size()/block);
        for (size_t k=0;k<rms.size();++k) {
            double sum=0;
            for(size_t i=0;i<block;++i) {
                float v=raw[k*block+i];
                if(!std::isfinite(v))return {};
                sum+=double(v)*v;
            }
            rms[k]=std::sqrt(sum/block);
        }
        struct Candidate {size_t start; double mean, variation;};
        std::vector<Candidate> candidates;
        for(size_t k=5;k+blocks+5<=rms.size();k+=5) {
            double mean=0, variance=0;
            for(size_t j=0;j<blocks;++j)mean+=rms[k+j];
            mean/=blocks;
            if(mean<.001)continue;
            for(size_t j=0;j<blocks;++j){double d=rms[k+j]-mean;variance+=d*d;}
            candidates.push_back({k*block,mean,std::sqrt(variance/blocks)/mean});
        }
        if(candidates.empty())return {};
        std::sort(candidates.begin(),candidates.end(),[](const Candidate& a,const Candidate& b){return a.mean<b.mean;});
        const size_t lo=high?candidates.size()*7/10:candidates.size()*3/10;
        const size_t hi=high?candidates.size():(std::max)(lo+1,candidates.size()*8/10);
        auto best=std::min_element(candidates.begin()+lo,candidates.begin()+hi,
            [](const Candidate& a,const Candidate& b){return a.variation<b.variation;});
        const size_t n=blocks*block, start=best->start;
        std::vector<float> loop;loop.reserve(n-fade);
        // Begin after the overlap, then blend the tail into the skipped head.
        // The final sample leads into the first without an amplitude step.
        for(size_t i=fade;i<n-fade;++i)loop.push_back(raw[start+i]);
        for(size_t i=0;i<fade;++i){
            float t=float(i)/float(fade-1);
            float w=.5f-.5f*std::cos(pi*t);
            loop.push_back(raw[start+n-fade+i]*(1.f-w)+raw[start+i]*w);
        }
        double sum=0, dc=0;for(float v:loop)dc+=v;dc/=loop.size();
        float peak=0;for(float& v:loop){v-=float(dc);sum+=double(v)*v;peak=(std::max)(peak,std::abs(v));}
        const double level=std::sqrt(sum/loop.size());
        if(level<.0001 || peak<.0001f)return {};
        const float gain=(std::min)(float((high?.24:.17)/level),.85f/peak);
        for(float& v:loop)v*=gain;
        std::cout<<"[EngineAudio] "<<path<<" selected "<<double(start)/rate<<"s, RMS variation "<<best->variation<<"\n";
        return loop;
    }
    bool createLayer(Layer& layer,const std::vector<float>& loop,unsigned variant) {
        if(loop.empty())return false;
        layer.pcm=loop;
        // Decorrelate the three engine sources without changing the recording.
        std::rotate(layer.pcm.begin(),layer.pcm.begin()+layer.pcm.size()*variant/3,layer.pcm.end());
        WAVEFORMATEX fmt{};
        fmt.wFormatTag=WAVE_FORMAT_IEEE_FLOAT;
        fmt.nChannels=1; fmt.nSamplesPerSec=rate; fmt.wBitsPerSample=32;
        fmt.nBlockAlign=4; fmt.nAvgBytesPerSec=rate*4;
        if(FAILED(audio->CreateSourceVoice(&layer.voice,&fmt,XAUDIO2_VOICE_USEFILTER,2.f)))return false;
        XAUDIO2_BUFFER b{};
        b.AudioBytes=static_cast<UINT32>(layer.pcm.size()*sizeof(float));
        b.pAudioData=reinterpret_cast<const BYTE*>(layer.pcm.data());
        b.LoopCount=XAUDIO2_LOOP_INFINITE;
        if(FAILED(layer.voice->SubmitSourceBuffer(&b)))return false;
        if(FAILED(layer.voice->SetVolume(0.f)))return false;
        return SUCCEEDED(layer.voice->Start());
    }
    static V nozzle(V center,float yaw,V p) {
        const float s=std::sin(yaw), c=std::cos(yaw);
        return {center.x+p.x*c+p.z*s,center.y+p.y,center.z-p.x*s+p.z*c};
    }
    void release() noexcept {
        ready=false;
        for(auto& e:engines) for(Layer* l:{&e.core,&e.air}) {
            if(l->voice){l->voice->Stop();l->voice->DestroyVoice();l->voice=nullptr;}
        }
        if(master){master->DestroyVoice();master=nullptr;}
        if(audio){audio->Release();audio=nullptr;}
        if(comOwned){CoUninitialize();comOwned=false;}
    }
    bool fail(const char* reason) {
        std::cerr << "[EngineAudio] " << reason << " (visual showcase remains available)\n";
        release();return false;
    }
public:
    EngineAudio()=default;
    EngineAudio(const EngineAudio&)=delete;
    EngineAudio& operator=(const EngineAudio&)=delete;
    ~EngineAudio(){release();}
    bool Initialize() {
        if(ready)return true;
        HRESULT co=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        if(SUCCEEDED(co))comOwned=true;
        else if(co!=RPC_E_CHANGED_MODE)return fail("COM initialization failed");
        if(FAILED(XAudio2Create(&audio,0,XAUDIO2_DEFAULT_PROCESSOR)))return fail("XAudio2Create failed");
        if(FAILED(audio->CreateMasteringVoice(&master)))return fail("No default playback endpoint");
        XAUDIO2_VOICE_DETAILS details{};master->GetVoiceDetails(&details);
        channels=details.InputChannels;
        if(channels==0 || channels>XAUDIO2_MAX_AUDIO_CHANNELS)return fail("Invalid output channel count");
        // Match the existing exhaust effect positions exactly.
        engines[0].position=nozzle({-12,13,5},2.48f,{-1.45f,-.16f,-9.09f});
        engines[1].position=nozzle({-12,13,5},2.48f,{ 1.45f,-.16f,-9.09f});
        engines[2].position=nozzle({ 12,13,5},-2.48f,{0,0,-9.14f});
        const auto idle=recordedLoop("assets/audio/jet-recordings/idle.f32",false);
        const auto power=recordedLoop("assets/audio/jet-recordings/power.f32",true);
        if(idle.empty()||power.empty())return fail("Recorded audio missing or no sustained audio found");
        for(unsigned i=0;i<engines.size();++i) {
            if(!createLayer(engines[i].core,idle,i) || !createLayer(engines[i].air,power,i))
                return fail("Could not start a recorded engine loop");
        }
        ready=true;
        std::cout << "[EngineAudio] Three positional engines, two recorded layers per engine.\n";
        return true;
    }
    void SetVolumes(float m,float e,float c){m=sat(m);engineVolume=sat(e);cockpitVolume=sat(c);if(m!=masterVolume){masterVolume=m;if(master)master->SetVolume(masterVolume);}}
    void Update(float left,float right,float both,float dt,double x,double y,double z,float rx,float ry,float rz,bool cockpit,int selected) {
        if(!ready)return;
        enclosure+=((cockpit?1.f:0.f)-enclosure)*(1.f-std::exp(-std::clamp(dt,0.f,.1f)*9.f));
        const float cutoff=19000.f+(1500.f-19000.f)*enclosure;
        XAUDIO2_FILTER_PARAMETERS filter{};
        filter.Type=LowPassFilter;
        filter.Frequency=(std::min)(1.f,2.f*std::sin(pi*cutoff/float(rate)));
        filter.OneOverQ=1.f;
        const std::array<float,3> levels{left,right,both};
        for(unsigned i=0;i<engines.size();++i) {
            float& spool=spools[i];
            const float target=sat(levels[i]);
            const float response=target>spool?1.8f:1.15f;
            spool+=(target-spool)*(1.f-std::exp(-std::clamp(dt,0.f,.1f)*response));
            const float mix=spool*spool*(3.f-2.f*spool);
            const float idleWeight=std::cos(mix*pi*.5f);
            const float powerWeight=std::sin(mix*pi*.5f);
            auto& e=engines[i];
            const double dx=double(e.position.x)-x,dy=double(e.position.y)-y,dz=double(e.position.z)-z;
            const double d=std::sqrt(dx*dx+dy*dy+dz*dz);
            const float pan=std::clamp(float((dx*rx+dy*ry+dz*rz)/(std::max)(d,0.01)),-1.f,1.f);
            const float distance=float(1.0/std::pow(1.0+d/30.0,1.35));
            std::array<float,XAUDIO2_MAX_AUDIO_CHANNELS> matrix{};
            if(channels==1)matrix[0]=1.f;
            else {
                matrix[0]=std::sqrt(.5f*(1.f-pan));
                matrix[1]=std::sqrt(.5f*(1.f+pan));
            }
            const float variation=i==2?.985f:(i==1?1.006f:1.f);
            const float gain=((selected==0&&i<2)||(selected==1&&i==2))?distance*(.30f+.36f*spool)*(1.f-.62f*enclosure)*engineVolume*(1.f+(cockpitVolume-1.f)*enclosure):0.f;
            e.core.voice->SetFilterParameters(&filter);
            e.air.voice->SetFilterParameters(&filter);
            // Keep pitch shifts modest; the change of timbre comes from the recordings.
            e.core.voice->SetFrequencyRatio((.98f+.12f*spool)*variation);
            e.air.voice->SetFrequencyRatio((.93f+.07f*spool)*variation);
            e.core.voice->SetVolume(gain*idleWeight);
            e.air.voice->SetVolume(gain*powerWeight);
            e.core.voice->SetOutputMatrix(master,1,channels,matrix.data());
            e.air.voice->SetOutputMatrix(master,1,channels,matrix.data());
        }
    }
};
} // namespace jetengineaudio