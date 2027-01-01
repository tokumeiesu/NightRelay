#include "../Source/NightRelay/NRTransportPhysics.h"
#include <cassert>
#include <iostream>
#include <limits>
int main(){using namespace NRTransport;assert(Norm(FlightMoment({1,1,1},{},0,1.225,16,10))==0);auto m=FlightMoment({1,-1,.5},{},50,1.225,16,10);assert(m.x>0&&m.y<0&&m.z>0);assert(FlightMoment({}, {1,0,0},50,1.225,16,10).x<0);assert(Buoyancy({0,4,1,0})==0);double f=Buoyancy({.5,4,1,0});assert(f>19000&&f<21000);assert(Buoyancy({.5,4,1,1})<f);assert(Buoyancy({.5,4,1,-1})>f);assert(WaterDrag({10,0,0},.5,120).x==-6000);assert(RudderMoment(-5,1,100)<0);assert(Buoyancy({std::numeric_limits<double>::quiet_NaN(),4,1,0})==0);std::cout<<"PASS flight control moments / buoyancy / drag / rudder\n";}
