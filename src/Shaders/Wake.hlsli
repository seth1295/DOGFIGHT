// Wake.hlsli - MERIDIAN bow wave, curved wake, hull foam and propeller wash.
// Included by Ocean.hlsl. CPU side: src/ships/MeridianWake.h (constants must match).
// All XZ positions are CAMERA-RELATIVE metres, like the rest of the ocean.
#ifndef DOGFIGHT_WAKE_HLSLI
#define DOGFIGHT_WAKE_HLSLI

#define WAKE_NODES 32
#define HULL_POINTS 22
#define SHIP_BOW_Z    110.2    // stem at the 11 m waterline, ship-local metres
#define SHIP_STERN_Z (-101.6)  // transom at the waterline
#define SHIP_PROP_Z  (-101.5)

// Half-breadth of meridian.shipmesh sliced at y = 11 m: (z, half-breadth).
static const float2 kHull[HULL_POINTS] = {
    float2(-101.62, 10.60), float2(-100.50, 11.92), float2(-98.0, 13.38), float2(-95.0, 14.27),
    float2(-90.0, 15.03),   float2(-82.0, 15.65),   float2(-70.0, 16.01), float2(-55.0, 16.09),
    float2(0.0, 16.10),     float2(45.0, 15.99),    float2(60.0, 15.72),  float2(68.0, 15.31),
    float2(75.0, 14.48),    float2(80.0, 13.43),    float2(85.0, 12.06),  float2(90.0, 10.09),
    float2(95.0, 7.52),     float2(100.0, 4.71),    float2(104.0, 2.58),  float2(107.0, 1.17),
    float2(109.0, 0.50),    float2(110.2, 0.08)
};

struct WakeTrack {
    float  dist;      // metres from the sailed path
    float  arc;       // metres of path between here and the current propeller
    float  amp;       // wave amplitude scale
    float  strength;  // turbulence: > 0 ahead, < 0 astern propulsion
    float  width;     // half width of the churned water
    float2 away;      // gradient of dist
    float2 back;      // gradient of arc
};

float ShipHalfBeam(float lz)
{
    if (lz <= kHull[0].x) return kHull[0].y;
    for (int i = 1; i < HULL_POINTS; ++i)
        if (lz <= kHull[i].x)
            return lerp(kHull[i - 1].y, kHull[i].y, (lz - kHull[i - 1].x) / (kHull[i].x - kHull[i - 1].x));
    return 0.0;
}

// Ship local: x = across, z = towards the bow.
float2 ShipLocal(float2 rel)
{
    float2 d = rel - gShipPose.xy;
    float s = gShipPose.z, c = gShipPose.w;
    return float2(d.x * c - d.y * s, d.x * s + d.y * c);
}

// Horizontal distance outside the waterline (negative inside the hull).
float HullDistance(float2 l)
{
    if (l.y > SHIP_BOW_Z)   return length(float2(l.x, l.y - SHIP_BOW_Z));
    if (l.y < SHIP_STERN_Z) return length(float2(max(abs(l.x) - kHull[0].y, 0.0), SHIP_STERN_Z - l.y));
    return abs(l.x) - ShipHalfBeam(l.y);
}

bool WakeInBounds(float2 rel)
{
    return gShipMotion.z >= 0.0 && gWakeParams.x > 0.5 &&
           rel.x >= gWakeBounds.x && rel.y >= gWakeBounds.y &&
           rel.x <= gWakeBounds.z && rel.y <= gWakeBounds.w;
}

// Nearest point on the recorded path, so the wake bends when the ship turns.
WakeTrack FindTrack(float2 rel)
{
    WakeTrack t;
    t.dist = 1e5; t.arc = 0.0; t.amp = 0.0; t.strength = 0.0; t.width = 1.0;
    t.away = float2(1.0, 0.0); t.back = float2(0.0, 1.0);
    int count = (int)gShipMotion.z;
    for (int i = 0; i + 1 < count; ++i)
    {
        float4 a = gWakeA[i], b = gWakeA[i + 1];
        float2 ab = b.xy - a.xy;
        float len2 = dot(ab, ab);
        if (len2 < 0.01) continue;
        float u = saturate(dot(rel - a.xy, ab) / len2);
        float2 d = rel - (a.xy + ab * u);
        float dist = length(d);
        if (dist >= t.dist) continue;
        // Nothing lies ahead of the propeller end of the path.
        if (i == 0 && u <= 0.0 && dot(rel - a.xy, ab) < -12.0 * sqrt(len2)) continue;
        t.dist = dist;
        t.arc = lerp(a.z, b.z, u);
        t.amp = lerp(a.w, b.w, u);
        t.strength = lerp(gWakeB[i].x, gWakeB[i + 1].x, u);
        t.width = lerp(gWakeB[i].y, gWakeB[i + 1].y, u);
        t.away = d / max(dist, 0.001);
        t.back = ab / sqrt(len2);
    }
    return t;
}

// Kelvin system: s = metres behind the source, n = metres off the path.
float KelvinHeight(float s, float n, float lambda)
{
    if (s <= 0.0) return 0.0;
    float arm = 2.0 + 0.3536 * s;              // tan(19.47 degrees)
    float w = 5.0 + 0.035 * s;
    float d = n - arm;
    float h = 0.85 * exp(-(d * d) / (w * w)) * cos(6.2831853 * d / (0.66 * lambda))
            * sqrt(40.0 / (40.0 + s));
    float inside = saturate((arm - n) / (0.25 * arm + 4.0));
    h += 0.20 * inside * cos(6.2831853 * s / lambda) * sqrt(60.0 / (60.0 + s))
         * smoothstep(40.0, 120.0, s);
    return h * smoothstep(4.0, 30.0, s);
}

// How much of the near-ship (rigid) frame to use instead of the path frame.
float NearShipWeight(float2 l)
{
    return smoothstep(SHIP_STERN_Z - 14.0, SHIP_STERN_Z + 14.0, l.y) *
           (1.0 - smoothstep(110.0, 150.0, abs(l.x)));
}

// Surface height added by the ship, metres.
float WakeHeight(float2 rel, WakeTrack t)
{
    float2 l = ShipLocal(rel);
    float lambda = max(gShipMotion.y, 8.0);
    float L = SHIP_BOW_Z - SHIP_STERN_Z;
    float nearW = NearShipWeight(l);

    float amp = gShipMotion.w;                  // (speed / 12 kn)^2, 0 when stopped/astern
    float s = SHIP_BOW_Z - l.y;
    float n = abs(l.x);
    float hNear = amp * (KelvinHeight(s, n, lambda) + 0.55 * KelvinHeight(s - L, n, lambda));

    // Water piled against the stem and running down the shoulders.
    float e = max(HullDistance(l), 0.0);
    float pile = 1.55 * exp(-((s - 2.0) * (s - 2.0)) / 121.0)
               + 0.45 * cos(6.2831853 * (s - 2.0) / lambda) * exp(-max(s, 0.0) / 80.0)
                 * smoothstep(5.0, 16.0, s);
    hNear += amp * pile * exp(-e / 4.5) * smoothstep(-9.0, -1.0, s) * (1.0 - smoothstep(150.0, 200.0, s));

    float hFar = 0.0;
    if (t.amp > 0.0)
        hFar = t.amp * (KelvinHeight(t.arc + L, t.dist, lambda) + 0.55 * KelvinHeight(t.arc, t.dist, lambda));

    return lerp(hFar, hNear, nearW);
}

// Gradient of WakeHeight (finite difference; reuses one path lookup).
float2 WakeSlope(float2 rel, WakeTrack t, float h0)
{
    const float e = 0.5;
    WakeTrack tx = t, tz = t;
    tx.dist += e * t.away.x; tx.arc += e * t.back.x;
    tz.dist += e * t.away.y; tz.arc += e * t.back.y;
    return float2(WakeHeight(rel + float2(e, 0.0), tx) - h0,
                  WakeHeight(rel + float2(0.0, e), tz) - h0) / e;
}

// x = white water (0..1), y = entrained air (turquoise churn, 0..1).
float2 WakeFoam(float2 rel, WakeTrack t)
{
    float2 l = ShipLocal(rel);
    float v = gShipMotion.x;                    // signed, smoothed, m/s
    float fwd = saturate(v / 6.17);
    float astern = saturate(-v / 3.0);
    float e = max(HullDistance(l), 0.0);
    float s = SHIP_BOW_Z - l.y;
    float n = abs(l.x);
    float alongside = smoothstep(SHIP_STERN_Z - 8.0, SHIP_STERN_Z + 4.0, l.y)
                    * (1.0 - smoothstep(SHIP_BOW_Z + 1.0, SHIP_BOW_Z + 8.0, l.y));

    // Waterline slap (always), bow mustache, and the sheet running aft.
    float foam = exp(-e / 1.1) * (0.22 + 0.45 * fwd) * alongside;
    float bow = exp(-((s - 3.0) * (s - 3.0)) / 260.0) * exp(-e / 3.6)
              * smoothstep(-10.0, -2.0, s);
    foam = max(foam, 1.25 * fwd * bow);
    if (s > 0.0 && s < 260.0)
    {
        float off = e - 0.13 * s, w = 1.4 + 0.035 * s;
        foam = max(foam, 0.85 * fwd * fwd * exp(-(off * off) / (w * w)) * exp(-s / 100.0));
    }

    // Thin broken crests on the diverging arms.
    float nearW = NearShipWeight(l);
    float armS = lerp(t.arc + (SHIP_BOW_Z - SHIP_STERN_Z), s, nearW);
    float armN = lerp(t.dist, n, nearW);
    float armAmp = lerp(t.amp, gShipMotion.w, nearW);
    if (armS > 10.0 && e > 1.0)
    {
        float d = armN - (2.0 + 0.3536 * armS);
        foam = max(foam, 0.75 * saturate(armAmp) * exp(-(d * d) / 12.0) * exp(-armS / 170.0));
    }

    // Propeller wash along the path.
    float air = 0.0;
    float behind = 1.0 - smoothstep(SHIP_STERN_Z - 2.0, SHIP_STERN_Z + 8.0, l.y) * (1.0 - smoothstep(15.0, 30.0, n));
    float strength = abs(t.strength) * behind;
    if (strength > 0.001)
    {
        float q = t.dist / max(t.width, 1.0);
        float q2 = q * q;
        foam = max(foam, strength * exp(-q2 * q2) * (0.34 + 0.6 * exp(-t.arc / 90.0)));
        air = saturate(strength * 1.4) * exp(-q2 * 0.8);
    }

    // Astern propulsion throws the wash forward around the stern.
    if (astern > 0.0)
    {
        float2 p = float2(l.x * 0.75, (l.y - (SHIP_PROP_Z + 14.0)) * 0.42);
        float churn = astern * exp(-dot(p, p) / 420.0);
        foam = max(foam, 0.95 * churn);
        air = max(air, churn);
    }
    return float2(saturate(foam), saturate(air));
}

#endif
