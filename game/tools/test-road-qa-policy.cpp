#include "../Source/NightRelay/NRRoadQAPolicy.h"
#include <cassert>
#include <iostream>
#include <limits>
using namespace NRRoadQA;
int main(){
 const XY a={0,100}, b={1000,100};
 auto gate=[&](XY x,XY y,bool last=true,bool physical=true,double covered=3600){
   return FinishCrossing(x,y,a,b,last,physical,covered,4000)==GateResult::Forward;
 };
 assert(gate({620,100},{1470,100})); // 8.5m / tick, both ends outside old 2.5m radius.
 assert(gate({980,112},{1000,130}));
 assert(gate({950,0},{1100,195}));
 assert(!gate({1500,100},{900,100}));
 assert(!gate({1000,100},{1400,100}));
 assert(!gate({1250,100},{1500,100}));
 assert(!gate({900,410},{1450,411}));
 assert(!gate({980,-500},{1005,700}));
 assert(!gate({5,100},{3000,100}));
 assert(!gate({900,100},{1100,100},false));
 assert(!gate({900,100},{1100,100},true,false));
 assert(!gate({900,100},{1100,100},true,true,3000));
 assert(!gate({900,100},{std::numeric_limits<double>::infinity(),100}));
 assert(PermitTerrainFit(false,true,false,true,true,.93,12.,7.));
 assert(PermitTerrainFit(true,false,false,true,true,.93,.1,.2));
 assert(!PermitTerrainFit(false,true,false,true,false,.93,12.,7.));
 assert(!PermitTerrainFit(false,true,false,false,true,.93,12.,7.));
 assert(!PermitTerrainFit(false,true,false,true,true,.13,12.,7.));
 assert(!PermitTerrainFit(false,true,true,true,true,.93,12.,7.));
 assert(!PermitTerrainFit(false,true,false,true,true,.93,19.,7.));
 std::cout<<"PASS swept forward gate, lane-at-crossing, late/missing progress and invalid movement; only tagged same-collider slope fit is eligible\n";
}
