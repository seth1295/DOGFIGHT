cbuffer OceanCB : register(b0) {
    float4x4 viewProj;
    float3   sunDir;
    float    cameraHeight;
    float3   sunColor;
    float    choppiness;
    float3   deepColor;
    float    roughness;
    float3   scatterColor;
    float    fogDensity;
    float2   waveOrigin;
    float    foamThreshold;
    float    foamStrength;
    float4   camRight;
    float4   camUp;
    float4   camForward;
};

#include "HorizonAtmosphere.hlsli"

struct VSOut {
    float4 pos : SV_Position;
    float2 uv  : TEXCOORD0;
};

VSOut VSMain(uint vid : SV_VertexID) {
    float2 p = float2((vid == 1) ? 3.0 : -1.0, (vid == 2) ? 3.0 : -1.0);
    VSOut o;
    o.pos = float4(p, 0.999999, 1.0);
    o.uv = p * 0.5 + 0.5;
    return o;
}

float4 PSMain(VSOut i) : SV_Target {
    float2 ndc = i.uv * 2.0 - 1.0;

    float3 rayDir = normalize(
        camForward.xyz +
        ndc.x * camRight.xyz +
        ndc.y * camUp.xyz
    );

    return float4(HorizonAtmosphere(rayDir, sunDir, sunColor), 1.0);
}
