#pragma once
#include "NRFlightMath.h"
namespace NRTransport {
using NRFlight::Vec;using NRFlight::Finite;using NRFlight::Norm;using NRFlight::Dot;using NRFlight::Unit;
inline Vec Cross(Vec a,Vec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
// Low-order control response in local body axes, not a certified aircraft model.
inline Vec FlightMoment(Vec controls,Vec localRate,double speed,double density,double area,double span){
 if(!Finite(controls)||!Finite(localRate)||!std::isfinite(speed)||!std::isfinite(density)||!std::isfinite(area)||!std::isfinite(span)||speed<0||speed>500||density<0||density>2||area<=0||span<=0)return {};
 double q=.5*density*speed*speed*area*span;
 auto f=[&](double c,double rate,double k){return q*std::clamp(k*std::clamp(c,-1.,1.)-.045*rate,-.25,.25);};return {f(controls.x,localRate.x,.11),f(controls.y,localRate.y,.08),f(controls.z,localRate.z,.06)};
}
// Water surface must be supplied by a trusted world-water source. No implicit global sea plane.
struct FloatPoint{double depth=0,volume=0,fullDepth=1,verticalSpeed=0;};
inline double Buoyancy(FloatPoint p,double density=1025.){
 if(!std::isfinite(p.depth)||!std::isfinite(p.volume)||!std::isfinite(p.fullDepth)||!std::isfinite(p.verticalSpeed)||!std::isfinite(density)||p.depth<=0||p.volume<=0||p.fullDepth<=0||density<=0||density>1500)return 0;
 double hydro=density*9.80665*p.volume*std::clamp(p.depth/p.fullDepth,0.,1.);return std::clamp(hydro-p.verticalSpeed*density*p.volume*2.,0.,density*9.80665*p.volume*1.5);
}
inline Vec WaterDrag(Vec velocity,double submerged,double coefficient){if(!Finite(velocity)||!std::isfinite(submerged)||!std::isfinite(coefficient)||submerged<=0||coefficient<0)return {};return velocity*(-coefficient*std::min(1.,submerged)*Norm(velocity));}
inline double RudderMoment(double forwardSpeed,double rudder,double scale){if(!std::isfinite(forwardSpeed)||!std::isfinite(rudder)||!std::isfinite(scale)||scale<0)return 0;return std::clamp(rudder,-1.,1.)*forwardSpeed*std::abs(forwardSpeed)*scale;}
}
