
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
