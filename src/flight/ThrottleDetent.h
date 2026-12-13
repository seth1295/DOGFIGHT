#pragma once
// DOGFIGHT lever-to-JSBSim turbine mapping.
// The user's HOTAS/keyboard lever always remains [0,1]. Only the last
// part of lever travel passes through the military-power detent into reheat.
// JSBSim turbine augmethod=2 accepts [0,1] for dry and (1,2] for wet thrust.
#include <algorithm>
#include <cmath>
namespace dogflight {
inline constexpr double kAfterburnerDetent=0.82;
inline double TurbineThrottleFromLever(double lever) noexcept {
    if (!std::isfinite(lever)) return 0.0;
    lever=std::clamp(lever,0.0,1.0);
    return lever<=kAfterburnerDetent
        ? lever/kAfterburnerDetent
        : 1.0+(lever-kAfterburnerDetent)/(1.0-kAfterburnerDetent);
}
inline double AfterburnerFromLever(double lever) noexcept {
    return std::clamp(TurbineThrottleFromLever(lever)-1.0,0.0,1.0);
}
} // namespace dogflight
