
#include "../Source/NightRelay/NRRoadCarMath.h"
#include <cassert>
#include <iostream>
using namespace NRRoadCar;
int main(){
 for(const auto p:{Profile::Test160,Profile::Test220,Profile::Test300}){
  State s;double maxMove=0.,distance=0.;
  for(double now=0.;now<40.;){
   const double dt=MotionStep(p,s.speed);now+=dt;
   const auto step=Step(s,{1.,0.,false,false,false},dt,p);
   s=step.state;distance+=step.distance;maxMove=std::max(maxMove,std::abs(step.distance));
  }
  assert(std::abs(s.speed-TopSpeed(p))<.00001&&maxMove<=.8&&distance>500.);
  const double dt=MotionStep(p,s.speed);
  const auto corner=Step(s,{1.,1.,false,false,false},dt,p);
  assert(std::abs(corner.yaw/corner.distance)*s.speed*s.speed<=10.01);
  const auto brake=Step(s,{1.,0.,false,true,false},dt,p);
  assert(brake.state.speed<s.speed);
  std::cout<<(s.speed*3.6)<<" km/h policy cap, max step "<<maxMove<<" m\n";
 }
 assert(MotionStep(Profile::Standard,32.)==kStep);
 std::cout<<"PASS software profile and substeps; no game-road claim\n";
}

