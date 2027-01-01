#include "../Source/NightRelay/NRRealityPolicy.h"
#include <cassert>
#include <limits>
#include <iostream>
using namespace NRReality;
int main(){
 assert(Select(49.6116,6.1319)==Source::Luxembourg);
 assert(Select(35.68,139.76)==Source::Plateau);
 assert(Select(48.85,2.35)==Source::Terrain);
 assert(Select(49.66,6.13)==Source::Terrain);
 assert(Select(46.948,7.447)==Source::Switzerland);
 assert(Select(52.37,4.90)==Source::Netherlands);assert(Select(51.92,4.48)==Source::Netherlands);assert(Select(52.09,5.12)==Source::Netherlands);
 assert(Select(0,0)==Source::Terrain);
 assert(Select(std::numeric_limits<double>::quiet_NaN(),0)==Source::Terrain);
 assert(GroundCandidate(.2,.99));assert(GroundCandidate(-2,.82));
 assert(!GroundCandidate(2.01,1));assert(!GroundCandidate(0,.5));assert(!GroundCandidate(0,1.2));
 assert(!GroundCandidate(std::numeric_limits<double>::infinity(),1));
 assert(NeighborCandidate(100,100.2,1));assert(!NeighborCandidate(100,100.5,1));assert(!NeighborCandidate(100,100,0));
 assert(InBounds(35.7,139.7,35.6,139.6,35.8,139.8));
 assert(!InBounds(35.9,139.7,35.6,139.6,35.8,139.8));
 assert(!InBounds(35.7,139.7,35.8,139.6,35.6,139.8));
 assert(!InBounds(35.7,139.7,35.6,179.,35.8,-179.));
 assert(!ValidLocation(90,0));
 for(int i=-1;i<10000;++i){auto p=NearbyLanding(i);assert(std::hypot(p.north,p.east)<=16.01);}
 assert(NearbyLanding(0).north==0&&NearbyLanding(0).east==0);assert(NearbyLanding(25).north==0&&NearbyLanding(25).east==0);
 std::cout<<"PASS catalog coordinate selection / finite checks / reference height / slope / neighborhood consistency\n";
}
