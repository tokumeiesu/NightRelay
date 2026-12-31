#pragma once
#include <cmath>
#include <algorithm>
namespace NRGroundGear {
// SI units: normal reaction from a compressed spring, with bounded rebound and force.
inline double Spring(double compression,double normalVelocity,double stiffness,double damping,double limit){if(!std::isfinite(compression)||!std::isfinite(normalVelocity)||!std::isfinite(stiffness)||!std::isfinite(damping)||!std::isfinite(limit)||compression<=0||stiffness<=0||damping<0||limit<=0)return 0.;return std::clamp(compression*stiffness-normalVelocity*damping,0.,limit);}
inline double Tire(double velocity,double normalForce,double damping,double friction){if(!std::isfinite(velocity)||!std::isfinite(normalForce)||!std::isfinite(damping)||!std::isfinite(friction)||normalForce<=0||damping<0||friction<0)return 0.;return std::clamp(-velocity*damping,-normalForce*friction,normalForce*friction);}
// A rail guide needs a verified rail tangent and a bounded lateral offset, not a fabricated track.
inline double RailGuide(double offset,double speed,double normalForce){if(!std::isfinite(offset)||!std::isfinite(speed)||!std::isfinite(normalForce)||std::abs(offset)>.25||normalForce<=0)return 0.;return std::clamp(-offset*80000.-speed*6000.,-.35*normalForce,.35*normalForce);}
}
