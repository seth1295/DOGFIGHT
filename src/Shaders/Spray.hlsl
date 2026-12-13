// Spray.hlsl - MERIDIAN bow spray. Camera-facing quads, no vertex buffer, no textures.
// CPU side: src/ships/MeridianSprayRenderer.h + MeridianWake.h.
cbuffer SprayDraw : register(b0) {
    row_major float4x4 viewProj;   // camera-relative
    float4 camRight;               // unit vectors
    float4 camUp;
    float4 light;                  // rgb = foam colour (same as ocean foam)
};

struct Drop { float3 pos; float size; float alpha; float seed; float2 pad; };
StructuredBuffer<Drop> drops : register(t0);

struct Out { float4 pos : SV_Position; float2 uv : TEXCOORD0; float alpha : TEXCOORD1; float seed : TEXCOORD2; };

Out VSMain(uint vid : SV_VertexID, uint instance : SV_InstanceID)
{
    static const float2 corner[6] = {
        float2(-1, -1), float2(-1, 1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(1, -1) };
    Drop d = drops[instance];
    float2 c = corner[vid];
    float3 p = d.pos + (camRight.xyz * c.x + camUp.xyz * c.y) * d.size;
    Out o;
    o.pos = mul(float4(p, 1.0), viewProj);
    o.uv = c;
    o.alpha = d.alpha;
    o.seed = d.seed;
    return o;
}

float Hash(float2 p)
{
    return frac(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453);
}

float Clumps(float2 p)
{
    float2 i = floor(p), f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(Hash(i), Hash(i + float2(1, 0)), f.x),
                lerp(Hash(i + float2(0, 1)), Hash(i + float2(1, 1)), f.x), f.y);
}

float4 PSMain(Out v) : SV_Target
{
    float r2 = dot(v.uv, v.uv);
    if (r2 >= 1.0) discard;
    float soft = (1.0 - r2) * (1.0 - r2);
    // Two octaves of noise tear the puff into ragged water and mist.
    float2 q = v.uv + v.seed * 41.0;
    float n = Clumps(q * 3.0) * 0.6 + Clumps(q * 7.0) * 0.4;
    float a = v.alpha * soft * (0.25 + 1.9 * smoothstep(0.42, 0.72, n));
    return float4(saturate(light.rgb), saturate(a));
}
