#include "FlightDynamics.h"
#include "ThrottleDetent.h"
#include "FGFDMExec.h"
#include "initialization/FGInitialCondition.h"
#include "models/FGPropulsion.h"
#include "simgear/misc/sg_path.hxx"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace dogflight {
constexpr double kHz = 120.0;
constexpr double kStep = 1.0/kHz;
constexpr double kRadToDeg=57.2957795130823208768;
constexpr double kFtToM=0.3048;
Dynamics::Dynamics()=default;
Dynamics::~Dynamics()=default;
void Dynamics::Reset(const std::string& assets, int aircraft) {
    selected_ = aircraft == 1 ? 1 : 0;
    accumulator_ = 0;
    exec_ = std::make_unique<JSBSim::FGFDMExec>();
    exec_->SetRootDir(SGPath(assets));
    exec_->SetAircraftPath(SGPath("aircraft"));
    exec_->SetEnginePath(SGPath("engine"));
    exec_->SetSystemsPath(SGPath("systems"));
    exec_->Setdt(kStep);
    if (!exec_->LoadModel(selected_==0?"blue":"red"))
        throw std::runtime_error("DOGFIGHT JSBSim aircraft configuration failed to load");
    auto ic=exec_->GetIC();
    ic->SetLatitudeDegIC(0.0);
    ic->SetLongitudeDegIC(0.0);
    ic->SetAltitudeASLFtIC(5000.0);
    ic->SetVtrueKtsIC(250.0);
    ic->SetPhiDegIC(0.0);
    ic->SetThetaDegIC(0.0);
    ic->SetAlphaDegIC(2.0);
    ic->SetPsiDegIC((selected_==0 ? 2.48 : -2.48)*kRadToDeg);
    if (!exec_->RunIC())
        throw std::runtime_error("DOGFIGHT JSBSim initial-condition setup failed");
    exec_->GetPropulsion()->InitRunning(-1);
    Capture();
}
void Dynamics::Advance(double elapsed, const Controls& c) {
    if (!exec_) return;
    accumulator_=std::min(0.25,accumulator_+std::clamp(elapsed,0.0,0.1));
    exec_->SetPropertyValue("fcs/elevator-cmd-norm",std::clamp(c.pitch,-1.0,1.0));
    exec_->SetPropertyValue("fcs/aileron-cmd-norm",std::clamp(c.roll,-1.0,1.0));
    exec_->SetPropertyValue("fcs/rudder-cmd-norm",std::clamp(c.yaw,-1.0,1.0));
    exec_->SetPropertyValue("fcs/throttle-cmd-norm[0]",TurbineThrottleFromLever(c.leftThrottle));
    if (selected_==0)
        exec_->SetPropertyValue("fcs/throttle-cmd-norm[1]",TurbineThrottleFromLever(c.rightThrottle));
    int steps=0;
    while (accumulator_+1e-10>=kStep && steps<30) {
        if (!exec_->Run()) throw std::runtime_error("JSBSim simulation stopped");
        accumulator_-=kStep; ++steps;
    }
    Capture();
}
void Dynamics::Capture() {
    auto p=[this](const char* name){return exec_->GetPropertyValue(name);};
    // Approximate local tangent plane at the chosen initial origin (0 deg, 0 deg).
    // JSBSim remains authoritative for aircraft geodetic position and attitude.
    state_.eastM=p("position/long-gc-deg")*111319.49079327358;
    state_.northM=p("position/lat-gc-deg")*111319.49079327358;
    state_.altitudeM=p("position/h-sl-ft")*kFtToM;
    state_.rollRad=p("attitude/phi-rad");
    state_.pitchRad=p("attitude/theta-rad");
    state_.headingRad=p("attitude/psi-rad");
    state_.airspeedKts=p("velocities/vtrue-kts");
    state_.mach=p("velocities/mach");
    state_.loadFactorG=p("accelerations/n-pilot-z-norm");
    state_.simTimeS=exec_->GetSimTime();
    state_.elevatorCommandNorm=p("fcs/elevator-cmd-norm");
    state_.elevatorActualRad=p("fcs/elevator-pos-rad");
    state_.pitchRateRadS=p("velocities/q-rad_sec");
    state_.pitchAccelRadS2=p("accelerations/qdot-rad_sec2");
    state_.angleOfAttackDeg=p("aero/alpha-deg");
    state_.aeroPitchMomentLbFt=p("moments/m-aero-lbsft");
    state_.verticalSpeedFps=p("velocities/h-dot-fps");
    if (!std::isfinite(state_.altitudeM) || !std::isfinite(state_.headingRad))
        throw std::runtime_error("JSBSim returned nonfinite flight state");
}
} // namespace dogflight
