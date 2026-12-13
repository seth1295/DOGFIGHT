#pragma once
#include <memory>
#include <string>

namespace JSBSim { class FGFDMExec; }
namespace dogflight {
struct Controls {
    double pitch=0, roll=0, yaw=0;
    double leftThrottle=0, rightThrottle=0;
};
struct State {
    double eastM=0, altitudeM=1524, northM=0;
    double headingRad=0, pitchRad=0, rollRad=0;
    double airspeedKts=0, loadFactorG=0, mach=0;
    // Directly sampled JSBSim properties after the frame's fixed simulation steps.
    double simTimeS=0, elevatorCommandNorm=0, elevatorActualRad=0;
    double pitchRateRadS=0, pitchAccelRadS2=0, angleOfAttackDeg=0;
    double aeroPitchMomentLbFt=0, verticalSpeedFps=0;
};
class Dynamics {
public:
    Dynamics();
    ~Dynamics();
    Dynamics(const Dynamics&)=delete;
    Dynamics& operator=(const Dynamics&)=delete;
    void Reset(const std::string& jsbsimAssetsRoot, int aircraft);
    void Advance(double frameSeconds, const Controls& controls);
    const State& state() const noexcept { return state_; }
    int aircraft() const noexcept { return selected_; }
private:
    void Capture();
    std::unique_ptr<JSBSim::FGFDMExec> exec_;
    State state_;
    int selected_ = 0;
    double accumulator_=0;
};
} // namespace dogflight
