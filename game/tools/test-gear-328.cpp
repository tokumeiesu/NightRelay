#include "../Source/NightRelay/NRGroundGearMath.h"
#include <cassert>
#include <cmath>
int main(){using namespace NRGroundGear;assert(Spring(.1,0,30000,1500,10000)==3000);assert(Spring(.1,-1,30000,1500,10000)==4500);assert(Spring(.1,3,30000,1500,10000)==0);assert(Spring(-.1,-1,30000,1500,10000)==0);assert(Tire(100,3000,2000,.3)==-900);assert(Tire(-100,3000,2000,.3)==900);assert(RailGuide(.3,0,10000)==0);assert(RailGuide(.1,0,10000)==-3500);}
