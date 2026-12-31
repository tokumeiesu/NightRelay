#include "../Source/NightRelay/NRRoadCarMath.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
using namespace NRRoadCar;
struct Trial {State state;double metres=0.,yaw=0.;};
void Frame(Trial& t,Input input,double dt){
 double remaining=clamp(dt,0.,kFrameLimit);
 while(remaining>1.e-6){
  const double step=std::min(remaining,kStep);
  const auto outcome=Step(t.state,input,step);
  t.state=outcome.state;t.metres+=outcome.distance;t.yaw+=outcome.yaw;remaining-=step;
 }
}
void simulate(Trial& t,Input input,int hz,double seconds){
 for(int i=0;i<int(hz*seconds);++i)Frame(t,input,1./hz);
}
int main(){
 Trial a,b;
 simulate(a,{1.,0.,false,false,false},60,6.);
 simulate(b,{1.,0.,false,false,false},30,6.);
 assert(a.metres>44.&&a.state.speed>10.&&a.state.speed<kForward);
 assert(std::abs(a.metres-b.metres)<.06&&std::abs(a.state.speed-b.state.speed)<.03);
 assert(!CanChangeGear(a.state.speed)&&!CanExit(a.state.speed));
 const double coast=a.metres;
 simulate(a,{-1.,0.,false,false,false},60,3.5);
 assert(CanChangeGear(a.state.speed)&&a.metres>coast&&a.metres<coast+30.);
 const double beforeReverse=a.metres;
 simulate(a,{1.,.6,true,false,false},60,4.);
 assert(a.state.speed<0.&&a.state.speed>=-kReverse&&a.metres<beforeReverse&&a.yaw<-.25);
 simulate(a,{1.,1.,true,false,true},60,3.);
 assert(CanExit(a.state.speed)&&a.state.speed==0.&&std::abs(a.state.steer)<.001);
 simulate(a,{1.,0.,false,false,true},60,2.);
 assert(a.state.speed==0.); // holding accelerator with map open cannot creep.
 simulate(a,{1.,1.,false,false,false},60,3.);
 assert(a.state.speed>8.);
 simulate(a,{1.,1.,false,true,false},60,1.3);
 assert(CanExit(a.state.speed)&&a.state.speed==0.);
 const auto flat=Support({1.,1.,1.,1.},{1.,1.,1.,1.});
 const auto slope=Support({1.48,1.54,1.09,1.15},{.99,.98,.96,.95});
 assert(flat.supported&&std::abs(flat.centre-1.)<1.e-7&&std::abs(flat.pitch)<1.e-7);
 assert(slope.supported&&slope.pitch>.10&&slope.roll>.03);
 assert(!Support({1.,1.,1.,-.3},{1.,1.,1.,1.}).supported);
 assert(!Support({1.,1.,1.,1.},{1.,1.,1.,.3}).supported);
 assert(!Support({1.,1.,1.,std::numeric_limits<double>::quiet_NaN()},{1.,1.,1.,1.}).supported);
 assert(Reachable(.062,.11)&&!Reachable(.8,.17)&&!Reachable(-2.,.10));
 std::cout<<"PASS standard road-car motion: "<<coast<<" m at 6 s, user brake/handbrake/map stop, reverse steering, frame substeps and no fabricated ground\n";
}
