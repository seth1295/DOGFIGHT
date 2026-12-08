#pragma once
#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <vector>
#include <initializer_list>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <cstdint>

namespace jetshowcase {
using Microsoft::WRL::ComPtr;
using namespace DirectX;
struct V { float x,y,z; };
inline V operator+(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline V operator-(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline V operator*(V a,float s){return {a.x*s,a.y*s,a.z*s};}
inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline V unit(V a){float l=std::sqrt(dot(a,a));return l>1e-7f?a*(1.f/l):V{0,1,0};}
struct Vertex { V p,n,c; };
struct Ring { float z,rx,ry,y; };
constexpr float tau=6.28318530718f;
struct Mesh {
    std::vector<Vertex> v;
    void tri(V a,V b,V c,V color,V outward){
        V n=cross(b-a,c-a);
        if(dot(n,n)<1e-12f)return;
        if(dot(n,outward)<0){V t=b;b=c;c=t;n=n*(-1);}
        n=unit(n);v.push_back({a,n,color});v.push_back({b,n,color});v.push_back({c,n,color});
    }
    void quad(V a,V b,V c,V d,V color,V outward){tri(a,b,c,color,outward);tri(a,c,d,color,outward);}
    // Elliptical sections, closed at both ends; all coordinates local to the model.
    void loft(std::initializer_list<Ring> input,V origin,V color,int sides=32,float openFrom=1.e8f,float openTo=-1.e8f,bool canopyShell=false){
        std::vector<Ring> rings(input);
        auto p=[&](const Ring& r,int i){float a=tau*float(i)/float(sides);return origin+V{r.rx*std::cos(a),r.y+r.ry*std::sin(a),r.z};};
        for(size_t j=0;j+1<rings.size();++j){
            for(int i=0;i<sides;++i){
                float a=tau*(float(i)+.5f)/float(sides);
                // Omit upper shell faces only within the cockpit opening.
                if(canopyShell && std::sin(a)<0.f)continue;
                if(rings[j].z>=openFrom && rings[j+1].z<=openTo && std::sin(a)>.38f)continue;
                V out{std::cos(a),std::sin(a),0};
                quad(p(rings[j],i),p(rings[j],i+1),p(rings[j+1],i+1),p(rings[j+1],i),color,out);
            }
        }
        if(canopyShell)return;
        for(int i=0;i<sides;++i){
            const auto& a=rings.front();const auto& b=rings.back();
            tri(origin+V{0,a.y,a.z},p(a,i),p(a,i+1),color,{0,0,-1});
            tri(origin+V{0,b.y,b.z},p(b,i+1),p(b,i),color,{0,0,1});
        }
    }
    // Closed, tapered polygon extrusion for wings, fins and surface details.
    void panel(std::initializer_list<V> points,V half,V color){
        std::vector<V> p(points);V center{0,0,0};
        for(V a:p)center=center+a;center=center*(1.f/float(p.size()));
        for(size_t i=1;i+1<p.size();++i){
            tri(p[0]+half,p[i]+half,p[i+1]+half,color,half);
            tri(p[0]-half,p[i]-half,p[i+1]-half,color,half*(-1));
        }
        for(size_t i=0;i<p.size();++i){size_t j=(i+1)%p.size();
            quad(p[i]-half,p[j]-half,p[j]+half,p[i]+half,color,(p[i]+p[j])*.5f-center);
        }
    }
    void box(V a,V b,V c){panel({{a.x,0,a.z},{b.x,0,a.z},{b.x,0,b.z},{a.x,0,b.z}}, {0,(b.y-a.y)*.5f,0},c);}
    void append(const Mesh& m,V offset,float yaw){
        float s=std::sin(yaw),c=std::cos(yaw);
        auto rot=[&](V a){return V{a.x*c+a.z*s,a.y,-a.x*s+a.z*c};};
        for(auto a:m.v)v.push_back({rot(a.p)+offset,rot(a.n),a.c});
    }
};
inline void block(Mesh& m,V center,V extent,V col){
    Mesh p;p.box({-extent.x,-extent.y,-extent.z},{extent.x,extent.y,extent.z},col);m.append(p,center,0);
}
// Decorative, non-functional fictional external stores.
inline void displayStore(Mesh& m,V p,V color){
    m.loft({{-1.3f,.12f,.12f,0},{-.95f,.19f,.19f,0},{.65f,.19f,.19f,0},{1.05f,.10f,.10f,0},{1.34f,.015f,.015f,0}},p,color,20);
    V accent{.19f,.22f,.24f};
    for(float s:{-1.f,1.f}){
        m.panel({p+V{s*.12f,0,-1.15f},p+V{s*.40f,0,-1.05f},p+V{s*.40f,0,-.73f},p+V{s*.12f,0,-.47f}}, {0,.025f,0},accent);
        m.panel({p+V{0,s*.12f,-1.15f},p+V{0,s*.40f,-1.05f},p+V{0,s*.40f,-.73f},p+V{0,s*.12f,-.47f}}, {.025f,0,0},accent);
    }
}
// A negative red channel identifies an unlit display face in the existing mesh shader.
inline void poweredDisplay(Mesh& m,float x,float y,float z,float w,float h,float lean,V glow){
    V bezel{.075f,.085f,.095f};
    auto face=[&](float hw,float hh,float depth,V color){
        V a{x-hw,y-hh,z-depth-lean*.5f},b{x+hw,y-hh,z-depth-lean*.5f};
        V c{x+hw,y+hh,z-depth+lean*.5f},d{x-hw,y+hh,z-depth+lean*.5f};
        m.quad(a,b,c,d,color,{0,0,-1});
    };
    face(w+.022f,h+.022f,.012f,bezel);
    face(w,h,.020f,glow);
}
// Closed low-poly control shaft with independent orthogonal cross sections.
inline void controlShaft(Mesh& m,V a,V b,float r0,float r1,V col){
    const V axis=unit(b-a);
    const V ref=std::abs(axis.y)>.90f?V{0,0,1}:V{0,1,0};
    const V u=unit(cross(axis,ref)),v=unit(cross(axis,u));
    for(int i=0;i<8;++i){
        float p=tau*i/8.f,q=tau*(i+1)/8.f;
        V d=u*std::cos(p)+v*std::sin(p),e=u*std::cos(q)+v*std::sin(q);
        m.quad(a+d*r0,a+e*r0,b+e*r1,b+d*r1,col,d+e);
        m.tri(a,a+e*r0,a+d*r0,col,axis*(-1));
        m.tri(b,b+d*r1,b+e*r1,col,axis);
    }
}
inline void cockpitInterior(Mesh& m,bool red){
    const V tub{.21f,.23f,.25f}, trim{.33f,.35f,.37f}, dark{.13f,.145f,.16f};
    const V skin=red?V{.59f,.14f,.12f}:V{.13f,.33f,.59f};
    const float rear=red?.5f:.8f, front=red?3.f:3.7f;
    const float width=red?.56f:.62f;
    const float dash=red?2.76f:3.12f;
    block(m,{0,.22f,1.82f},{width,.10f,1.12f},tub);
    // Join the open fuselage edge to the cockpit rim with a continuous deck.
    const float rx0=red?1.35f:1.44f,rx1=red?.88f:.92f;
    const float ry0=red?1.07f:.96f,ry1=red?.84f:.76f;
    const float y1=red?0.f:.02f;
    auto section=[&](float z,float s){
        float t=(z-rear)/(front-rear);
        float rx=rx0+(rx1-rx0)*t,ry=ry0+(ry1-ry0)*t;
        return V{s*rx*std::cos(tau/20.f),y1*t+ry*std::sin(tau/20.f),z};
    };
    auto rim=[&](float z,float s){
        float t=(z-rear)/(front-rear);
        return V{s*(width-.06f*t),.84f-.18f*t,z};
    };
    for(float s:{-1.f,1.f}){
        V a=section(rear,s),b=section(front,s),c=rim(front,s),d=rim(rear,s);
        m.quad(a,b,c,d,skin,{0,1,0});
        V e{s*(width-.14f),.59f,rear},f{s*(width-.19f),.59f,front};
        m.quad(d,c,f,e,trim,{0,1,0});
        m.quad(e,f,{f.x,.31f,f.z},{e.x,.31f,e.z},tub,{-s,0,0});
    }
    // Low seat behind the eye, and a single narrow centre stick pedestal.
    block(m,{0,.39f,.83f},{.30f,.13f,.38f},dark);
    block(m,{0,.72f,.64f},{.30f,.37f,.10f},trim);
    block(m,{0,.35f,1.99f},{.115f,.055f,.115f},dark);
    controlShaft(m,{0,.40f,1.98f},{0,.68f,2.07f},.032f,.026f,trim);
    controlShaft(m,{0,.66f,2.065f},{0,.75f,2.085f},.046f,.043f,dark);
    controlShaft(m,{0,.75f,2.085f},{0,.81f,2.08f},.043f,.055f,dark);
    controlShaft(m,{0,.81f,2.08f},{0,.835f,2.08f},.055f,.037f,dark);
    // Integrated sloped fascia, flush bezels, no floating glare shield.
    const float z=dash, lean=.12f, cy=.83f;
    const float outer=width-.015f, bot=.46f,top=1.10f;
    auto faceZ=[&](float y){return z+(y-cy)*lean/.32f;};
    V a{-outer,bot,faceZ(bot)},b{outer,bot,faceZ(bot)},
      c{outer-.055f,top-.055f,faceZ(top-.055f)},d{outer-.14f,top,faceZ(top)},
      e{-outer+.14f,top,faceZ(top)},f{-outer+.055f,top-.055f,faceZ(top-.055f)};
    m.panel({a,b,c,d,e,f},{0,0,.025f},tub);
    m.quad(e,d,d+V{0,-.07f,.22f},e+V{0,-.07f,.22f},dark,{0,1,0});
    m.quad(a,b,{b.x,.32f,b.z+.08f},{a.x,.32f,a.z+.08f},tub,{0,0,-1});
    const V glow=red?V{-.14f,.20f,.24f}:V{-.105f,.20f,.27f};
    if(red){
        poweredDisplay(m,-.355f,cy,z-.035f,.14f,.16f,lean,glow);
        poweredDisplay(m,0,cy,z-.035f,.155f,.16f,lean,glow);
        poweredDisplay(m,.355f,cy,z-.035f,.14f,.16f,lean,glow);
    }else{
        poweredDisplay(m,-.405f,cy,z-.035f,.145f,.15f,lean*.30f/.32f,glow);
        poweredDisplay(m,0,cy,z-.035f,.205f,.16f,lean,glow);
        poweredDisplay(m,.405f,cy,z-.035f,.145f,.15f,lean*.30f/.32f,glow);
    }
    // Fixed throttle base; the moving assembly is drawn separately exactly once.
    const float tx=-width+(red?.14f:.19f);
    block(m,{tx,red?.575f:.625f,2.13f},{.095f,.115f,.235f},dark);
    block(m,{tx,red?.691f:.741f,2.13f},{.047f,.008f,.185f},trim);
}
inline Mesh blueJet(){
    Mesh m;
    V blue{.13f,.33f,.59f}, light{.26f,.48f,.72f}, dark{.065f,.13f,.23f}, metal{.31f,.35f,.39f}, glass{.055f,.17f,.22f}, white{.72f,.77f,.80f};
    m.loft({{-8.6f,1.24f,.65f,0},{-6.5f,1.62f,.91f,0},{-3.3f,1.82f,1.03f,0},{.8f,1.44f,.96f,0},{3.7f,.92f,.76f,.02f},{6.1f,.64f,.55f,0},{8.1f,.27f,.26f,-.10f},{9.4f,.025f,.025f,-.14f}}, {},blue,40,.8f,3.7f);
    m.loft({{6.05f,.64f,.55f,0},{8.1f,.275f,.265f,-.10f},{9.45f,.014f,.014f,-.14f}}, {},dark,32);
    cockpitInterior(m,false);
    // Separate broad shoulder nacelles and swept wing planform.
    for(float s:{-1.f,1.f}){
        V o{s*1.45f,-.16f,0};
        m.loft({{-8.8f,.72f,.70f,0},{-7.9f,.85f,.81f,0},{-4.9f,.96f,.92f,0},{-.4f,.89f,.83f,0},{1.6f,.65f,.63f,0}},o,blue,32);
        m.loft({{-9.05f,.61f,.60f,0},{-8.7f,.74f,.70f,0},{-8.15f,.76f,.72f,0}},o,metal,32);
        m.loft({{-9.07f,.53f,.52f,0},{-9.03f,.53f,.52f,0}},o,{.035f,.045f,.052f},32);
        m.panel({{s*1.25f,-.05f,3.0f},{s*6.9f,-.02f,-1.8f},{s*7.05f,-.02f,-3.35f},{s*2.1f,-.05f,-4.9f},{s*1.25f,-.05f,-3.6f}}, {0,.13f,0},blue);
        m.panel({{s*2.2f,.09f,-3.4f},{s*6.8f,.12f,-2.55f},{s*7.0f,.12f,-3.30f},{s*2.15f,.09f,-4.9f}}, {0,.028f,0},dark);
        m.panel({{s*1.25f,.15f,-5.6f},{s*4.0f,.19f,-7.0f},{s*4.2f,.19f,-8.2f},{s*1.2f,.15f,-8.7f}}, {0,.09f,0},light);
        m.panel({{s*1.28f,.47f,-4.0f},{s*1.98f,3.3f,-6.65f},{s*2.06f,3.3f,-8.05f},{s*1.31f,.48f,-8.0f}}, {.10f,0,0},blue);
        m.panel({{s*1.98f,2.63f,-6.45f},{s*2.12f,3.34f,-6.72f},{s*2.12f,3.34f,-8.0f},{s*2.04f,2.63f,-7.86f}}, {.11f,0,0},white);
        for(float x:{3.4f,5.55f}){
            block(m,{s*x,-.30f,-1.8f},{.13f,.17f,.65f},dark);
            displayStore(m,{s*x,-.72f,-1.7f},white);
        }
        m.panel({{s*5.65f,.14f,-1.65f},{s*6.4f,.14f,-2.30f},{s*6.1f,.14f,-2.65f},{s*5.35f,.14f,-2.02f}}, {0,.012f,0},white);
    }
    displayStore(m,{0,-1.43f,-1.3f},white);
    return m;
}
inline Mesh redJet(){
    Mesh m;
    V red{.59f,.14f,.12f}, pale{.78f,.27f,.22f}, dark{.24f,.065f,.065f}, metal{.32f,.34f,.37f}, glass{.055f,.12f,.17f}, white{.72f,.73f,.72f};
    m.loft({{-8.8f,.88f,.81f,0},{-7.0f,1.2f,.94f,0},{-4.0f,1.55f,1.10f,0},{.5f,1.35f,1.07f,0},{3.0f,.88f,.84f,0},{5.5f,.57f,.54f,-.06f},{8.4f,.12f,.12f,-.16f},{9.0f,.018f,.018f,-.16f}}, {},red,40,.5f,3.0f);
    m.loft({{5.5f,.58f,.55f,-.06f},{8.4f,.13f,.13f,-.16f},{9.06f,.012f,.012f,-.16f}}, {},dark,32);
    cockpitInterior(m,true);
    m.loft({{-9.1f,.72f,.70f,0},{-8.75f,.93f,.86f,0},{-8.1f,.97f,.87f,0}}, {},metal,32);
    m.loft({{-9.12f,.62f,.60f,0},{-9.08f,.62f,.60f,0}}, {},{.035f,.04f,.045f},32);
    m.panel({{0,.65f,-3.1f},{0,4.0f,-6.0f},{0,3.8f,-7.6f},{0,.66f,-8.1f}}, {.14f,0,0},red);
    m.panel({{0,3.02f,-5.55f},{0,4.05f,-6.02f},{0,3.85f,-7.6f},{0,2.82f,-7.45f}}, {.15f,0,0},pale);
    for(float s:{-1.f,1.f}){
        m.panel({{s*.9f,-.10f,3.4f},{s*6.85f,-.12f,-5.6f},{s*6.45f,-.12f,-6.6f},{s*1.0f,-.10f,-7.25f}}, {0,.15f,0},red);
        m.panel({{s*1.0f,.06f,-5.9f},{s*6.1f,.04f,-5.75f},{s*6.45f,.04f,-6.6f},{s*1.0f,.06f,-7.25f}}, {0,.025f,0},dark);
        m.loft({{-3.7f,.47f,.52f,0},{-1.0f,.64f,.70f,0},{1.0f,.58f,.64f,0},{2.3f,.49f,.53f,0}}, {s*1.06f,-.39f,0},dark,24);
        for(float x:{2.6f,4.95f}){
            block(m,{s*x,-.37f,-3.65f},{.13f,.17f,.67f},dark);
            displayStore(m,{s*x,-.80f,-3.65f},white);
        }
        m.panel({{s*4.8f,.07f,-4.3f},{s*5.55f,.07f,-5.2f},{s*5.17f,.07f,-5.50f},{s*4.4f,.07f,-4.6f}}, {0,.012f,0},white);
    }
    displayStore(m,{0,-1.55f,-1.7f},white);
    return m;
}
inline Mesh buildCockpitGlass(){
    Mesh result,blueGlass,redGlass;
    V glass{.08f,.17f,.22f};
    blueGlass.loft({{-.15f,.16f,.08f,.84f},{.8f,.70f,.54f,1.04f},{2.1f,.76f,.73f,1.05f},{3.5f,.56f,.50f,.96f},{4.65f,.06f,.03f,.70f}}, {},glass,32,1.e8f,-1.e8f,true);
    redGlass.loft({{.15f,.08f,.04f,.88f},{1.15f,.57f,.51f,1.04f},{2.25f,.65f,.60f,1.05f},{3.4f,.49f,.43f,.95f},{4.45f,.045f,.03f,.66f}}, {},glass,32,1.e8f,-1.e8f,true);
    result.append(blueGlass,{-12,13,5},2.48f);
    result.append(redGlass,{12,13,5},-2.48f);
    return result;
}
inline Mesh cockpitDynamicControls(bool red,float throttle){
    Mesh m;
    const V metal{.30f,.32f,.34f}, grip{.115f,.125f,.14f};
    const float t=throttle<0?0:(throttle>1?1:throttle);
    const float tx=-(red?.56f:.62f)+(red?.14f:.19f);
    const V pivot{tx,red?.69f:.74f,2.13f};
    const float angle=(2.f*t-1.f)*.72f;
    const V axis{0,std::cos(angle),std::sin(angle)};
    const V tip=pivot+axis*.17f;
    controlShaft(m,pivot,tip,.026f,.024f,metal);
    // The grip rotates rigidly with the lever and remains attached at its tip.
    const V sideways{1,0,0};
    controlShaft(m,tip-sideways*.072f,tip+sideways*.072f,.044f,.044f,grip);
    controlShaft(m,tip+sideways*.072f,tip+sideways*.09f,.044f,.033f,grip);
    return m;
}
inline Mesh buildDynamicCockpitControls(float throttle){
    Mesh result;
    result.append(cockpitDynamicControls(false,throttle),{-12,13,5},2.48f);
    result.append(cockpitDynamicControls(true,throttle),{12,13,5},-2.48f);
    return result;
}
inline Mesh buildMap(){
    Mesh m;
    V deck{.28f,.30f,.32f}, edge{.12f,.15f,.17f}, stripe{.75f,.72f,.52f};
    block(m,{0,8,2},{34,1,29},deck);
    for(float x:{-32.f,32.f})for(float z:{-24.f,26.f})block(m,{x,2,z},{1.25f,5,1.25f},edge);
    for(float x:{-33.f,33.f})block(m,{x,9.025f,2},{.14f,.025f,28},stripe);
    for(float z:{-25.f,29.f})block(m,{0,9.025f,z},{32,.025f,.14f},stripe);
    for(float x:{-12.f,12.f}){
        V team=x<0?V{.17f,.43f,.77f}:V{.73f,.18f,.16f};
        for(float s:{-1.f,1.f}){
            block(m,{x+s*9.5f,9.04f,5},{.13f,.04f,12},team);
            block(m,{x,9.04f,5+s*12},{9.5f,.04f,.13f},team);
        }
        for(int i=0;i<5;++i)block(m,{x,9.035f,-5.f+5.f*i},{.07f,.035f,1},stripe);
    }
    m.append(blueJet(),{-12,13,5},2.48f);
    m.append(redJet(),{12,13,5},-2.48f);
    return m;
}
inline void hr(HRESULT h,const char* what){if(FAILED(h))throw std::runtime_error(what);}
inline ComPtr<ID3DBlob> compile(const char* code,const char* entry,const char* target){
    ComPtr<ID3DBlob> bytecode,errors;
    HRESULT h=D3DCompile(code,std::strlen(code),"JetShowcase",nullptr,nullptr,entry,target,D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&bytecode,&errors);
    if(FAILED(h)){if(errors)OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));throw std::runtime_error("JetShowcase shader compilation failed");}
    return bytecode;
}
class ExhaustVisual {
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pso;
public:
    void Initialize(ID3D12Device* device,const D3D12_GRAPHICS_PIPELINE_STATE_DESC& oceanDesc){
        static const char* shader=R"HLSL(
cbuffer PlumeConstants : register(b0) {
    row_major float4x4 mvp;
    float3 origin; float plumeLength;
    float3 axis; float width;
    float3 side; float throttle;
    float time; float seed; float2 unused;
};
struct O { float4 pos:SV_Position; float2 uv:TEXCOORD0; };
O VSMain(uint id:SV_VertexID){
    float u=(id==1||id==2||id==4)?1.0:0.0;
    float v=(id==2||id==4||id==5)?1.0:-1.0;
    O o;
    o.pos=mul(float4(origin+axis*(u*plumeLength)+side*(v*width),1),mvp);
    o.uv=float2(u,v);
    return o;
}
float4 PSMain(O i):SV_Target {
    float u=saturate(i.uv.x);
    float wiggle=sin(24*u-13*time+seed)*0.07*u;
    float envelope=(0.52+0.55*sin(u*3.14159))*pow(max(1-u,0.0),0.60);
    float r=abs(i.uv.y-wiggle)/max(envelope,0.006);
    float edge=1-smoothstep(0.57,1.0,r);
    float core=exp(-r*r*7.0);
    float pulse=0.82+0.18*sin(46*u-25*time+seed);
    float detail=0.90+0.10*sin(93*u+8*i.uv.y-33*time+seed);
    float fade=pow(max(1-u,0.0),1.4);
    float3 blue=float3(0.11,0.43,1.0);
    float3 amber=float3(1.0,0.36,0.075);
    float3 tint=lerp(blue,amber,smoothstep(0.52,0.95,throttle)*smoothstep(0.10,0.68,u));
    float3 hot=lerp(tint,float3(0.85,0.94,1.0),core*0.92);
    float opacity=edge*fade*pulse*detail*(0.12+0.78*throttle);
    return float4(hot*opacity,0.0);
}
)HLSL";
        auto vs=compile(shader,"VSMain","vs_5_0"),ps=compile(shader,"PSMain","ps_5_0");
        D3D12_ROOT_PARAMETER param{};
        param.ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        param.Constants.ShaderRegister=0;param.Constants.Num32BitValues=32;
        param.ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
        D3D12_ROOT_SIGNATURE_DESC rd{};rd.NumParameters=1;rd.pParameters=&param;
        rd.Flags=D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        ComPtr<ID3DBlob> blob,err;
        hr(D3D12SerializeRootSignature(&rd,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&err),"Serialize exhaust root");
        hr(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root)),"Create exhaust root");
        auto desc=oceanDesc;desc.pRootSignature=root.Get();desc.InputLayout={nullptr,0};
        desc.VS={vs->GetBufferPointer(),vs->GetBufferSize()};desc.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
        desc.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        desc.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
        auto& b=desc.BlendState.RenderTarget[0];
        b.BlendEnable=TRUE;b.LogicOpEnable=FALSE;
        b.SrcBlend=D3D12_BLEND_ONE;b.DestBlend=D3D12_BLEND_ONE;b.BlendOp=D3D12_BLEND_OP_ADD;
        b.SrcBlendAlpha=D3D12_BLEND_ZERO;b.DestBlendAlpha=D3D12_BLEND_ONE;b.BlendOpAlpha=D3D12_BLEND_OP_ADD;
        b.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        hr(device->CreateGraphicsPipelineState(&desc,IID_PPV_ARGS(&pso)),"Create exhaust PSO");
    }
    void Draw(ID3D12GraphicsCommandList* cl,const XMFLOAT4X4& matrix,V camera,float throttle,float time){
        struct Constants {XMFLOAT4X4 matrix; V origin;float length;V axis;float width;V side;float throttle;float time,seed,pad0,pad1;};
        static_assert(sizeof(Constants)==32*sizeof(float),"Plume constant layout");
        cl->SetPipelineState(pso.Get());cl->SetGraphicsRootSignature(root.Get());
        cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        auto nozzle=[&](V aircraft,float yaw,V local,float scale,float seed){
            const float s=std::sin(yaw),c=std::cos(yaw);
            auto rotate=[&](V p){return V{p.x*c+p.z*s,p.y,-p.x*s+p.z*c};};
            V origin=aircraft+rotate(local);
            V axis=rotate({0,0,-1});
            V side=cross(axis,camera-origin);
            if(dot(side,side)<1e-5f)side=cross(axis,{0,1,0});
            side=unit(side);
            Constants k{matrix,origin,scale*(0.65f+7.0f*throttle),axis,scale*(0.67f+0.30f*throttle),side,throttle,time,seed,0,0};
            cl->SetGraphicsRoot32BitConstants(0,32,&k,0);
            cl->DrawInstanced(6,1,0,0);
        };
        // Use exactly the existing static showcase transforms and decorative nozzle positions.
        nozzle({-12,13,5},2.48f,{-1.45f,-.16f,-9.09f},1.0f,0.0f);
        nozzle({-12,13,5},2.48f,{ 1.45f,-.16f,-9.09f},1.0f,2.1f);
        nozzle({12,13,5},-2.48f,{0,0,-9.14f},1.18f,4.3f);
    }
};
class Scene {
    ExhaustVisual exhaust;
    ComPtr<ID3D12PipelineState> canopyPso;
    ComPtr<ID3D12Resource> canopyVB;
    D3D12_VERTEX_BUFFER_VIEW canopyView{};
    UINT canopyCount=0;
    ComPtr<ID3D12Resource> controlsVB;
    D3D12_VERTEX_BUFFER_VIEW controlsView{};
    void* controlsMapped=nullptr;
    UINT controlsCapacity=0;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pso;
    ComPtr<ID3D12Resource> vb;
    D3D12_VERTEX_BUFFER_VIEW view{};
    UINT count=0;
public:
    void Initialize(ID3D12Device* device,const D3D12_GRAPHICS_PIPELINE_STATE_DESC& oceanDesc){
        static const char* shader=R"HLSL(
cbuffer DrawConstants : register(b0) { row_major float4x4 mvp; };
struct In {float3 p:POSITION;float3 n:NORMAL;float3 c:COLOR;};
struct Out {float4 p:SV_Position;float3 n:NORMAL;float3 c:COLOR;};
Out VSMain(In i){Out o;o.p=mul(float4(i.p,1),mvp);o.n=i.n;o.c=i.c;return o;}
float4 PSMain(Out i):SV_Target {
    if(i.c.x<0) return float4(-i.c.x,i.c.y,i.c.z,1);
    float3 n=normalize(i.n);
    float3 l=normalize(float3(-.4,.85,-.35));
    float sun=saturate(dot(n,l));
    float sky=.36+.13*saturate(n.y);
    return float4(saturate(i.c*(sky+.80*sun)),1);
}
)HLSL";
        auto vs=compile(shader,"VSMain","vs_5_0"), ps=compile(shader,"PSMain","ps_5_0");
        D3D12_ROOT_PARAMETER param{};param.ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        param.Constants.ShaderRegister=0;param.Constants.Num32BitValues=20;param.ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
        D3D12_ROOT_SIGNATURE_DESC rd{};rd.NumParameters=1;rd.pParameters=&param;rd.Flags=D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        ComPtr<ID3DBlob> blob,err;hr(D3D12SerializeRootSignature(&rd,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&err),"Serialize JetShowcase root");
        hr(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root)),"Create JetShowcase root");
        D3D12_INPUT_ELEMENT_DESC layout[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,24,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}};
        auto desc=oceanDesc;desc.pRootSignature=root.Get();desc.InputLayout={layout,3};
        desc.VS={vs->GetBufferPointer(),vs->GetBufferSize()};desc.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
        desc.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        hr(device->CreateGraphicsPipelineState(&desc,IID_PPV_ARGS(&pso)),"Create JetShowcase PSO");
        Mesh mesh=buildMap();count=static_cast<UINT>(mesh.v.size());
        UINT bytes=count*static_cast<UINT>(sizeof(Vertex));
        D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_UPLOAD;heap.CreationNodeMask=1;heap.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC buffer{};buffer.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;buffer.Width=bytes;buffer.Height=1;buffer.DepthOrArraySize=1;buffer.MipLevels=1;buffer.SampleDesc.Count=1;buffer.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        hr(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&buffer,D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&vb)),"Create JetShowcase geometry buffer");
        void* data=nullptr;D3D12_RANGE noRead{0,0};hr(vb->Map(0,&noRead,&data),"Map JetShowcase geometry");
        std::memcpy(data,mesh.v.data(),bytes);vb->Unmap(0,nullptr);
        view={vb->GetGPUVirtualAddress(),bytes,static_cast<UINT>(sizeof(Vertex))};
        // Transparent canopy: Fresnel tint and reflected sky, no depth writes.
        static const char* glassShader=R"HLSL(
cbuffer DrawConstants : register(b0) { row_major float4x4 mvp; float3 camera; float pad; };
struct In {float3 p:POSITION;float3 n:NORMAL;float3 c:COLOR;};
struct Out {float4 p:SV_Position;float3 n:NORMAL;float3 world:TEXCOORD0;};
Out VSMain(In i){Out o;o.p=mul(float4(i.p,1),mvp);o.n=i.n;o.world=i.p;return o;}
float4 PSMain(Out i):SV_Target {
    float3 n=normalize(i.n),v=normalize(camera-i.world);
    // Face the normal toward the viewer for interior and exterior views.
    const bool inside=dot(n,v)<0;
    n=inside?-n:n;
    float f=.04+.96*pow(1-saturate(dot(n,v)),5);
    float3 r=reflect(-v,n);
    float3 sky=lerp(float3(.25,.38,.52),float3(.12,.25,.47),saturate(r.y));
    float3 tint=lerp(float3(.08,.17,.22),sky,f);
    if(inside) return float4(.12,.20,.27,.028+.018*f);
    return float4(tint,.09+.43*f);
}
)HLSL";
        auto gvs=compile(glassShader,"VSMain","vs_5_0"),gps=compile(glassShader,"PSMain","ps_5_0");
        auto gd=desc;
        gd.VS={gvs->GetBufferPointer(),gvs->GetBufferSize()};
        gd.PS={gps->GetBufferPointer(),gps->GetBufferSize()};
        gd.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
        auto& blend=gd.BlendState.RenderTarget[0];
        blend.BlendEnable=TRUE;blend.LogicOpEnable=FALSE;
        blend.SrcBlend=D3D12_BLEND_SRC_ALPHA;blend.DestBlend=D3D12_BLEND_INV_SRC_ALPHA;
        blend.BlendOp=D3D12_BLEND_OP_ADD;
        blend.SrcBlendAlpha=D3D12_BLEND_ONE;blend.DestBlendAlpha=D3D12_BLEND_INV_SRC_ALPHA;
        blend.BlendOpAlpha=D3D12_BLEND_OP_ADD;
        hr(device->CreateGraphicsPipelineState(&gd,IID_PPV_ARGS(&canopyPso)),"Create canopy PSO");
        Mesh canopy=buildCockpitGlass();canopyCount=static_cast<UINT>(canopy.v.size());
        const UINT glassBytes=canopyCount*static_cast<UINT>(sizeof(Vertex));
        buffer.Width=glassBytes;
        hr(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&buffer,D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&canopyVB)),"Create canopy buffer");
        void* glassData=nullptr;
        hr(canopyVB->Map(0,&noRead,&glassData),"Map canopy buffer");
        std::memcpy(glassData,canopy.v.data(),glassBytes);canopyVB->Unmap(0,nullptr);
        canopyView={canopyVB->GetGPUVirtualAddress(),glassBytes,static_cast<UINT>(sizeof(Vertex))};
                const UINT controlBytes=256u*1024u;
        buffer.Width=controlBytes;
        hr(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&buffer,D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&controlsVB)),"Create cockpit controls buffer");
        hr(controlsVB->Map(0,&noRead,&controlsMapped),"Map cockpit controls buffer");
        controlsCapacity=controlBytes;
        controlsView={controlsVB->GetGPUVirtualAddress(),0u,static_cast<UINT>(sizeof(Vertex))};
        exhaust.Initialize(device,oceanDesc);
    }
    void Draw(ID3D12GraphicsCommandList* cl,const XMMATRIX& cameraRelativeVP,double x,double y,double z,float throttle,float time){
        XMFLOAT4X4 matrix;
        XMStoreFloat4x4(&matrix,XMMatrixTranslation(float(-x),float(-y),float(-z))*cameraRelativeVP);
        cl->SetPipelineState(pso.Get());cl->SetGraphicsRootSignature(root.Get());
        cl->SetGraphicsRoot32BitConstants(0,16,&matrix,0);
        cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cl->IASetVertexBuffers(0,1,&view);cl->DrawInstanced(count,1,0,0);
                {
            Mesh controls=buildDynamicCockpitControls(throttle);
            const UINT controlCount=static_cast<UINT>(controls.v.size());
            const UINT controlBytes=controlCount*static_cast<UINT>(sizeof(Vertex));
            if(controlsMapped && controlBytes<=controlsCapacity){
                std::memcpy(controlsMapped,controls.v.data(),controlBytes);
                controlsView.SizeInBytes=controlBytes;
                cl->SetPipelineState(pso.Get());cl->SetGraphicsRootSignature(root.Get());
                cl->SetGraphicsRoot32BitConstants(0,16,&matrix,0);
                cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                cl->IASetVertexBuffers(0,1,&controlsView);cl->DrawInstanced(controlCount,1,0,0);
            }
        }
        exhaust.Draw(cl,matrix,{float(x),float(y),float(z)},throttle,time);
        cl->SetPipelineState(canopyPso.Get());cl->SetGraphicsRootSignature(root.Get());
        cl->SetGraphicsRoot32BitConstants(0,16,&matrix,0);
        float eye[4]={float(x),float(y),float(z),0};
        cl->SetGraphicsRoot32BitConstants(0,4,eye,16);
        cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cl->IASetVertexBuffers(0,1,&canopyView);cl->DrawInstanced(canopyCount,1,0,0);
    }
};
} // namespace jetshowcase