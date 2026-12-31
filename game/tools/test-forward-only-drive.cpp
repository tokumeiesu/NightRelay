#include "../Source/NightRelay/NRForwardOnlyDrive.h"
#include <cassert>
#include <limits>
#include <iostream>
struct Mock {
 bool bReverseAsBrake=true,bThrottleAsBrake=true,require=true,automatic=false,hand=false;
 int gear=-1,target=-1;float gas=-1,brake=-1;
 void SetUseAutomaticGears(bool v){automatic=v;} void SetRequiresControllerForInputs(bool v){require=v;}
 void SetTargetGear(int v,bool now){assert(v>=1);target=v;if(now)gear=v;}
 int GetTargetGear(){return target;} int GetCurrentGear(){return gear;}
 void SetThrottleInput(float v){gas=v;} void SetBrakeInput(float v){brake=v;} void SetHandbrakeInput(bool v){hand=v;}
};
int main(){
 using namespace NRForwardOnlyDrive;
 Mock m;Configure(m);
 assert(!m.bReverseAsBrake&&!m.bThrottleAsBrake&&m.automatic&&!m.require&&m.gear==1);
 auto apply=[&](double speed,double limit){Apply(m,speed,limit,.2f,.8f,.25,.1);};
 apply(0,3);assert(m.gas==.2f&&m.brake==0&&!m.hand);
 apply(3,0);assert(m.gas==0&&m.brake==.8f&&!m.hand);
 apply(.1,0);assert(m.gas==0&&m.brake==.8f&&m.hand);
 apply(-.4,3);assert(m.gas==0&&m.brake==.8f&&!m.hand);
 m.gear=m.target=-1;apply(0,3);assert(m.gear==1&&m.gas==0&&m.brake==.8f);
 apply(std::numeric_limits<double>::quiet_NaN(),3);assert(m.gas==0&&m.brake==.8f);
 apply(3,3);assert(m.gas==0&&m.brake==.8f);
 std::cout<<"PASS AI brake keeps forward gear, prevents reverse throttle, and parks only when near rest\n";
}
