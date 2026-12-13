#pragma once
// MERIDIAN inspection camera. Pure camera math; no renderer or input dependencies.
// The orbit and focus offsets follow the ship rather than a fixed world point.
#include "MeridianMesh.h"
#include <algorithm>
#include <cmath>

namespace meridian {
struct OrbitCamera {
    struct Pose { double x,y,z,focusX,focusY,focusZ; };
    static constexpr double MinDistance=18.0;
    static constexpr double MaxDistance=1500.0;
    static constexpr double DefaultDistance=280.0;
    static constexpr double DefaultYaw=2.20;
    static constexpr double DefaultPitch=0.22;

    double yaw=DefaultYaw, pitch=DefaultPitch, distance=DefaultDistance;
    // Focus offset is in ship-local metres so it follows changes in heading.
    double focusLocalX=0,focusLocalY=17,focusLocalZ=0;

    void Reset() { *this=OrbitCamera{}; }
    void Orbit(double deltaX,double deltaY) {
        if(!std::isfinite(deltaX)||!std::isfinite(deltaY))return;
        yaw=std::remainder(yaw+deltaX*0.003,6.283185307179586);
        pitch=std::clamp(pitch+deltaY*0.003,-0.25,1.42);
    }
    void Zoom(double wheelNotches) {
        if(!std::isfinite(wheelNotches))return;
        distance=std::clamp(distance*std::exp(-0.20*std::clamp(wheelNotches,-12.0,12.0)),
                            MinDistance,MaxDistance);
    }
    void Pan(double deltaX,double deltaY) {
        if(!std::isfinite(deltaX)||!std::isfinite(deltaY))return;
        // Drag the picture: MMB-right moves the target opposite the view-right axis.
        // Pan distances scale with orbit radius for useful motion both near and far.
        const double scale=distance*0.0014;
        const double c=std::cos(yaw),s=std::sin(yaw);
        const double cp=std::cos(pitch),sp=std::sin(pitch);
        focusLocalX+=scale*(c*deltaX-sp*s*deltaY);
        focusLocalY+=scale*cp*deltaY;
        focusLocalZ+=scale*(-s*deltaX-sp*c*deltaY);
    }
    Pose Calculate(const FloatState& ship) const {
        const double c=std::cos(ship.headingRad),s=std::sin(ship.headingRad);
        const double fx=ship.x+focusLocalX*c+focusLocalZ*s;
        const double fy=ship.heave+focusLocalY;
        const double fz=ship.z-focusLocalX*s+focusLocalZ*c;
        const double bearing=ship.headingRad+yaw;
        const double horizontal=distance*std::cos(pitch);
        return {
            fx+horizontal*std::sin(bearing),
            fy+distance*std::sin(pitch),
            fz+horizontal*std::cos(bearing),
            fx,fy,fz
        };
    }
};
}
