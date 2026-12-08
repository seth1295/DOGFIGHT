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

    if (rayDir.y <= 0.0) {
        return float4(0.0, 0.0, 0.0, 1.0);
    }

    float t = saturate(pow(rayDir.y, 0.45));
    float3 horizonCol = float3(0.26, 0.44, 0.68);
    float3 zenithCol  = float3(0.03, 0.10, 0.26);
    float3 sky = lerp(horizonCol, zenithCol, t);

    float3 sDir = normalize(sunDir);
    float sunAmt = max(dot(rayDir, sDir), 0.0);
    sky += sunColor * pow(sunAmt, 256.0) * 0.35;
    sky += sunColor * smoothstep(0.9992, 0.9997, sunAmt) * 4.0;

    // Basic sRGB gamma for UNORM backbuffer
    sky = pow(max(sky, 0.0), 1.0 / 2.2);
    return float4(sky, 1.0);
}
