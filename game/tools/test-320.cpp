#include "../Source/NightRelay/NRLODPolicy.h"
#include "../Source/NightRelay/NRObstruction.h"
#include <cassert>
#include <iostream>
int main(){using namespace NRLODPolicy;assert(Relevant(true,true,1,100));assert(!Relevant(false,true,1,100));assert(!Relevant(true,false,1,100));assert(!Relevant(true,true,3.01,100));assert(!Relevant(true,true,1,90001));assert(!Promote(false,false));assert(!Promote(true,true));assert(Promote(true,false));
using NRRoadPatch::Sample;std::array<Sample,4> e={Sample{true,10,.99},Sample{true,10.02,.99},Sample{true,10,.99},Sample{true,9.98,.99}};
assert(NRObstruction::IsolatedRise({true,10.2,.99},e,10));assert(!NRObstruction::IsolatedRise({true,10.04,.99},e,10));assert(!NRObstruction::IsolatedRise({true,11,.99},e,10));assert(!NRObstruction::IsolatedRise({true,10.2,.3},e,10));e[0].hit=false;assert(!NRObstruction::IsolatedRise({true,10.2,.99},e,10));std::cout<<"PASS LOD promotion / stale cook rejection / conservative rise classification\n";}
