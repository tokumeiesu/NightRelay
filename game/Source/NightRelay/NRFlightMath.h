#pragma once
#include <algorithm>
#include <cmath>
// SI units, low-order game flight model. No real-world flight planning or certified dynamics.
namespace NRFlight {
struct Vec {double x=0,y=0,z=0;Vec operator+(Vec b)const{return {x+b.x,y+b.y,z+b.z};}Vec operator-(Vec b)const{return {x-b.x,y-b.y,z-b.z};}Vec operator*(double s)const{return {x*s,y*s,z*s};}};
inline double Dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}inline double Norm(Vec a){return std::sqrt(Dot(a,a));}inline Vec Unit(Vec a){double n=Norm(a);return n>1e-8?a*(1/n):Vec{};}inline bool Finite(Vec v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
struct Airframe {double mass=1100,area=16.2,maxThrust=2600,cl0=.25,clSlope=4.8,stallAngle=.26,cd0=.032,induced=.055;};
struct State {Vec position,velocity;};
struct Result {Vec acceleration;double airspeed=0,lift=0,drag=0,alpha=0;bool stalled=false,valid=false;};
inline Result Forces(const Airframe& a,const State& s,Vec forward,Vec up,Vec wind,double throttle,double density){
 Result r;if(!Finite(s.position)||!Finite(s.velocity)||!Finite(forward)||!Finite(up)||!Finite(wind)||!std::isfinite(throttle)||!std::isfinite(density)||density<0||density>2||!(a.mass>0&&a.area>0&&a.maxThrust>=0&&a.stallAngle>.01&&a.stallAngle<1&&a.clSlope>0&&a.cd0>=0&&a.induced>=0))return r;
 forward=Unit(forward);up=Unit(up-forward*Dot(up,forward));if(Norm(forward)<.9||Norm(up)<.9)return r;
 Vec flow=s.velocity-wind;double speed=Norm(flow);if(!std::isfinite(speed)||speed>500)return r;r.airspeed=speed;Vec force=forward*(a.maxThrust*std::clamp(throttle,0.,1.));
 if(speed>.1){Vec direction=Unit(flow);r.alpha=std::atan2(-Dot(direction,up),Dot(direction,forward));r.stalled=std::abs(r.alpha)>a.stallAngle;double bounded=std::clamp(r.alpha,-a.stallAngle,a.stallAngle),cl=a.cl0+a.clSlope*bounded;if(r.stalled)cl*=std::max(0.,std::cos(std::min(1.57079632679,(std::abs(r.alpha)-a.stallAngle)*1.5)));double cd=a.cd0+a.induced*cl*cl+(r.stalled?.5*std::sin(r.alpha)*std::sin(r.alpha):0.);double q=.5*density*speed*speed*a.area;r.lift=q*cl;r.drag=q*cd;Vec lift=Unit(up-direction*Dot(up,direction));force=force+lift*r.lift-direction*r.drag;}
 r.acceleration=force*(1/a.mass)+Vec{0,0,-9.80665};r.valid=Finite(r.acceleration);return r;
}
inline bool Step(State& s,const Result& r,double dt){if(!r.valid||!std::isfinite(dt)||dt<=0||dt>.05||!Finite(s.position)||!Finite(s.velocity))return false;State n=s;n.velocity=n.velocity+r.acceleration*dt;n.position=n.position+n.velocity*dt;if(!Finite(n.velocity)||!Finite(n.position))return false;s=n;return true;}
}
