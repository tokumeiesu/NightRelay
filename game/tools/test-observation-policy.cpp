#include "../Source/NightRelay/NRObservationPolicy.h"
#include <cassert>
#include <limits>
#include <iostream>
int main(){using namespace NRObservation;
 for(const auto* estimate:{"overture:floor-estimate","aerial:roof-estimate","gsi:roof-height-estimate","overture:roof-height-estimate","unknown"})
  assert(!MeasuredAnchor(estimate,true)&&AppearanceFor(false,false)==Appearance::Outline);
 assert(MeasuredAnchor("plateau:measuredHeight",true)&&MeasuredAnchor("overture:height",true)&&!MeasuredAnchor("gba:height",false));
 assert(AppearanceFor(true,false)==Appearance::ObservedFaces&&AppearanceFor(false,true)==Appearance::ObservedFaces);
 assert(ObstructionPost(40000.)==120.&&ObstructionPost(62.)==62.&&ObstructionPost(-1.)==0.);
 assert(HintPoint(-.02,1.02)&&!HintPoint(-1.01,.5)&&!HintPoint(.5,std::numeric_limits<double>::infinity()));
 assert(HintEdge(20)&&HintEdge(36000)&&!HintEdge(19.99)&&!HintEdge(36100));
 assert(PrioritizePhotogrammetry(true,true,true,false)&&!PrioritizePhotogrammetry(false,true,true,true));
 assert(!PrioritizePhotogrammetry(true,false,true,false)&&PrioritizePhotogrammetry(true,false,true,true));
 assert(PrioritizePhotogrammetry(true,false,false,false));
 std::cout<<"PASS no synthetic solid, measured collision eligibility, bounded nonphysical obstruction hints and multiview priority\n";
}
