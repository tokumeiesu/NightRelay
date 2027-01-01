#pragma once
#include <algorithm>
#include <cmath>
namespace NRVehicleLookahead {
// centimetres; use measured velocity, never extrapolate terrain itself.
inline double Distance(double speed,double seconds=1.){return std::isfinite(speed)&&speed>0?std::clamp(speed*seconds,0.,3000.):0.;}
inline int ProbeCount(double distance){return std::isfinite(distance)&&distance>=100?int(std::clamp(std::ceil(distance/500.),1.,6.)):0;}
inline bool Compatible(double delta,double distance,double normal){return std::isfinite(delta)&&std::isfinite(distance)&&std::isfinite(normal)&&distance>0&&std::abs(delta)<=distance*.35&&normal>=.82&&normal<=1.001;}
}
