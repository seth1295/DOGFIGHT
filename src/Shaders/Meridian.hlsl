cbuffer ShipDraw : register(b0) {
    row_major float4x4 mvp;
    row_major float4x4 normalTransform;
};
// Wet hull band. Mirrors meridian::HullWetCB (MeridianWake.h). Heights are model Y.
cbuffer ShipWet : register(b1) {
    float4 wetStation[32];   // -X water now, -X wet line, +X water now, +X wet line
    float4 wetParams;        // x = enabled, y = speed 0..1
};
struct In { float3 p:POSITION; float3 n:NORMAL; float3 c:COLOR; };
struct Out { float4 pos:SV_Position; float3 n:NORMAL; float3 c:COLOR; float3 local:TEXCOORD0; };
Out VSMain(In v) {
    Out o;
    o.pos=mul(float4(v.p,1),mvp);
    o.n=mul(float4(v.n,0),normalTransform).xyz;
    o.c=v.c;
    o.local=v.p;
    return o;
}
float WetNoise(float2 p) {
    float2 i=floor(p), f=frac(p);
    f=f*f*(3-2*f);
    float a=frac(sin(dot(i,float2(12.9898,78.233)))*43758.5453);
    float b=frac(sin(dot(i+float2(1,0),float2(12.9898,78.233)))*43758.5453);
    float c=frac(sin(dot(i+float2(0,1),float2(12.9898,78.233)))*43758.5453);
    float d=frac(sin(dot(i+float2(1,1),float2(12.9898,78.233)))*43758.5453);
    return lerp(lerp(a,b,f.x),lerp(c,d,f.x),f.y);
}
float4 PSMain(Out v):SV_Target {
    float3 n=normalize(v.n);
    float3 sun=normalize(float3(-.4,.85,-.35));
    float light=.35+.82*saturate(dot(n,sun));
    float3 col=saturate(v.c*light);
    if(wetParams.x>0.5 && v.local.y<22.0) {
        // Must match kWetZMin / kWetZMax.
        float f=clamp((v.local.z+104.0)/216.0*31.0, 0.0, 30.999);
        int i=(int)f;
        float4 s=lerp(wetStation[i],wetStation[i+1],frac(f));
        float2 side=v.local.x<0?s.xy:s.zw;          // x = water now, y = wetted up to
        float ragged=(WetNoise(float2(v.local.z*0.9,v.local.y*2.0))-0.5)*0.5;
        float soaked=1-smoothstep(side.x-0.1,side.x+0.25,v.local.y+ragged*0.4);
        float damp=1-smoothstep(side.y-0.35,side.y+0.15,v.local.y+ragged);
        float wet=max(soaked,damp*0.85);
        // Wet paint is darker and picks up a sky sheen at grazing angles.
        float sheen=pow(1-saturate(abs(n.y)),2)*0.10+pow(saturate(dot(n,sun)),8)*0.18;
        col=lerp(col,col*0.48+float3(0.45,0.58,0.72)*sheen,wet);
        // Thin foam lip where the sea meets the paint.
        float lip=1-saturate(abs(v.local.y-side.x-0.12)/0.32);
        float speckle=smoothstep(0.42,0.75,WetNoise(float2(v.local.z*1.7,v.local.y*3.5)));
        col=lerp(col,float3(0.82,0.87,0.9),lip*speckle*(0.35+0.55*wetParams.y));
    }
    return float4(col,1);
}
