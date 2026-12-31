#include "../Source/NightRelay/NRPhotogrammetryPolicy.h"
#include <cassert>
using namespace NRPhotogrammetry;
int main() {
 const Point a{0,0,0},b{8,0,0};
 const Point wall[3]{{1,.10,2},{2,.10,2},{1,.10,3}};
 auto w=AlignFacade(wall,a,b,8,1);
 assert(w.aligned&&w.maxOff>.09&&w.maxOff<.11);
 assert(w.vertices[0].y==-.015&&w.vertices[0].z==wall[0].z);
 assert(WallFusionFor(1,true,true,true,true,w.maxOff)==WallFusion::Atlas);
 assert(WallFusionFor(1,true,true,true,false,w.maxOff)==WallFusion::Rgb);
 assert(WallFusionFor(2,true,true,true,true,w.maxOff)==WallFusion::Withhold);
 assert(WallFusionFor(1,false,true,true,true,w.maxOff)==WallFusion::Withhold);
 assert(WallFusionFor(1,true,false,true,true,w.maxOff)==WallFusion::Withhold);
 assert(WallFusionFor(1,true,true,true,false,.20)==WallFusion::Withhold);
 assert(WallFusionFor(1,true,true,false,true,.33)==WallFusion::Withhold);
 assert(WallFusionFor(1,true,true,false,false,.01)==WallFusion::Withhold);
 assert(WallFusionFor(0,false,false,true,false,0.)==WallFusion::Independent);
 const Point adjacent[3]{{1,.34,2},{2,.34,2},{1,.34,3}};
 assert(!AlignFacade(adjacent,a,b,8,1).aligned);
 const Point roof[3]{{1,.10,7},{2,.10,7},{1,1.10,7}};
 assert(!AlignFacade(roof,a,b,8,1).aligned);
 const Point floating[3]{{1,.10,8},{2,.10,8},{1,.10,9}};
 assert(!AlignFacade(floating,a,b,8,1).aligned);
}
