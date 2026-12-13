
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
