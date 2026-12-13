// OceanCPU.h - CPU side for Ocean.hlsl. C++17, header only, no dependencies.
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>

namespace ocean {

constexpr int    kWaves    = 48;
constexpr int    kGeoWaves = 28;
constexpr int    kGrid     = 32;
constexpr double kPeriod   = 2048.0;   // waves + foam repeat exactly every kPeriod metres
constexpr float  kLeafSize = 16.0f;    // finest tile (0.5 m vertex spacing)
constexpr float  kRootSize = 8192.0f;  // coarsest tile
constexpr float  kLodRange = 4.0f;     // split if distance < kLodRange * size (shader assumes 4)
constexpr double kTau      = 6.283185307179586;
constexpr int    kWakeNodes = 32;      // WAKE_NODES in Wake.hlsli

struct Float4 { float x, y, z, w; };

// Mirrors cbuffer OceanCB exactly. Bind at a 256-byte aligned address.
struct OceanCB {
    float  viewProj[16];                       // row-major, row-vector convention
    float  sunDir[3];      float cameraHeight;
    float  sunColor[3];    float choppiness;
    float  deepColor[3];   float roughness;
    float  scatterColor[3];float fogDensity;
    float  waveOrigin[2];  float foamThreshold; float foamStrength;
    Float4 camRight, camUp, camForward;
    Float4 waves[kWaves];
    // MERIDIAN wake, filled by meridian::WakeSim::FillOcean. All zero = no ship effects.
    Float4 shipPose;                 // camera-relative X, Z | sin(heading), cos(heading)
    Float4 shipMotion;               // signed speed | wavelength | node count | wave amplitude
    Float4 wakeBounds;               // camera-relative min X, min Z, max X, max Z
    Float4 wakeParams;               // x = enabled
    Float4 wakeA[kWakeNodes];        // camera-relative X, Z | path distance | wave amplitude
    Float4 wakeB[kWakeNodes];        // turbulence strength | wash half width
};
static_assert(sizeof(OceanCB) == 64 + 64 + 16 + 48 + kWaves * 16 + 64 + kWakeNodes * 32,
              "cbuffer layout mismatch");

struct Wave { double kx, kz, amp, omega, phase; };

struct Waves {
    Wave w[kWaves];

    // windSpeed m/s, windAngle radians (0 = +X), heightScale 1 = default
    void Generate(float windSpeed = 12.0f, float windAngle = 0.6f,
                  float heightScale = 1.0f, uint32_t seed = 1337) {
        auto rnd = [&seed]() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0; };
        const double longest = 160.0, shortest = 0.35;
        const double peak = std::max(1.0, 0.85 * kTau * windSpeed * windSpeed / 9.81 / 1.3);
        for (int i = 0; i < kWaves; ++i) {
            double t = (i + 0.7 * rnd()) / kWaves;
            double len = longest * std::pow(shortest / longest, t);
            double spread = 0.5 + 1.0 * t;                     // short waves scatter more
            double ang = windAngle + (rnd() * 2.0 - 1.0) * spread;
            double nx = std::round(std::cos(ang) * kPeriod / len);  // integer => tileable
            double nz = std::round(std::sin(ang) * kPeriod / len);
            Wave& v = w[i];
            v.kx = nx * kTau / kPeriod;
            v.kz = nz * kTau / kPeriod;
            double k = std::sqrt(v.kx * v.kx + v.kz * v.kz);
            double over = (kTau / k) / peak;                   // damp waves longer than wind allows
            double damp = over > 1.0 ? std::exp(-(over * over - 1.0)) : 1.0;
            v.amp   = heightScale * 0.042 * damp / k;
            v.omega = std::sqrt(9.81 * k);                     // deep water dispersion
            v.phase = rnd() * kTau;
        }
        std::sort(w, w + kWaves, [](const Wave& a, const Wave& b) {
            return a.kx * a.kx + a.kz * a.kz < b.kx * b.kx + b.kz * b.kz; });
    }

    // Call every frame. Time stays in double so precision never degrades.
    void Fill(double time, Float4 out[kWaves]) const {
        for (int i = 0; i < kWaves; ++i)
            out[i] = { float(w[i].kx), float(w[i].kz), float(w[i].amp),
                       float(std::fmod(w[i].phase - w[i].omega * time, kTau)) };
    }

    // Water height (relative to sea level) at world XZ, for buoyancy.
    float Height(double x, double z, double time, float choppiness) const {
        double px = x, pz = z, h = 0.0;
        for (int it = 0; it < 5; ++it) {      // invert the horizontal Gerstner displacement
            double dx = 0.0, dz = 0.0; h = 0.0;
            for (int i = 0; i < kGeoWaves; ++i) {
                const Wave& v = w[i];
                double k = std::sqrt(v.kx * v.kx + v.kz * v.kz);
                double th = v.kx * px + v.kz * pz + std::fmod(v.phase - v.omega * time, kTau);
                double s = std::sin(th) * v.amp * choppiness / k;
                dx -= v.kx * s; dz -= v.kz * s; h += v.amp * std::cos(th);
            }
            px = x - dx; pz = z - dz;
        }
        return float(h);
    }
};

// Value for OceanCB::waveOrigin (call with camera world X and Z).
inline float WrapOrigin(double cam) { return float(cam - std::floor(cam / kPeriod) * kPeriod); }

// One grid mesh shared by every tile. Triangle list, clockwise seen from above.
inline void BuildGrid(std::vector<float>& xy, std::vector<uint16_t>& idx) {
    xy.clear(); idx.clear();
    for (int z = 0; z <= kGrid; ++z)
        for (int x = 0; x <= kGrid; ++x) { xy.push_back(float(x)); xy.push_back(float(z)); }
    const int row = kGrid + 1;
    for (int z = 0; z < kGrid; ++z)
        for (int x = 0; x < kGrid; ++x) {
            int a = z * row + x, b = a + 1, c = a + row, d = c + 1;
            for (int i : { a, c, b, b, c, d }) idx.push_back(uint16_t(i));
        }
}

// Per-instance data (TILE semantic).
struct Tile { float x, z, size, pad; };

// visible(relMinX, relMinZ, size) -> bool : your frustum test. Pad the box by ~4 m in XYZ.
template <class Visible>
void SelectNode(double minX, double minZ, float size, double cx, double h, double cz,
                std::vector<Tile>& out, const Visible& visible) {
    double dx = std::max({ minX - cx, 0.0, cx - (minX + size) });
    double dz = std::max({ minZ - cz, 0.0, cz - (minZ + size) });
    if (size > kLeafSize && std::sqrt(dx * dx + h * h + dz * dz) < kLodRange * size) {
        float half = size * 0.5f;
        for (int i = 0; i < 4; ++i)
            SelectNode(minX + (i & 1) * half, minZ + (i >> 1) * half, half, cx, h, cz, out, visible);
        return;
    }
    float rx = float(minX - cx), rz = float(minZ - cz);
    if (visible(rx, rz, size)) out.push_back({ rx, rz, size, 0.0f });
}

// Ready-made 'visible' test using the same camera-relative row-major viewProj as the cbuffer.
// Side and near planes only. camHeight = camY - seaLevel, pad = max wave displacement.
struct Frustum {
    const float* m; float camHeight; float pad = 8.0f;
    bool operator()(float x, float z, float size) const {
        for (int plane = 0; plane < 5; ++plane) {
            float p[4];
            for (int r = 0; r < 4; ++r) {
                float w = m[r * 4 + 3], a = plane < 4 ? m[r * 4 + plane / 2] : 0.0f;
                p[r] = plane < 4 ? w + ((plane & 1) ? -a : a) : w;
            }
            float bx = p[0] > 0 ? x + size + pad : x - pad;   // box corner furthest along plane
            float by = p[1] > 0 ? -camHeight + pad : -camHeight - pad;
            float bz = p[2] > 0 ? z + size + pad : z - pad;
            if (p[0] * bx + p[1] * by + p[2] * bz + p[3] < 0) return false;
        }
        return true;
    }
};

// Call every frame; upload result as the instance buffer. camHeight = camY - seaLevel.
template <class Visible>
void SelectTiles(
    double camX,
    double camHeight,
    double camZ,
    std::vector<Tile>& out,
    const Visible& visible,
    double requiredReach)
{
    out.clear();

    double rootSize = kRootSize;

    while (rootSize < requiredReach)
        rootSize *= 2.0;

    const double bx = std::floor(camX / rootSize);
    const double bz = std::floor(camZ / rootSize);

    for (int z = -1; z <= 1; ++z)
    {
        for (int x = -1; x <= 1; ++x)
        {
            SelectNode(
                (bx + x) * rootSize,
                (bz + z) * rootSize,
                static_cast<float>(rootSize),
                camX,
                camHeight,
                camZ,
                out,
                visible
            );
        }
    }
}

} // namespace ocean
