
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
