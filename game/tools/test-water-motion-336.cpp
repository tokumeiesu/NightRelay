#include "../Source/NightRelay/NRWaterMotion.h"
#include "../Source/NightRelay/NRTransportPhysics.h"
#include <cassert>
#include <iostream>
#include <limits>
using namespace NRWaterMotion;
int main(){Sample s[]={{1000,0},{1600,1},{2200,-1}};double z=0;assert(Tide(s,3,1300,z)&&std::abs(z-.5)<1e-9);assert(!Tide(s,3,900,z));assert(!Tide(s,3,2300,z));Sample bad[]={{0,1},{20000,2}};assert(!Tide(bad,2,500,z));Sample unsorted[]={{5,1},{4,2}};assert(!Tide(unsorted,2,4,z));
 for(int i=0;i<1000;++i){auto a=At(i*.1,3,i*.01,.12),b=At(i*.1,3,i*.01+.0001,.12);assert(std::abs(a.height)<=.120001);assert(std::abs((b.height-a.height)/.0001-a.vertical)<.001);assert(NRTransport::Buoyancy({.4+a.height,1,1,-a.vertical})>0);}assert(At(1,2,3,0).height==0);assert(BedCell(-2,-3,-4,-5,true,true));assert(!BedCell(-2,-3,-4,-5,true,false));assert(!BedCell(-2,0,-4,-5,true,true));assert(!BedCell(-2,-3,-4,-5,false,true));std::cout<<"PASS tide bounds and gaps / analytic wave velocity / buoyancy / bathymetric datum gates\n";}
