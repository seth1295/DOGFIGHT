
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <string>
#include <vector>

namespace dogui {
constexpr int Width=1280, Height=720;
enum class Page { Home, Settings, Graphics, Audio, Controls, Axes, Playing, Play };
enum class Team { Unselected, Blue, Red };
struct Situation { std::string id; std::wstring name; };
constexpr double StationaryAltitudeMetres=5000.0*0.3048;
constexpr double ShowcaseReferenceY=13.0;
struct CameraOffset { double x,y,z; };
// Visual orbit only. Offset is opposite the view direction, so the target stays centred.
inline CameraOffset orbitOffset(float yaw,float pitch,double radius=26.0){
    return {-radius*std::cos(pitch)*std::sin(yaw),-radius*std::sin(pitch),-radius*std::cos(pitch)*std::cos(yaw)};
}
// Mouse-wheel dolly for either jet's chase view, in aircraft-space metres.
// Positive wheel input brings the camera closer; ship orbit uses its own zoom.
inline double chaseRadiusAfterWheel(double radius,float wheelNotches){
    return std::clamp(radius*std::pow(0.82,static_cast<double>(wheelNotches)),7.0,400.0);
}
struct PlaySetup {
    Team team=Team::Unselected;
    std::string situationId;
};
// Keep the original numeric IDs: existing settings files remain compatible.
enum Action { Blue, Red, Camera, Increase, Decrease, Sync, ThrottleAxis, LookX, LookY, LeftIncrease, LeftDecrease, LeftAxis, RightIncrease, RightDecrease, RightAxis, PitchAxis, RollAxis, YawAxis, PitchForward, PitchAft, RollLeft, RollRight, YawLeft, YawRight, ActionCount };
inline bool retired(Action a){return a==Blue||a==Red||a==Sync;}
inline bool redThrottle(Action a){return a==Increase||a==Decrease||a==ThrottleAxis;}
inline bool blueThrottle(Action a){return a==LeftIncrease||a==LeftDecrease||a==LeftAxis||a==RightIncrease||a==RightDecrease||a==RightAxis;}
inline bool bindingConflict(Action a,Action b){return !retired(a)&&!retired(b)&&!((redThrottle(a)&&blueThrottle(b))||(blueThrottle(a)&&redThrottle(b)));}
inline bool isAxis(Action a){return a==ThrottleAxis||a==LookX||a==LookY||a==LeftAxis||a==RightAxis||a==PitchAxis||a==RollAxis||a==YawAxis;}
static_assert(ThrottleAxis==6 && LookY==8 && LeftIncrease==9);
inline constexpr const wchar_t* names[]={L"Select blue aircraft",L"Select red aircraft",L"Cockpit / chase view",L"Throttle increase (all)",L"Throttle decrease (all)",L"Toggle VSync",L"Red throttle axis",L"Camera look horizontal",L"Camera look vertical",L"Blue left throttle increase",L"Blue left throttle decrease",L"Blue left throttle axis",L"Blue right throttle increase",L"Blue right throttle decrease",L"Blue right throttle axis",L"Pitch (elevator)",L"Roll (ailerons)",L"Yaw (rudder)",L"Pitch down (elevator)",L"Pitch up (elevator)",L"Roll left (ailerons)",L"Roll right (ailerons)",L"Yaw left (rudder)",L"Yaw right (rudder)"};
struct Bind { int kind=0,index=0,value=0; bool invert=false; }; // 0 none, 1 key, 2 button, 3 hat, 4 axis
inline bool same(Bind a,Bind b){return a.kind==b.kind&&a.index==b.index&&a.value==b.value;}
// Device-level processing. Input and output are normalized to [0,1].
struct AxisSettings {
    float minimum=0.f,center=.5f,maximum=1.f;
    int deadzone=0,endpoint=0,sensitivity=100,curve=100;
    bool invert=false,unipolar=false;
    void sanitize(){
        if(!std::isfinite(minimum)||!std::isfinite(center)||!std::isfinite(maximum)||minimum<0||maximum>1||center-minimum<.01f||maximum-center<.01f){minimum=0;center=.5f;maximum=1;}
        deadzone=std::clamp(deadzone,0,40);endpoint=std::clamp(endpoint,0,30);sensitivity=std::clamp(sensitivity,25,200);curve=std::clamp(curve,50,300);
    }
    float process(float raw) const {
        if(!std::isfinite(raw))return unipolar?0.f:.5f;
        raw=std::clamp(raw,minimum,maximum);
        float t=unipolar?(raw-minimum)/(maximum-minimum):raw>=center?(raw-center)/(maximum-center):(raw-center)/(center-minimum);
        float mag=std::abs(t), dz=deadzone*.01f, ep=endpoint*.01f;
        mag=std::clamp((mag-dz)/(1.f-dz-ep),0.f,1.f);
        mag=std::clamp(std::pow(mag,curve*.01f)*sensitivity*.01f,0.f,1.f);
        float out=unipolar?mag:.5f+.5f*std::copysign(mag,t);
        return invert?1.f-out:out;
    }
};
struct Config {
    bool vsync=true; int fov=60, cap=0, master=100, engine=100, cockpit=100;
    std::map<std::string,std::array<Bind,ActionCount>> bindings;
    std::map<std::string,std::map<int,AxisSettings>> axes;
    const AxisSettings& axisSettings(const std::string& id,int index) const {static const AxisSettings defaults{};auto d=axes.find(id);if(d==axes.end())return defaults;auto a=d->second.find(index);return a==d->second.end()?defaults:a->second;}
    Config(){auto& k=bindings["keyboard"];k[Camera]={1,67};k[Increase]={1,16};k[Decrease]={1,17};k[PitchForward]={1,87};k[PitchAft]={1,83};k[RollLeft]={1,65};k[RollRight]={1,68};k[YawLeft]={1,81};k[YawRight]={1,69};}
    void load(const std::filesystem::path& p){
        std::ifstream in(p); std::string tag;
        while(in>>tag){if(tag=="settings") {int v,f,c,m,e,h;if(in>>v>>f>>c>>m>>e>>h){vsync=v!=0;fov=std::clamp(f,45,100);cap=std::clamp(c,0,600);master=std::clamp(m,0,100);engine=std::clamp(e,0,100);cockpit=std::clamp(h,0,100);}}
            else if(tag=="bind"){std::string id;int a,k,i,v,inv;if(in>>std::quoted(id)>>a>>k>>i>>v>>inv && a>=0&&a<ActionCount&&!retired(static_cast<Action>(a))&&k>=0&&k<=4&&i>=0&&i<512)bindings[id][a]={k,i,v,inv!=0};}
            else if(tag=="axis"){std::string id;int i,inv,uni;AxisSettings a;if(in>>std::quoted(id)>>i>>a.minimum>>a.center>>a.maximum>>a.deadzone>>a.endpoint>>a.sensitivity>>a.curve>>inv>>uni && i>=0&&i<512){a.invert=inv!=0;a.unipolar=uni!=0;a.sanitize();axes[id][i]=a;}}
            else {std::string rest;std::getline(in,rest);} }
    }
    bool save(const std::filesystem::path& p)const{
        std::error_code ec;std::filesystem::create_directories(p.parent_path(),ec);std::ofstream out(p,std::ios::trunc);if(!out)return false;
        out<<"settings "<<vsync<<' '<<fov<<' '<<cap<<' '<<master<<' '<<engine<<' '<<cockpit<<'\n';
        for(const auto& [id,arr]:bindings)for(int a=0;a<ActionCount;++a){auto b=arr[a];out<<"bind "<<std::quoted(id)<<' '<<a<<' '<<b.kind<<' '<<b.index<<' '<<b.value<<' '<<b.invert<<'\n';}for(const auto& [id,entries]:axes)for(const auto& [i,a]:entries)out<<"axis "<<std::quoted(id)<<' '<<i<<' '<<std::setprecision(9)<<a.minimum<<' '<<a.center<<' '<<a.maximum<<' '<<a.deadzone<<' '<<a.endpoint<<' '<<a.sensitivity<<' '<<a.curve<<' '<<a.invert<<' '<<a.unipolar<<'\n';out.flush();return bool(out);
    }
};
struct Device { std::string id;std::wstring name;std::vector<float> axes;std::vector<int> buttons,hats; };
struct Snapshot {std::array<bool,256> keys{};std::vector<Device> devices;};
struct Rect {float x,y,w,h;bool contains(float a,float b)const{return a>=x&&b>=y&&a<x+w&&b<y+h;}};
struct Draw {Rect r;unsigned color;std::wstring text;float size=0;bool bold=false;};
struct Hit {Rect r;int id;};
inline std::wstring bindingText(Bind b){if(!b.kind)return L"Unassigned";if(b.kind==1){if(b.index>=65&&b.index<=90)return std::wstring(1,wchar_t(b.index));if(b.index>=112&&b.index<=135)return L"F"+std::to_wstring(b.index-111);if(b.index==16||b.index==160||b.index==161)return L"Shift";if(b.index==17||b.index==162||b.index==163)return L"Ctrl";if(b.index==32)return L"Space";return L"Key "+std::to_wstring(b.index);}if(b.kind==2)return L"Button "+std::to_wstring(b.index+1);if(b.kind==3)return L"Hat "+std::to_wstring(b.index+1)+L" / "+std::to_wstring(b.value);return L"Axis "+std::to_wstring(b.index+1)+(b.invert?L" (inverted)":L"");}
struct Model {
    Config cfg; Page page=Page::Home; std::string selected="keyboard"; int capture=-1,deviceOffset=0; bool selecting=false; Snapshot baseline; std::wstring notice; bool dirty=true,changed=false;
    int axisIndex=0,axisOffset=0,xyX=0,xyY=1; bool axisBindingsPage=false;int bindingOffset=0;
    std::vector<Draw> draws;std::vector<Hit> hits;
    PlaySetup playSetup;
    std::vector<Situation> situations{{"stationary_5000ft",L"Stationary - 5,000 ft"}};
    bool situationOpen=false;
    size_t situationOffset=0;
    const Situation* selectedSituation()const{
        for(const auto& entry:situations)if(!playSetup.situationId.empty()&&entry.id==playSetup.situationId)return &entry;
        return nullptr;
    }
    bool canStart() const {return playSetup.team!=Team::Unselected && selectedSituation() && playSetup.situationId=="stationary_5000ft";}
    void go(Page p){if(p==Page::Controls && page!=Page::Axes){axisBindingsPage=false;bindingOffset=0;}page=p;capture=-1;selecting=false;situationOpen=false;situationOffset=0;notice.clear();dirty=true;}
    void back(){if(page==Page::Play){go(Page::Home);return;}if(selecting){selecting=false;dirty=true;return;}if(capture>=0){capture=-1;notice.clear();dirty=true;return;}if(page==Page::Axes){go(Page::Controls);return;}if(page==Page::Playing||page==Page::Settings)go(Page::Home);else if(page!=Page::Home)go(Page::Settings);}
    const Device* device(const Snapshot& s,const std::string& id)const{for(auto& d:s.devices)if(d.id==id)return &d;return nullptr;}
    void box(Rect r,unsigned color){draws.push_back({r,color,L""});}
    void text(Rect r,std::wstring t,float size,unsigned color=0xE4EBF4,bool bold=false){draws.push_back({r,color,std::move(t),size,bold});}
    void button(Rect r,std::wstring t,int id,bool active=false){box(r,active?0x235D72:0x203040);text({r.x+14,r.y+4,r.w-28,r.h-8},std::move(t),20,0xE4EBF4,true);hits.push_back({r,id});}
    void row(int y,std::wstring label,std::wstring value,int id){box({470,float(y),728,58},0x172432);text({488,float(y+5),350,48},std::move(label),22);button({884,float(y+7),298,44},std::move(value),id);}
    static std::wstring number(float v){if(!std::isfinite(v))return L"N/A";int k=int(std::round(std::clamp(v,0.f,1.f)*1000));return std::to_wstring(k/1000)+L"."+std::to_wstring(1000+k%1000).substr(1);}
    void meter(Rect r,float v,unsigned color){box(r,0x263746);v=std::isfinite(v)?std::clamp(v,0.f,1.f):0.f;box({r.x,r.y,r.w*v,r.h},color);}
    void dot(float x,float y,unsigned c){box({x-3,y-3,6,6},c);}
    void tuneRow(float y,const wchar_t* name,int val,int id,const wchar_t* suffix=L"%"){
        text({875,y,183,32},name,17);text({1060,y,72,32},std::to_wstring(val)+suffix,17,0xE4EBF4,true);
        button({1134,y,48,32},L"-",id);button({1190,y,48,32},L"+",id+1);
    }
    void axisLayout(const Snapshot& s){
        draws.clear();hits.clear();box({0,0,1280,720},0x0B121C);box({0,0,1280,5},0x56BBD4);
        text({30,18,940,54},L"Configure axes",38,0xF0F6FC,true);button({1084,24,154,42},L"Back",4);
        auto d=device(s,selected);text({32,72,1000,36},d?d->name:L"Device disconnected",20,0x75AFC6,true);
        if(!d||d->axes.empty()){text({32,155,1180,50},L"No axis readings available. Connect or move the selected device.",24);return;}
        int n=int(d->axes.size());axisIndex=std::clamp(axisIndex,0,n-1);axisOffset=std::clamp(axisOffset,0,((n-1)/6)*6);xyX=std::clamp(xyX,0,n-1);xyY=std::clamp(xyY,0,n-1);
        const auto& a=cfg.axisSettings(selected,axisIndex);float raw=d->axes[axisIndex];if(!std::isfinite(raw))raw=.5f;float out=a.process(raw);
        box({24,121,286,525},0x101D2B);text({38,128,255,37},L"Physical axes",23,0xF0F6FC,true);
        for(int i=axisOffset;i<std::min(n,axisOffset+6);++i){float y=173.f+(i-axisOffset)*65.f;button({36,y,262,57},L"Axis "+std::to_wstring(i+1),1000+i,i==axisIndex);meter({50,y+42,234,6},d->axes[i],0x56BBD4);}
        button({36,580,120,42},L"Prev",1600);button({170,580,128,42},L"Next",1601);
        box({322,121,535,525},0x101D2B);
        text({340,130,240,34},L"Live XY position",21,0xF0F6FC,true);text({606,130,235,34},L"Response curve",21,0xF0F6FC,true);
        const float y0=184,w=222,x0=340,x1=610;
        auto grid=[&](float x){box({x,y0,w,w},0x0B121C);for(int i=0;i<=4;++i){float q=i*w*.25f;unsigned c=i==2?0x60788D:0x354B60;box({x+q,y0,1,w},c);box({x,y0+q,w,1},c);}};
        grid(x0);grid(x1);
        if(n>=2){auto safe=[](float v){return std::isfinite(v)?std::clamp(v,0.f,1.f):.5f;};float rx=safe(d->axes[xyX]),ry=safe(d->axes[xyY]);float px=cfg.axisSettings(selected,xyX).process(rx),py=cfg.axisSettings(selected,xyY).process(ry);
            dot(x0+rx*w,y0+ry*w,0x9EADBE);float xx=x0+px*w,yy=y0+py*w;box({xx-7,yy-1,14,2},0x56D8ED);box({xx-1,yy-7,2,14},0x56D8ED);
        }else{text({x0+12,y0+85,w-24,55},L"Single-axis device",18,0x9EADBE);}
        for(int i=0;i<=222;++i){float t=float(i)/222.f;float v=a.process(t);box({x1+t*w-1,y0+(1-v)*w-1,3,3},0x56D8ED);}
        dot(x1+std::clamp(raw,0.f,1.f)*w,y0+(1-out)*w,0xF0F6FC);
        if(n>=2){button({340,422,108,35},L"X: "+std::to_wstring(xyX+1),1602);button({454,422,108,35},L"Y: "+std::to_wstring(xyY+1),1603);}
        text({610,412,230,45},L"Raw input  /  Output",17,0x9EADBE);
        text({340,470,480,36},L"Axis "+std::to_wstring(axisIndex+1)+L"  /  live values",21,0xF0F6FC,true);
        text({340,510,135,30},L"Raw",18);meter({450,520,240,12},raw,0x9EADBE);text({700,510,145,30},number(raw),17);
        text({340,552,135,30},L"Processed",18);meter({450,562,240,12},out,0x56D8ED);text({700,552,145,30},number(out),17);
        std::wstring role=L"Unassigned";
        if(auto it=cfg.bindings.find(selected);it!=cfg.bindings.end())for(int j=0;j<ActionCount;++j){auto b=it->second[j];if(b.kind==4&&b.index==axisIndex){role=names[j];break;}}
        text({340,596,505,30},L"Assigned: "+role,16,0x9EADBE);
        box({867,121,389,525},0x101D2B);text({882,128,350,36},L"Axis "+std::to_wstring(axisIndex+1)+L" settings",23,0xF0F6FC,true);
        button({880,171,172,38},a.unipolar?L"Unipolar":L"Centred",1610,a.unipolar);button({1060,171,178,38},a.invert?L"Invert: on":L"Invert: off",1611,a.invert);
        tuneRow(220,a.unipolar?L"Start deadzone":L"Centre deadzone",a.deadzone,1620);tuneRow(260,L"End deadzone",a.endpoint,1622);tuneRow(300,L"Sensitivity",a.sensitivity,1624);tuneRow(340,L"Curve exponent",a.curve,1626);
        text({880,382,350,28},L"Calibration  /  capture position",17,0x75AFC6,true);
        text({880,416,180,30},L"Minimum: "+number(a.minimum),16);button({1080,414,158,34},L"Set min",1630);
        text({880,455,180,30},a.unipolar?L"Centre: unused":L"Centre: "+number(a.center),16);if(!a.unipolar)button({1080,453,158,34},L"Set centre",1631);
        text({880,494,180,30},L"Maximum: "+number(a.maximum),16);button({1080,492,158,34},L"Set max",1632);
        button({880,552,358,44},L"Reset selected axis",1633);
        text({30,658,1200,38},notice.empty()?L"Settings are saved per device and physical axis.":notice,18,0x75AFC6);
    }
    int axisClick(int id,const Snapshot& s){
        if(id==4){back();return id;}auto d=device(s,selected);if(!d||d->axes.empty())return id;int n=int(d->axes.size());
        if(id>=1000&&id<1512){if(id-1000<n){axisIndex=id-1000;notice.clear();}return id;}
        if(id==1600){axisOffset=std::max(0,axisOffset-6);return id;}if(id==1601){if(axisOffset+6<n)axisOffset+=6;return id;}
        if(id==1602){xyX=(xyX+1)%n;if(n>1&&xyX==xyY)xyY=(xyY+1)%n;return id;}if(id==1603){xyY=(xyY+1)%n;if(n>1&&xyY==xyX)xyX=(xyX+1)%n;return id;}
        axisIndex=std::clamp(axisIndex,0,n-1);auto& a=cfg.axes[selected][axisIndex];notice.clear();
        switch(id){case 1610:a.unipolar=!a.unipolar;break;case 1611:a.invert=!a.invert;break;
            case 1620:case 1621:a.deadzone+=id==1620?-1:1;break;case 1622:case 1623:a.endpoint+=id==1622?-1:1;break;
            case 1624:case 1625:a.sensitivity+=id==1624?-5:5;break;case 1626:case 1627:a.curve+=id==1626?-10:10;break;
            case 1630:case 1631:case 1632:{float v=d->axes[axisIndex];if(!std::isfinite(v)){notice=L"Invalid reading.";return id;}v=std::clamp(v,0.f,1.f);AxisSettings candidate=a;if(id==1630)candidate.minimum=v;if(id==1631)candidate.center=v;if(id==1632)candidate.maximum=v;if(candidate.unipolar&&candidate.maximum-candidate.minimum>=.02f)candidate.center=(candidate.minimum+candidate.maximum)*.5f;if(candidate.center-candidate.minimum<.01f||candidate.maximum-candidate.center<.01f){notice=L"Calibration rejected: minimum < centre < maximum required.";return id;}a=candidate;break;}
            case 1633:a=AxisSettings{};break;default:return id;}
        a.sanitize();changed=true;return id;
    }
    void layout(const Snapshot& s){
        if(page==Page::Axes){axisLayout(s);return;}
        draws.clear();hits.clear();box({0,0,1280,720},0x0B121C);box({0,0,1280,5},0x56BBD4);box({0,5,394,715},0x101D2B);box({394,5,1,715},0x354B60);
        text({48,36,330,70},L"DOGFIGHT",48,0xF0F6FC,true);text({50,109,320,32},L"DEVELOPMENT  /  001",17,0x75AFC6,true);
        text({50,640,330,40},L"NATIVE  /  DX12",17,0x75AFC6);if(page!=Page::Play)text({470,656,728,38},notice.empty()?L"Settings are saved automatically.":notice,17,0x75AFC6);
        if(page==Page::Home){text({470,110,720,70},L"Main menu",46,0xF0F6FC,true);text({470,186,720,50},L"Aircraft showcase",23,0x9EADBE);button({470,280,540,68},L"Start Game",1,true);button({470,362,540,68},L"Settings",2);button({470,444,540,60},L"Exit",3);return;}
        if(page==Page::Play){
            button({48,194,298,54},L"Back",4);
            text({470,66,720,70},L"Play",42,0xF0F6FC,true);
            text({470,150,728,36},L"Team",23,0xE4EBF4,true);
            auto teamButton=[&](Rect r,const wchar_t* label,Team team,int id,unsigned color){
                box(r,color);if(playSetup.team==team){box({r.x,r.y,r.w,4},0xE4EBF4);box({r.x,r.y+r.h-4,r.w,4},0xE4EBF4);}
                text({r.x+20,r.y+12,r.w-40,r.h-24},label,28,0xF0F6FC,true);hits.push_back({r,id});
            };
            teamButton({470,196,354,84},L"Blue",Team::Blue,50,playSetup.team==Team::Blue?0x315F98:0x263D60);
            teamButton({844,196,354,84},L"Red",Team::Red,51,playSetup.team==Team::Red?0x97494F:0x502B30);
            text({470,314,728,36},L"Situation",23,0xE4EBF4,true);
            const auto* current=selectedSituation();
            button({470,360,728,54},current?current->name:L"Select situation",52,situationOpen);
            text({1148,367,38,40},situationOpen?L"-":L"+",22,0xE4EBF4,true);
            if(situationOpen){
                if(situations.empty()){
                    box({470,420,728,56},0x172432);
                    text({486,425,696,46},L"No situations available",20,0x9EADBE);
                }else{
                    situationOffset=std::min(situationOffset,((situations.size()-1)/4)*4);
                    const size_t count=std::min<size_t>(4,situations.size()-situationOffset);
                    for(size_t i=0;i<count;++i){const auto& entry=situations[situationOffset+i];button({470,420.f+46.f*float(i),728,42},entry.name,60+int(i),entry.id==playSetup.situationId);}
                    if(situations.size()>4){if(situationOffset>0)button({470,608,170,38},L"Previous",53);if(situationOffset+4<situations.size())button({1028,608,170,38},L"Next",54);}
                }
            }else if(canStart()){
                button({470,480,728,60},L"Start Game",55,true);
            }else{
                box({470,480,728,60},0x172432);text({486,487,696,46},L"Start Game",22,0x9EADBE,true);
            }
            return;
        }
        button({48,194,298,54},L"Back",4);if(page!=Page::Settings){button({48,274,298,50},L"Graphics",5,page==Page::Graphics);button({48,334,298,50},L"Audio",6,page==Page::Audio);button({48,394,298,50},L"Controls",7,page==Page::Controls);}
        if(page==Page::Settings){text({470,66,720,70},L"Settings",42,0xF0F6FC,true);button({470,178,728,68},L"Graphics",5);button({470,262,728,68},L"Audio",6);button({470,346,728,68},L"Controls",7);return;}
        if(page==Page::Graphics){text({470,66,720,70},L"Graphics",42,0xF0F6FC,true);row(170,L"Vertical sync",cfg.vsync?L"On":L"Off",10);row(238,L"Frame limit",cfg.cap?std::to_wstring(cfg.cap)+L" FPS":L"Unlimited",11);row(306,L"Vertical field of view",std::to_wstring(cfg.fov)+L" degrees",12);text({488,390,690,70},L"Internal resolution: 1280 x 720 (current renderer)",20,0x9EADBE);return;}
        if(page==Page::Audio){text({470,66,720,70},L"Audio",42,0xF0F6FC,true);row(170,L"Master volume",std::to_wstring(cfg.master)+L"%",20);row(238,L"Engine volume",std::to_wstring(cfg.engine)+L"%",21);row(306,L"Cockpit volume",std::to_wstring(cfg.cockpit)+L"%",22);text({488,390,690,70},L"Click a value to cycle through volume levels.",20,0x9EADBE);return;}
        if(page==Page::Controls){
            text({470,38,720,58},axisBindingsPage?L"Axis bindings":(bindingOffset?L"Throttle bindings":L"General bindings"),38,0xF0F6FC,true);
            std::wstring name=L"Keyboard";if(selected!="keyboard"){auto d=device(s,selected);name=d?d->name:L"Disconnected device";}
            button({470,104,510,48},name,30,true);button({992,104,206,48},L"Select device",30);
            text({478,156,710,36},capture>=0?(axisBindingsPage?L"Move a physical axis. Esc cancels.":L"Press a button or key. Esc cancels."):(axisBindingsPage?L"Click to assign an axis. I = invert axis, X = clear.":L"Click to assign a button or key. X = clear."),18,0x9EADBE);
            button({48,464,298,50},L"Axis bindings",36,axisBindingsPage);
            button({48,524,298,50},L"General bindings",37,!axisBindingsPage);if(!axisBindingsPage){button({48,584,298,50},L"Flight controls",38,bindingOffset==0);button({48,644,298,50},L"Throttle controls",39,bindingOffset==7);}
            auto& arr=cfg.bindings[selected];
            const Action general[]={PitchForward,PitchAft,RollLeft,RollRight,YawLeft,YawRight,Camera,Increase,Decrease,LeftIncrease,LeftDecrease,RightIncrease,RightDecrease};
            const Action axes[]={PitchAxis,RollAxis,YawAxis,ThrottleAxis,LeftAxis,RightAxis,LookX,LookY};
            const Action* actions=axisBindingsPage?axes:general;
            const int limit=axisBindingsPage?8:7;const int total=axisBindingsPage?8:13;if(axisBindingsPage)bindingOffset=0;else bindingOffset=std::clamp(bindingOffset,0,total-1);const int count=std::min(limit,total-bindingOffset);
            if(axisBindingsPage&&selected=="keyboard"){
                text({483,214,700,44},L"Select a controller to assign analogue axes.",21);
            }else{
                for(int j=0;j<count;++j){Action a=actions[bindingOffset+j];float y=201.f+45*j;box({470,y,728,41},0x172432);text({483,y,306,41},names[a],18);button({790,y+2,288,37},capture==a?L"Waiting for input...":bindingText(arr[a]),100+a,capture==a);if(axisBindingsPage&&arr[a].kind==4)button({1085,y+2,55,37},L"I",300+a,arr[a].invert);button({1145,y+2,53,37},L"X",200+a);}
                if(axisBindingsPage){if(auto d=device(s,selected);d&&!d->axes.empty())button({470,574,350,50},L"Configure axes",35);else text({483,574,690,46},L"Connect the selected device to configure its axes.",18,0x9EADBE);}
                else button({470,540,418,48},bindingOffset?L"Back to flight controls":L"Throttle controls (6)  >>",40);
            }
            if(selecting){hits.clear();box({456,160,756,485},0x101D2B);text({477,168,710,40},L"Connected input devices",22,0xF0F6FC,true);std::vector<std::wstring> labels{L"Keyboard"};for(auto& d:s.devices)labels.push_back(d.name);int last=std::min(int(labels.size()),deviceOffset+6);for(int i=deviceOffset;i<last;++i)button({477,214.f+50.f*(i-deviceOffset),700,44},labels[i],400+i);button({477,540,135,48},L"Previous",32);button({622,540,135,48},L"Next",33);button({1038,540,139,48},L"Cancel",34);}
        }
    }
    int click(float x,float y,const Snapshot& s){for(auto h:hits)if(h.r.contains(x,y)){int id=h.id;dirty=true;if(page==Page::Axes)return axisClick(id,s);if(id==35){axisIndex=axisOffset=xyX=0;xyY=1;go(Page::Axes);}else if(id==36||id==37){axisBindingsPage=(id==36);bindingOffset=0;capture=-1;selecting=false;notice.clear();}else if(id==38||id==39||id==40){bindingOffset=id==38?0:id==39?7:(bindingOffset?0:7);capture=-1;notice.clear();}else if(id==1)go(Page::Play);else if(page==Page::Play&&id>=50&&id<=63){
            if(id==50||id==51){playSetup.team=id==50?Team::Blue:Team::Red;situationOpen=false;}
            else if(id==52){situationOpen=!situationOpen;}
            else if(id==55&&!situationOpen&&canStart()){go(Page::Playing);}
            else if(situationOpen&&id==53){if(situationOffset>=4)situationOffset-=4;}
            else if(situationOpen&&id==54){if(situationOffset+4<situations.size())situationOffset+=4;}
            else if(situationOpen&&id>=60){size_t i=situationOffset+size_t(id-60);if(i<situations.size()){playSetup.situationId=situations[i].id;situationOpen=false;}}
        }else if(id==2)go(Page::Settings);else if(id==4)back();else if(id==5)go(Page::Graphics);else if(id==6)go(Page::Audio);else if(id==7)go(Page::Controls);else if(id==10){cfg.vsync=!cfg.vsync;changed=true;}else if(id==11){int caps[]={0,30,60,120,165,240,300,600};int n=0;while(n<8&&caps[n]!=cfg.cap)++n;cfg.cap=caps[(n+1)%8];changed=true;}else if(id==12){cfg.fov=cfg.fov>=100?45:std::min(100,cfg.fov+5);changed=true;}else if(id>=20&&id<=22){int& v=id==20?cfg.master:id==21?cfg.engine:cfg.cockpit;v=v>=100?0:std::min(100,v+10);changed=true;}else if(id==30){selecting=true;deviceOffset=0;capture=-1;notice.clear();}else if(id==32){deviceOffset=std::max(0,deviceOffset-6);}else if(id==33){if(deviceOffset+6<int(s.devices.size()+1))deviceOffset+=6;}else if(id==34){selecting=false;}else if(id>=400){int i=id-400;if(i==0)selected="keyboard";else if(size_t(i-1)<s.devices.size())selected=s.devices[i-1].id;selecting=false;capture=-1;}else if(id>=100&&id<100+ActionCount){capture=id-100;baseline=s;notice.clear();}else if(id>=200&&id<200+ActionCount){cfg.bindings[selected][id-200]={};capture=-1;changed=true;}else if(id>=300&&id<300+ActionCount){auto& b=cfg.bindings[selected][id-300];b.invert=!b.invert;changed=true;}return id;}return 0;}
    void finish(Bind b){auto& arr=cfg.bindings[selected];for(int i=0;i<ActionCount;++i)if(i!=capture&&bindingConflict(static_cast<Action>(i),static_cast<Action>(capture))&&arr[i].kind&&same(arr[i],b)){notice=L"Already assigned to "+std::wstring(names[i])+L". Clear it first.";capture=-1;dirty=true;return;}arr[capture]=b;capture=-1;notice=L"Assignment saved.";dirty=changed=true;}
    void pollCapture(const Snapshot& s){if(capture<0)return;if(selected=="keyboard"){if(isAxis(static_cast<Action>(capture)))return;for(int i=1;i<256;++i)if(i!=27&&s.keys[i]&&!baseline.keys[i]){finish({1,i});return;}}else {auto d=device(s,selected),old=device(baseline,selected);if(!d||!old)return;if(isAxis(static_cast<Action>(capture))){int best=-1;float delta=.23f;for(size_t i=0;i<d->axes.size()&&i<old->axes.size();++i){float v=std::abs(d->axes[i]-old->axes[i]);if(v>delta){best=int(i);delta=v;}}if(best>=0)finish({4,best});}else{for(size_t i=0;i<d->buttons.size()&&i<old->buttons.size();++i)if(d->buttons[i]&&!old->buttons[i]){finish({2,int(i)});return;}for(size_t i=0;i<d->hats.size()&&i<old->hats.size();++i)if(d->hats[i]&&d->hats[i]!=old->hats[i]){finish({3,int(i),d->hats[i]});return;}}}}
    bool down(Action a,const Snapshot& s)const{if(retired(a))return false;for(auto& [id,arr]:cfg.bindings){auto b=arr[a];if(id=="keyboard"){if(b.kind==1&&b.index<256&&s.keys[b.index])return true;}else if(auto d=device(s,id)){if(b.kind==2&&size_t(b.index)<d->buttons.size()&&d->buttons[b.index])return true;if(b.kind==3&&size_t(b.index)<d->hats.size()&&d->hats[b.index]==b.value)return true;}}return false;}
    bool axis(Action a,const Snapshot& s,float& out)const{if(retired(a))return false;for(auto& [id,arr]:cfg.bindings){auto b=arr[a];if(b.kind!=4)continue;if(auto d=device(s,id);d&&size_t(b.index)<d->axes.size()){out=cfg.axisSettings(id,b.index).process(d->axes[b.index]);if(b.invert)out=1-out;return true;}}return false;}
};
struct ThrottleChannels {
    float both=.25f,left=.25f,right=.25f;
    void update(const Model& m,const Snapshot& s,float dt,int selectedAircraft){
        const float step=std::clamp(dt,0.f,.1f)*.55f;
        // Shared controls (Shift/Ctrl by default) work for either aircraft.
        // Blue's independent engine bindings remain available for fine control;
        // a physical throttle axis takes priority over keyboard increments.
        auto channel=[&](float previous,Action axis,Action inc,Action dec,bool shared){
            float v=0;
            if(m.axis(axis,s,v))return std::clamp(v,0.f,1.f);
            const bool up=m.down(inc,s)||(shared&&m.down(Increase,s));
            const bool down=m.down(dec,s)||(shared&&m.down(Decrease,s));
            return std::clamp(previous+step*(float(up)-float(down)),0.f,1.f);
        };
        if(selectedAircraft==0){
            left=channel(left,LeftAxis,LeftIncrease,LeftDecrease,true);
            right=channel(right,RightAxis,RightIncrease,RightDecrease,true);
        }else{
            both=channel(both,ThrottleAxis,Increase,Decrease,false);
        }
    }
};
} // namespace dogui