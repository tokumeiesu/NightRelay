#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Standalone vehicle policy for the standard (non-Chaos) game build. Units:
// metres/second, radians, seconds. The Pawn alone owns swept world motion.
namespace NRRoadCar {
constexpr double kStep=.025, kFrameLimit=.10, kForward=32., kReverse=8.;
enum class Profile { Standard, Test160, Test220, Test300 };
inline double TopSpeed(Profile p){switch(p){case Profile::Test160:return 160./3.6;case Profile::Test220:return 220./3.6;case Profile::Test300:return 300./3.6;default:return kForward;}}
inline double MotionStep(Profile p,double speed){return p==Profile::Standard?kStep:std::min(kStep,.80/(std::abs(speed)+.40));}
// Production trims share the existing wheel contacts, sweep and road support
// code. Acceleration and steering limits are independent of test profiles.
enum class Trim { Coupe, City, Touring, Trail, Electric, Shuttle };
struct Tune { double top,thrust,fade,brakes,steer,lateral,drag; };
inline constexpr Tune Handling(Trim t){
 switch(t){
  case Trim::City:     return {39.,4.7,.029,7.2,.603,8.1,.026};
  case Trim::Touring:  return {55.,6.3,.028,8.8,.524,9.8,.021};
  case Trim::Trail:    return {45.,4.9,.025,7.5,.488,7.3,.032};
  case Trim::Electric: return {59.,9.3,.037,9.9,.535,10.,.036};
  case Trim::Shuttle:  return {31.,3.1,.041,6.3,.533,6.4,.036};
  default:             return {58.,7.5,.026,9.7,.566,10.3,.019};
 }
}
struct State { double speed=0., steer=0.; };
struct Input { double throttle=0., turn=0.; bool reversing=false,handbrake=false,menu=false; };
struct Move { State state; double distance=0., yaw=0.; };
inline double clamp(double x,double mn,double mx){return std::isfinite(x)?std::clamp(x,mn,mx):0.;}
inline double toward(double x,double v,double m){return x<v?std::min(x+m,v):std::max(x-m,v);}
inline bool CanChangeGear(double speed){return std::isfinite(speed)&&std::abs(speed)<=.60;}
inline bool CanExit(double speed){return std::isfinite(speed)&&std::abs(speed)<=.85;}
inline Move Step(State last,Input c,double time,Profile profile=Profile::Standard){
 const double dt=clamp(time,0.,kStep);
 const double cap=TopSpeed(profile);
 const double old=clamp(last.speed,-kReverse,cap);
 const bool fast=profile!=Profile::Standard&&!c.reversing;
 const bool stop=c.handbrake||c.menu;
 const double wanted=stop?0.:clamp(c.throttle,-1.,1.);
 const double targetTurn=c.menu?0.:clamp(c.turn,-1.,1.);
 const double turn=toward(clamp(last.steer,-1.,1.),targetTurn,4.2*dt);
 const double direct=c.reversing?-1.:1.;
 const double drag=.22+.023*std::abs(old);
 double speed;
 if(stop||wanted<-.015||old*direct<-.035||wanted<=.015){
  const double rate=stop?10.8:wanted<-.015?6.8*(-wanted)+.6:old*direct<-.035?5.:drag;
  speed=toward(old,0.,rate*dt);
 }else{
  const double rate=fast? 10.5*wanted/(1.+std::abs(old)*.007)-drag : (c.reversing?2.5:4.2)*wanted/(1.+std::abs(old)*.040)-drag;
  speed=direct*std::clamp(old*direct+rate*dt,0.,c.reversing?kReverse:cap);
 }
 const double distance=(old+speed)*.5*dt;
 // Speed-sensitive bicycle steering. Reverse motion reverses yaw naturally.
 constexpr double wheelbase=2.49;
 double wheelAngle=.54*turn/(1.+std::abs(old)*.052);
 if(fast){const double limit=std::atan(10.*wheelbase/std::max(1.,old*old));wheelAngle=std::clamp(wheelAngle,-limit,limit);}
 return {{speed,turn},distance,distance*std::tan(wheelAngle)/wheelbase};
}
inline Move Drive(State last,Input c,double time,Trim model,double grade){
 const auto tune=Handling(model);
 const double dt=clamp(time,0.,kStep),v=clamp(last.speed,-kReverse,tune.top),a=std::abs(v);
 const double dir=c.reversing?-1.:1.,gas=c.menu?0.:clamp(c.throttle,-1.,1.);
 const double gradient=std::sin(clamp(grade,-.36,.36))*9.81;
 const double drag=.23+tune.drag*a+.00026*a*a;
 double speed=0.;
 if(c.handbrake||c.menu||gas<-.02||dir*v<-.03){
  const double force=c.menu?13.:c.handbrake?8.6:dir*v<-.03?5.:(-gas)*tune.brakes+.65;
  speed=toward(v,0.,dt*force);
 }else if(gas>.02){
  const double torque=c.reversing?2.6:tune.thrust/(1.+tune.fade*a);
  speed=dir*clamp(v*dir+dt*(torque*gas-drag-gradient*dir),0.,c.reversing?kReverse:tune.top);
 }else{
  const double coast=drag+(model==Trim::Electric?.63:.0)+gradient*dir;
  speed=a<.12?0.:dir*clamp(v*dir-dt*coast,0.,c.reversing?kReverse:tune.top);
 }
 const double x=c.menu?0.:clamp(c.turn,-1.,1.);
 const double demand=std::abs(x)<.043?0.:std::copysign(std::pow((std::abs(x)-.043)/.957,1.28),x);
 const double centre=std::abs(demand)<.04?5.9:3.84;
 const double wheel=toward(clamp(last.steer,-1.,1.),demand,dt*centre);
 const double distance=(speed+v)*.5*dt;
 const double lateral=(c.handbrake?1.32:1.)*tune.lateral;
 const double limit=std::atan(lateral*2.46/std::max(1.,v*v));
 const double angle=std::min(tune.steer/(1.+a*.045),limit)*wheel;
 return {{speed,wheel},distance,distance*std::tan(angle)/2.46};
}
struct Surface { double centre=0.,pitch=0.,roll=0.; bool supported=false; };
// Order: front left, front right, rear left, rear right. The Newtonian
// chassis is not simulated here; heights are actual collision-ground traces.
inline Surface Support(const std::array<double,4>& h,const std::array<double,4>& up){
 for(int i=0;i<4;++i)if(!std::isfinite(h[i])||!std::isfinite(up[i])||up[i]<.68)return {};
 const auto bounds=std::minmax_element(h.begin(),h.end());
 const double fore=(h[0]+h[1]-h[2]-h[3])*.5;
 const double side=(h[1]+h[3]-h[0]-h[2])*.5;
 if(*bounds.second-*bounds.first>.98||std::abs(fore)>.80||std::abs(side)>.47||
    std::abs(h[0]+h[3]-h[1]-h[2])>.41)return {};
 return {(h[0]+h[1]+h[2]+h[3])*.25,std::atan2(fore,2.46),std::atan2(side,1.24),true};
}
inline bool Reachable(double rise,double travel){
 return std::isfinite(rise)&&std::isfinite(travel)&&std::abs(rise)<=.095+.45*std::abs(travel);
}
}
