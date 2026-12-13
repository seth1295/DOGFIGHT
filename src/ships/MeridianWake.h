#pragma once
// MERIDIAN wake, spray and wet-hull simulation. Pure C++ (no D3D12), so it is unit tested.
// Shader side: src/Shaders/Wake.hlsli, Spray.hlsl and Meridian.hlsl.
#include "MeridianMesh.h"
#include "ocean/OceanCPU.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>

namespace meridian {

constexpr double kCruiseMps = 12.0 * 1852.0 / 3600.0;   // reference speed for amplitudes
constexpr double kPropZ = -101.5, kSternZ = -101.6, kBowZ = 110.2;
constexpr int    kSprayMax = 224;
constexpr int    kWetStations = 32;
constexpr double kWetZMin = -104.0, kWetZMax = 112.0;   // must match Meridian.hlsl

struct SprayInstance { float x, y, z, size, alpha, seed, pad0, pad1; };  // camera-relative
static_assert(sizeof(SprayInstance) == 32);

// Meridian.hlsl cbuffer ShipWet. Heights are in ship-model metres (keel = 0).
struct HullWetCB {
    ocean::Float4 station[kWetStations];   // -X water now, -X wet line, +X water now, +X wet line
    ocean::Float4 params;                  // x = enabled, y = speed 0..1
};

// Waterline half-breadth, same table as Wake.hlsli.
inline double HalfBeamAt(double z) {
    static const double t[][2] = {
        {-101.62,10.60},{-100.50,11.92},{-98,13.38},{-95,14.27},{-90,15.03},{-82,15.65},{-70,16.01},
        {-55,16.09},{0,16.10},{45,15.99},{60,15.72},{68,15.31},{75,14.48},{80,13.43},{85,12.06},
        {90,10.09},{95,7.52},{100,4.71},{104,2.58},{107,1.17},{109,0.50},{110.2,0.08}};
    constexpr int n = int(sizeof(t) / sizeof(t[0]));
    if (z <= t[0][0]) return t[0][1];
    for (int i = 1; i < n; ++i)
        if (z <= t[i][0])
            return t[i-1][1] + (t[i][1] - t[i-1][1]) * (z - t[i-1][0]) / (t[i][0] - t[i-1][0]);
    return 0.0;
}

// Approximate bow-wave height against the hull (for wetting and spray launch).
inline double HullWaveHeight(double z, double amp, double wavelength) {
    const double s = kBowZ - z;
    if (s < -9.0) return 0.0;
    double h = 1.55 * std::exp(-((s - 2.0) * (s - 2.0)) / 121.0);
    if (s > 5.0)
        h += 0.45 * std::cos(ocean::kTau * (s - 2.0) / std::max(wavelength, 8.0)) * std::exp(-s / 80.0)
             * std::min(1.0, (s - 5.0) / 11.0);
    return amp * h;
}

class WakeSim {
public:
    struct Node { double x, z, age, speed; };   // where the propeller was

    void Reset() { *this = WakeSim{}; }

    // Call once per gameplay frame, after FloatState::Step.
    void Update(const FloatState& ship, const ocean::Waves& waves, double waveTime,
                double dt, float choppiness, float waterline) {
        if (!std::isfinite(dt) || dt <= 0.0) return;
        dt = std::min(dt, 0.25);
        const double sh = std::sin(ship.headingRad), ch = std::cos(ship.headingRad);
        const double px = ship.x + sh * kPropZ, pz = ship.z + ch * kPropZ;

        // A jump (respawn, teleport) starts a fresh wake.
        if (started_ && std::hypot(ship.x - lastX_, ship.z - lastZ_) > 60.0) Reset();
        const double target = ship.speedKnots * (1852.0 / 3600.0);
        if (!started_) { started_ = true; speed_ = target; }
        lastX_ = ship.x; lastZ_ = ship.z;
        headX_ = px; headZ_ = pz; sinH_ = sh; cosH_ = ch; shipX_ = ship.x; shipZ_ = ship.z;

        // Water responds slowly when the ship slows, faster when it speeds up.
        const double tau = std::abs(target) < std::abs(speed_) ? 7.0 : 2.5;
        speed_ += (target - speed_) * (1.0 - std::exp(-dt / tau));
        if (std::abs(speed_) > 0.3)
            wavelength_ = std::max(8.0, ocean::kTau * speed_ * speed_ / 9.81);

        for (Node& n : nodes_) n.age += dt;
        sinceNode_ += dt;
        const double moved = nodes_.empty() ? 1e9 : std::hypot(px - nodes_.front().x, pz - nodes_.front().z);
        if (nodes_.empty() || moved >= 17.0 || (moved >= 3.0 && sinceNode_ >= 6.0)) {
            nodes_.push_front({px, pz, 0.0, speed_});
            sinceNode_ = 0.0;
        }
        while (nodes_.size() > ocean::kWakeNodes - 1 || (!nodes_.empty() && nodes_.back().age > 120.0))
            nodes_.pop_back();

        UpdateSpray(waves, waveTime, dt, choppiness);
        UpdateWet(ship, waves, waveTime, dt, choppiness, waterline);
    }

    // Camera-relative constants for the ocean shader.
    void FillOcean(ocean::OceanCB& cb, double camX, double camZ) const {
        if (!started_) return;
        cb.shipPose = { float(shipX_ - camX), float(shipZ_ - camZ), float(sinH_), float(cosH_) };

        double minX = shipX_, maxX = shipX_, minZ = shipZ_, maxZ = shipZ_;
        int count = 0;
        double arc = 0.0, lastX = headX_, lastZ = headZ_;
        auto emit = [&](double x, double z, double age, double v) {
            arc += std::hypot(x - lastX, z - lastZ);
            lastX = x; lastZ = z;
            const double taper = std::clamp((520.0 - arc) / 160.0, 0.0, 1.0)
                               * std::clamp((120.0 - age) / 30.0, 0.0, 1.0);
            const double amp = WaveAmp(v) * std::exp(-age / 75.0) * taper;
            const double churn = std::clamp(v / kCruiseMps, -1.0, 1.0) * std::exp(-age / 48.0) * taper;
            const double width = 7.0 + 0.32 * std::min(age, 90.0);
            cb.wakeA[count] = { float(x - camX), float(z - camZ), float(arc), float(amp) };
            cb.wakeB[count] = { float(churn), float(width), 0.f, 0.f };
            minX = std::min(minX, x); maxX = std::max(maxX, x);
            minZ = std::min(minZ, z); maxZ = std::max(maxZ, z);
            ++count;
        };
        emit(headX_, headZ_, 0.0, speed_);
        for (const Node& n : nodes_) emit(n.x, n.z, n.age, n.speed);

        const float fwd = float(std::max(speed_, 0.0));
        cb.shipMotion = { float(speed_), float(wavelength_), float(count), float(WaveAmp(fwd)) };
        const double pad = 260.0;     // widest Kelvin arm, and the ship itself
        cb.wakeBounds = { float(minX - pad - camX), float(minZ - pad - camZ),
                          float(maxX + pad - camX), float(maxZ + pad - camZ) };
        cb.wakeParams = { 1.f, 0.f, 0.f, 0.f };
    }

    // Live droplets as camera-relative instances, far-to-near for blending.
    int FillSpray(SprayInstance* out, double camX, double camY, double camZ) const {
        std::vector<SprayInstance> live;
        live.reserve(drops_.size());
        for (const Drop& d : drops_) {
            const double u = d.age / d.life;
            const float rx = float(d.x - camX), ry = float(d.y - camY), rz = float(d.z - camZ);
            if (rx * rx + ry * ry + rz * rz > 1500.f * 1500.f) continue;   // invisible that far
            const double fade = std::min(1.0, d.age / 0.12) * (1.0 - u);
            live.push_back({ rx, ry, rz, float(d.size * (1.0 + 2.2 * u)), float(0.55 * fade), d.seed, 0.f, 0.f });
        }
        std::sort(live.begin(), live.end(), [](const SprayInstance& a, const SprayInstance& b) {
            return a.x*a.x + a.y*a.y + a.z*a.z > b.x*b.x + b.y*b.y + b.z*b.z; });
        std::copy(live.begin(), live.end(), out);
        return int(live.size());
    }

    const HullWetCB& Wet() const { return wet_; }
    double EffectSpeed() const { return speed_; }
    size_t SprayCount() const { return drops_.size(); }
    const std::deque<Node>& Nodes() const { return nodes_; }

    static double WaveAmp(double speed) {
        const double r = std::max(speed, 0.0) / kCruiseMps;
        return std::min(r * r, 1.4);
    }

private:
    struct Drop { double x, y, z, vx, vy, vz, age, life, floorY; float size, seed; };

    double Random() {   // deterministic, 0..1
        rng_ = rng_ * 1664525u + 1013904223u;
        return (rng_ >> 8) / 16777216.0;
    }

    void UpdateSpray(const ocean::Waves& waves, double time, double dt, float chop) {
        for (Drop& d : drops_) {
            d.age += dt;
            d.vy -= 9.81 * dt;
            const double drag = std::exp(-0.55 * dt);
            d.vx *= drag; d.vz *= drag;
            d.x += d.vx * dt; d.y += d.vy * dt; d.z += d.vz * dt;
        }
        drops_.erase(std::remove_if(drops_.begin(), drops_.end(), [](const Drop& d) {
            return d.age >= d.life || (d.vy < 0.0 && d.y < d.floorY); }), drops_.end());

        // No spray below ~3 knots or when going astern.
        const double drive = std::clamp((speed_ - 1.5) / (kCruiseMps - 1.5), 0.0, 1.25);
        if (drive <= 0.0) { emit_ = 0.0; return; }
        emit_ += 130.0 * drive * drive * dt;
        const double amp = WaveAmp(speed_);
        for (; emit_ >= 1.0; emit_ -= 1.0) {
            if (drops_.size() >= size_t(kSprayMax)) continue;
            const double side = Random() < 0.5 ? -1.0 : 1.0;
            const double r = Random();
            const double lz = kBowZ - 1.0 - 17.0 * r * r;               // dense at the stem
            const double lx = side * (HalfBeamAt(lz) + 0.6);
            const double wx = shipX_ + lx * cosH_ + lz * sinH_;
            const double wz = shipZ_ - lx * sinH_ + lz * cosH_;
            const double water = waves.Height(wx, wz, time, chop);
            const double out = side * (1.8 + 3.0 * Random()) * drive;
            const double ahead = speed_ * (0.65 + 0.3 * Random());
            Drop d;
            d.x = wx; d.z = wz; d.y = water + HullWaveHeight(lz, amp, wavelength_) + 0.2;
            d.vx = out * cosH_ + ahead * sinH_;
            d.vz = -out * sinH_ + ahead * cosH_;
            d.vy = (2.0 + 4.0 * Random()) * std::sqrt(drive);
            d.age = 0.0; d.life = 0.8 + 0.9 * Random();
            d.floorY = water - 0.5;
            d.size = float(0.22 + 0.45 * Random());
            d.seed = float(Random());
            drops_.push_back(d);
        }
    }

    // Sample the sea along both sides and remember how high the hull has been wetted.
    void UpdateWet(const FloatState& ship, const ocean::Waves& waves, double time, double dt,
                   float chop, float waterline) {
        const double cr = std::cos(ship.roll), sr = std::sin(ship.roll);
        const double cp = std::cos(ship.pitch), sp = std::sin(ship.pitch);
        // Same rotation order as Renderer::Draw: roll (Z), pitch (X), heading (Y).
        auto rotate = [&](double x, double y, double z, double& ox, double& oy, double& oz) {
            const double x1 = x * cr - y * sr, y1 = x * sr + y * cr;
            const double y2 = y1 * cp - z * sp, z2 = y1 * sp + z * cp;
            ox = x1 * cosH_ + z2 * sinH_;
            oy = y2;
            oz = -x1 * sinH_ + z2 * cosH_;
        };
        const double amp = WaveAmp(speed_);
        double ux, up, uz;
        rotate(0, 1, 0, ux, up, uz);
        up = std::max(up, 0.5);
        for (int i = 0; i < kWetStations; ++i) {
            const double z = kWetZMin + (kWetZMax - kWetZMin) * i / (kWetStations - 1);
            const double hb = HalfBeamAt(std::clamp(z, kSternZ, kBowZ - 0.5));
            float values[4];
            for (int side = 0; side < 2; ++side) {
                double ox, oy, oz;
                rotate(side ? hb : -hb, 0, z, ox, oy, oz);
                const double sea = waves.Height(ship.x + ox, ship.z + oz, time, chop)
                                 + HullWaveHeight(z, amp, wavelength_);
                const double local = waterline + (sea - (ship.heave + oy)) / up;   // model Y of the sea
                double& line = wetLine_[i][side];
                // Splash reaches higher with speed, and highest around the bow.
                const double bowness = std::exp(-std::pow((kBowZ - z) / 30.0, 2.0));
                const double reach = local + 0.5 + std::min(amp, 1.0) * (0.45 + 1.6 * bowness);
                line = wetStarted_ ? std::max(reach, line - 0.16 * dt) : reach;    // drains and dries
                values[side * 2] = float(local);
                values[side * 2 + 1] = float(line);
            }
            wet_.station[i] = { values[0], values[1], values[2], values[3] };
        }
        wetStarted_ = true;
        wet_.params = { 1.f, float(std::clamp(std::abs(speed_) / kCruiseMps, 0.0, 1.0)), 0.f, 0.f };
    }

    bool started_ = false, wetStarted_ = false;
    double speed_ = 0.0, wavelength_ = 24.0, sinceNode_ = 0.0, emit_ = 0.0;
    double lastX_ = 0, lastZ_ = 0, headX_ = 0, headZ_ = 0, shipX_ = 0, shipZ_ = 0, sinH_ = 0, cosH_ = 1;
    double wetLine_[kWetStations][2] = {};
    uint32_t rng_ = 4211u;
    std::deque<Node> nodes_;
    std::vector<Drop> drops_;
    HullWetCB wet_{};
};

}  // namespace meridian
