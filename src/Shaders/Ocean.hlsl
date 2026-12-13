// Ocean.hlsl - infinite Gerstner ocean for D3D12 (SM 5.1+ / 6.x). No textures, no compute.
// Convention: left-handed, Y up, metres. All positions are CAMERA-RELATIVE.
// Entry points: VSMain/PSMain (ocean), VSSky/PSSky (optional background sky).
// Ship interaction lives in Wake.hlsli.

#define OCEAN_WAVES      48      // must match OceanCPU.h
#define OCEAN_GEO_WAVES  28      // longest N waves displace geometry; all 48 affect normals
#define OCEAN_GRID       32.0    // quads per tile edge, must match OceanCPU.h
#define OCEAN_TAU        6.28318530718
#define OCEAN_PI         3.14159265359
// The swap chain is LDR (R8G8B8A8_UNORM), so tonemap here (as the old ocean_*.cso did).
#ifndef OCEAN_TONEMAP
#define OCEAN_TONEMAP
#endif

cbuffer OceanCB : register(b0)
{
    row_major float4x4 gViewProj;          // view (rotation only, no translation) * proj
    float3 gSunDir;        float gCameraHeight;   // towards sun, normalised | camY - seaLevel
    float3 gSunColor;      float gChoppiness;     // linear HDR | 0..1
    float3 gDeepColor;     float gRoughness;      // linear | base GGX alpha
    float3 gScatterColor;  float gFogDensity;     // linear | per metre
    float2 gWaveOrigin;    float gFoamThreshold;  float gFoamStrength;
    float4 gCamRight;                             // sky pass only: right * tan(fovY/2) * aspect
    float4 gCamUp;                                // sky pass only: up * tan(fovY/2)
    float4 gCamForward;                           // sky pass only
    float4 gWaves[OCEAN_WAVES];                   // kx, kz, amplitude, phase (longest first)
    // MERIDIAN wake block: mirrors ocean::OceanCB in OceanCPU.h.
    float4 gShipPose;      // camera-relative ship X, Z | sin(heading), cos(heading)
    float4 gShipMotion;    // signed speed m/s | wavelength m | path node count | wave amplitude
    float4 gWakeBounds;    // camera-relative min X, min Z, max X, max Z
    float4 gWakeParams;    // x = enabled
    float4 gWakeA[32];     // camera-relative X, Z | path distance m | wave amplitude
    float4 gWakeB[32];     // turbulence strength | wash half width m
};

#include "Wake.hlsli"
#include "HorizonAtmosphere.hlsli"

struct VSIn
{
    float2 grid : POSITION;    // 0..OCEAN_GRID
    float4 tile : TILE;        // per instance: xy = camera-relative min corner XZ, z = size in metres, w unused
};

struct VSOut
{
    float4 pos     : SV_Position;
    float3 relPos  : TEXCOORD0;   // displaced, camera-relative
    float2 wavePos : TEXCOORD1;   // undisplaced, wrapped world XZ
};

// ---------------------------------------------------------------- vertex
VSOut VSMain(VSIn v)
{
    float size = v.tile.z;
    float cell = size / OCEAN_GRID;

    // CDLOD morph: odd vertices slide onto the parent grid before the LOD switches.
    float2 xz = v.tile.xy + v.grid * cell;
    float  d  = length(float3(xz.x, gCameraHeight, xz.y));
    float  morph = saturate((d - 6.0 * size) / (2.0 * size));
    float2 g  = v.grid - frac(v.grid * 0.5) * 2.0 * morph;
    xz = v.tile.xy + g * cell;

    // Vertex spacing as a continuous function of distance (not of tile), so no cracks.
    float spacing = max(length(float3(xz.x, gCameraHeight, xz.y)) / 128.0, 0.5);
    float2 wp = xz + gWaveOrigin;

    float3 disp = 0.0;
    for (int i = 0; i < OCEAN_GEO_WAVES; ++i)
    {
        float4 w = gWaves[i];
        float k = length(w.xy);
        float fade = saturate((OCEAN_TAU / k) / (2.0 * spacing) - 1.0);
        float s, c;
        sincos(dot(w.xy, wp) + w.w, s, c);
        disp.xz -= (w.xy / k) * (gChoppiness * w.z * fade * s);
        disp.y  += w.z * fade * c;
    }

    // Ship waves are placed at the displaced position so they stay on the hull.
    float2 at = xz + disp.xz;
    if (WakeInBounds(at))
    {
        float geo = saturate(12.0 / (2.0 * spacing) - 1.0);
        if (geo > 0.0) disp.y += geo * WakeHeight(at, FindTrack(at));
    }

    VSOut o;
    o.relPos  = float3(xz.x + disp.x, disp.y - gCameraHeight, xz.y + disp.z);
    o.wavePos = wp;
    o.pos     = mul(float4(o.relPos, 1.0), gViewProj);
    return o;
}

// ---------------------------------------------------------------- sky (replace with your cubemap)
float3 OceanSky(float3 dir)
{
    float h = saturate(dir.y);
    float3 col = lerp(float3(0.55, 0.68, 0.80), float3(0.07, 0.20, 0.48), pow(h, 0.45));
    float sd = saturate(dot(dir, gSunDir));
    col += gSunColor * (0.02 * pow(sd, 8.0) + 0.06 * pow(sd, 256.0));
    return col;
}

float3 OceanOutput(float3 col)
{
#ifdef OCEAN_TONEMAP   // for LDR back buffers; leave undefined if your engine tonemaps
    col = saturate((col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14));
    col = pow(col, 1.0 / 2.2);
#endif
    return col;
}

// ---------------------------------------------------------------- foam noise (tiles every 2048 m)
float OceanHash(int2 p, int period)
{
    uint2 q = uint2(p & (period - 1));
    uint h = q.x * 1597334673u ^ q.y * 3812015801u;
    h = (h ^ (h >> 16)) * 2246822519u;
    return float(h >> 8) * (1.0 / 16777216.0);
}

float OceanNoise(float2 p, int period)
{
    int2 i = int2(floor(p));
    float2 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = OceanHash(i, period),              b = OceanHash(i + int2(1, 0), period);
    float c = OceanHash(i + int2(0, 1), period), e = OceanHash(i + int2(1, 1), period);
    return lerp(lerp(a, b, f.x), lerp(c, e, f.x), f.y);
}

// ---------------------------------------------------------------- pixel
float4 PSMain(VSOut p) : SV_Target
{
    float2 dpx = ddx(p.wavePos), dpy = ddy(p.wavePos);

    float2 slope = 0.0;
    float  jxx = 1.0, jzz = 1.0, jxz = 0.0, height = 0.0;
    float  lostVariance = 0.0;   // slope detail too small for this pixel -> becomes roughness

    for (int i = 0; i < OCEAN_WAVES; ++i)
    {
        float4 w = gWaves[i];
        float k = length(w.xy);
        float phasePerPixel = abs(dot(w.xy, dpx)) + abs(dot(w.xy, dpy));
        float fade = saturate(2.0 - phasePerPixel * (2.0 / OCEAN_PI));
        float ka = k * w.z;
        lostVariance += 0.5 * ka * ka * (1.0 - fade * fade);
        if (fade <= 0.0) continue;

        float s, c;
        sincos(dot(w.xy, p.wavePos) + w.w, s, c);
        float2 dir = w.xy / k;
        float q = gChoppiness * ka * fade * c;
        slope  -= w.xy * (w.z * fade * s);
        jxx    -= q * dir.x * dir.x;
        jzz    -= q * dir.y * dir.y;
        jxz    -= q * dir.x * dir.y;
        height += w.z * fade * c;
    }

    // Ship waves: add their slope and height before the normal is built.
    float2 ship = 0.0;      // x = foam, y = entrained air
    float footprint = max(length(dpx), length(dpy));
    if (WakeInBounds(p.relPos.xz))
    {
        WakeTrack track = FindTrack(p.relPos.xz);
        float h = WakeHeight(p.relPos.xz, track);
        float resolve = saturate(2.0 - footprint / 3.0);
        if (resolve > 0.0)
            slope += WakeSlope(p.relPos.xz, track, h) * resolve;
        height += h;
        ship = WakeFoam(p.relPos.xz, track);
    }

    float3 tx = float3(jxx, slope.x, jxz);
    float3 tz = float3(jxz, slope.y, jzz);
    float3 N = normalize(cross(tz, tx));

    float dist = length(p.relPos);
    float3 V = -p.relPos / dist;
    float3 L = gSunDir;
    N = normalize(N + V * max(0.0, 0.02 - dot(N, V)));   // avoid back-facing normals

    float alpha = sqrt(gRoughness * gRoughness + 2.0 * lostVariance);
    float NoV = saturate(dot(N, V));
    float NoL = saturate(dot(N, L));

    // Reflection
    float fresnel = 0.02 + 0.98 * pow(1.0 - NoV, 5.0) / (1.0 + 4.0 * alpha);
    float3 R = reflect(-V, N);
    R.y = abs(R.y);
    float3 reflection = OceanSky(normalize(R));

    // Water body + fake subsurface scattering through crests
    float3 ambient = OceanSky(float3(0.0, 1.0, 0.0));
    float backlit = pow(saturate(dot(V.xz, -L.xz)), 3.0);
    float crest = saturate(height * 0.45 + 0.35);
    float3 body = gDeepColor * (ambient * 2.0 + gSunColor * 0.15 * saturate(L.y));
    body += gScatterColor * gSunColor * crest * (0.04 + 0.22 * backlit) * (0.4 + 0.6 * NoV);

    float3 color = lerp(body, reflection, fresnel);

    // Sun glitter (GGX)
    float3 H = normalize(V + L);
    float NoH = saturate(dot(N, H));
    float a2 = alpha * alpha;
    float den = NoH * NoH * (a2 - 1.0) + 1.0;
    float D = a2 / (OCEAN_PI * den * den);
    float Fh = 0.02 + 0.98 * pow(1.0 - saturate(dot(V, H)), 5.0);
    float spec = D * Fh * NoL / max(4.0 * lerp(NoV, 1.0, alpha), 0.1);
    color += gSunColor * min(spec, 20.0);

    // Foam where the surface folds (Jacobian determinant gets small)
    float J = jxx * jzz - jxz * jxz;
    float foam = saturate((gFoamThreshold - J) * gFoamStrength);
    float px = max(length(dpx), length(dpy));
    float n1 = lerp(OceanNoise(p.wavePos * 1.0, 2048), 0.5, saturate(px * 1.0));
    float n2 = lerp(OceanNoise(p.wavePos * 4.0, 8192), 0.5, saturate(px * 4.0));
    foam *= smoothstep(0.15, 0.85, n1 * 0.6 + n2 * 0.4);
    float3 foamColor = 0.75 * (ambient + gSunColor * 0.25 * (0.3 + 0.7 * NoL));
    color = lerp(color, foamColor, foam);

    // Ship white water: world anchored, so it stays behind as the ship moves on.
    if (ship.x + ship.y > 0.002)
    {
        float2 world = p.relPos.xz + gWaveOrigin;
        float c1 = lerp(OceanNoise(world * 0.25, 512), 0.5, saturate(footprint * 0.25));
        float c2 = lerp(OceanNoise(world, 2048), 0.5, saturate(footprint));
        float c3 = lerp(OceanNoise(world * 4.0, 8192), 0.5, saturate(footprint * 4.0));
        float grain = c1 * 0.45 + c2 * 0.35 + c3 * 0.20;
        float3 aerated = gScatterColor * gSunColor * 0.22 + ambient * float3(0.05, 0.16, 0.17);
        color = lerp(color, aerated, saturate(ship.y * (0.45 + 0.5 * c1)));
        float white = smoothstep(0.78 - 0.72 * ship.x, 1.02 - 0.55 * ship.x, grain) * saturate(ship.x * 1.6);
        color = lerp(color, foamColor * (0.9 + 0.25 * c3), white * 0.95);
    }

    // Keep visible water shaded as water regardless of aircraft altitude.
    // The old 10-80 km distance fade turned most of the ocean into flat sky
    // at high altitude. Limit matching to a thin ANGULAR strip at the horizon.
    // Blend display-space colours to preserve the seamless sky/ocean join.
    float fog = 1.0 - exp(-dist * gFogDensity);
    float3 horizonDir = normalize(float3(-V.x, 0.0, -V.z) + float3(0.0, 1e-4, 0.0));
    color = lerp(color, OceanSky(horizonDir), fog);
    float3 waterDisplay = OceanOutput(color);
    float3 viewRay = normalize(p.relPos);
    float belowHorizon = saturate(-viewRay.y);
    float horizonFade = 1.0 - smoothstep(0.0015, 0.013, belowHorizon);
    float3 skyDisplay = HorizonAtmosphere(viewRay, gSunDir, gSunColor);
    return float4(lerp(waterDisplay, skyDisplay, horizonFade), 1.0);
}

// ---------------------------------------------------------------- fullscreen sky pass: SAME source and horizon atmosphere as water
struct SkyOut { float4 pos : SV_Position; float3 ray : TEXCOORD0; };

SkyOut VSSky(uint id : SV_VertexID)
{
    float2 ndc = float2((id << 1) & 2, id & 2) * 2.0 - 1.0;
    SkyOut o;
    o.pos = float4(ndc, 0.0, 1.0);   // reverse-Z far depth; sky PSO has depth testing disabled.
    o.ray = gCamForward.xyz + gCamRight.xyz * ndc.x + gCamUp.xyz * ndc.y;
    return o;
}

float4 PSSky(SkyOut p) : SV_Target
{
    return float4(HorizonAtmosphere(normalize(p.ray), gSunDir, gSunColor), 1.0);
}
