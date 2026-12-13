// CPU checks for MeridianWake.h. Usage: DogfightMeridianWakeTests <meridian.shipmesh>
#include "MeridianWake.h"
#include <iostream>
#include <memory>
#include <stdexcept>

namespace {
void Require(bool ok, const char* what) { if (!ok) throw std::runtime_error(what); }

struct Run {
    ocean::Waves waves;
    meridian::FloatState ship;
    meridian::WakeSim wake;
    double time = 0.0;
    Run() { waves.Generate(12.f, 3.6f, 1.f); }
    void Seconds(double seconds, double turnRadPerSec = 0.0) {
        const double dt = 1.0 / 60.0;
        for (int i = 0; i < int(seconds * 60.0 + 0.5); ++i) {
            time += dt;
            ship.headingRad += turnRadPerSec * dt;
            ship.Step(waves, time, dt, .85f);
            wake.Update(ship, waves, time, dt, .85f, 11.f);
        }
    }
    ocean::OceanCB Constants() const {
        ocean::OceanCB cb{};
        wake.FillOcean(cb, ship.x, ship.z);
        return cb;
    }
    float MaxChurn() const {
        const auto cb = Constants();
        float best = 0.f;
        for (int i = 0; i < int(cb.shipMotion.z); ++i) best = std::max(best, std::abs(cb.wakeB[i].x));
        return best;
    }
};

// Half-breadth of the real hull shell at the reference waterline.
void CheckHullOutline(const meridian::Mesh& mesh) {
    const meridian::Part* hull = nullptr;
    for (const auto& p : mesh.parts)
        if (p.name.rfind("Hull | continuous", 0) == 0) hull = &p;
    Require(hull != nullptr, "hull shell part missing");
    const double y = mesh.referenceWaterline;
    for (double z = -100.0; z <= 108.0; z += 2.0) {
        double widest = 0.0;
        for (uint32_t t = hull->first; t + 2 < hull->first + hull->count; t += 3) {
            double cut[3][2]; int n = 0;
            for (int e = 0; e < 3; ++e) {
                const auto& a = mesh.vertices[t + e];
                const auto& b = mesh.vertices[t + (e + 1) % 3];
                if ((a.y - y) * (b.y - y) < 0.0 || (a.y == float(y) && b.y != float(y))) {
                    const double u = (y - a.y) / (double(b.y) - a.y);
                    cut[n][0] = a.x + (b.x - a.x) * u;
                    cut[n][1] = a.z + (b.z - a.z) * u;
                    ++n;
                }
            }
            if (n >= 2 && (cut[0][1] - z) * (cut[1][1] - z) <= 0.0 && cut[0][1] != cut[1][1]) {
                const double x = cut[0][0] + (cut[1][0] - cut[0][0]) * (z - cut[0][1]) / (cut[1][1] - cut[0][1]);
                widest = std::max(widest, std::abs(x));
            }
        }
        Require(std::abs(widest - meridian::HalfBeamAt(z)) < 0.45, "hull outline table differs from the mesh");
    }
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    try {
        CheckHullOutline(meridian::Load(argv[1]));

        // Straight run at 12 knots.
        auto run = std::make_unique<Run>();
        run->Seconds(90);
        auto cb = run->Constants();
        const int count = int(cb.shipMotion.z);
        Require(count > 20 && count <= ocean::kWakeNodes, "trail node count");
        for (int i = 1; i < count; ++i)
            Require(cb.wakeA[i].z >= cb.wakeA[i - 1].z, "path distance must increase aft");
        Require(cb.wakeA[count - 1].z > 400.f, "trail too short");
        const double sh = std::sin(run->ship.headingRad), ch = std::cos(run->ship.headingRad);
        for (const auto& n : run->wake.Nodes()) {
            const double dx = n.x - run->ship.x, dz = n.z - run->ship.z;
            Require(std::abs(dx * ch - dz * sh) < 0.05, "straight trail is not straight");
            Require(dx * sh + dz * ch <= meridian::kPropZ + 0.05, "trail must be astern");
        }
        Require(run->wake.SprayCount() > 50 && run->wake.SprayCount() <= meridian::kSprayMax, "spray budget");
        Require(std::abs(cb.shipMotion.w - 1.f) < 0.02f, "cruise wave amplitude");
        const float cruiseChurn = run->MaxChurn();
        for (const auto& s : run->wake.Wet().station) {
            Require(std::isfinite(s.x) && s.y >= s.x && s.w >= s.z, "wet line below the water");
            Require(s.x > 3.f && s.x < 19.f && s.z > 3.f && s.z < 19.f, "wet height implausible");
        }

        // Turning: the recorded path keeps the old positions, so it is curved.
        run->Seconds(60, 0.02);
        const auto& nodes = run->wake.Nodes();
        const double h = run->ship.headingRad;
        double offAxis = 0.0;
        for (const auto& n : nodes)
            offAxis = std::max(offAxis, std::abs((n.x - run->ship.x) * std::cos(h) - (n.z - run->ship.z) * std::sin(h)));
        Require(offAxis > 80.0, "wake did not follow the turn");

        // Stop: bow effects fade, foam lingers, then everything dies away.
        run->ship.speedKnots = 0.0;
        run->Seconds(3);
        Require(run->wake.EffectSpeed() > 2.0 && run->wake.EffectSpeed() < 5.5, "speed should fade gradually");
        Require(run->MaxChurn() > 0.3f * cruiseChurn, "wash vanished immediately");
        run->Seconds(40);
        cb = run->Constants();
        Require(cb.shipMotion.w < 0.01f && run->wake.SprayCount() == 0, "bow wave or spray while stopped");
        run->Seconds(100);
        Require(run->MaxChurn() < 0.02f, "wake never dissipated");

        // Astern: moves backwards, no forward bow wave or spray, churn flagged as reverse.
        const double x0 = run->ship.x, z0 = run->ship.z;
        run->ship.speedKnots = -5.0;
        run->Seconds(20);
        const double h2 = run->ship.headingRad;
        Require((run->ship.x - x0) * std::sin(h2) + (run->ship.z - z0) * std::cos(h2) < -40.0, "did not move astern");
        cb = run->Constants();
        Require(cb.shipMotion.x < -2.f && cb.shipMotion.w == 0.f, "astern bow wave");
        Require(cb.wakeB[0].x < -0.2f && run->wake.SprayCount() == 0, "astern turbulence");

        // A teleport starts a new wake.
        run->ship.x += 5000.0;
        run->Seconds(0.02);
        Require(run->wake.Nodes().size() <= 1, "teleport kept the old wake");

        std::cout << "MERIDIAN wake: outline, straight, turn, stop, astern, spray, wet hull: PASS\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "MERIDIAN WAKE TEST FAILED: " << e.what() << "\n";
        return 1;
    }
}
