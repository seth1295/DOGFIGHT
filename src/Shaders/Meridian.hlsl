
cbuffer ShipDraw : register(b0) {
    row_major float4x4 mvp;
    row_major float4x4 normalTransform;
};
struct In { float3 p:POSITION; float3 n:NORMAL; float3 c:COLOR; };
struct Out { float4 pos:SV_Position; float3 n:NORMAL; float3 c:COLOR; };
Out VSMain(In v) {
    Out o;
    o.pos=mul(float4(v.p,1),mvp);
    o.n=mul(float4(v.n,0),normalTransform).xyz;
    o.c=v.c;
    return o;
}
float4 PSMain(Out v):SV_Target {
    float3 n=normalize(v.n);
    float3 sun=normalize(float3(-.4,.85,-.35));
    float light=.35+.82*saturate(dot(n,sun));
    float3 col=saturate(v.c*light);
    return float4(col,1);
}
