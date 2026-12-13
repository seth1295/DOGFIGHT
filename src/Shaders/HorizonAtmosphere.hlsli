// Shared horizon presentation between the fullscreen sky and distant water.
// Returns display-referred RGB for the R8G8B8A8_UNORM backbuffer.
// Keep the sky's established palette; below the sea horizon it uses the same
// horizon colour rather than clearing to black between far ocean tiles.
#ifndef DOGFIGHT_HORIZON_ATMOSPHERE_HLSLI
#define DOGFIGHT_HORIZON_ATMOSPHERE_HLSLI

float3 HorizonAtmosphere(float3 rayDir, float3 sunDir, float3 sunColor)
{
    rayDir = normalize(rayDir);
    float t = pow(saturate(rayDir.y), 0.45);
    float3 horizonCol = float3(0.26, 0.44, 0.68);
    float3 zenithCol  = float3(0.03, 0.10, 0.26);
    float3 sky = lerp(horizonCol, zenithCol, t);

    float sunAmt = max(dot(rayDir, normalize(sunDir)), 0.0);
    sky += sunColor * pow(sunAmt, 256.0) * 0.35;
    sky += sunColor * smoothstep(0.9992, 0.9997, sunAmt) * 4.0;

    return pow(max(sky, 0.0), 1.0 / 2.2);
}
#endif
