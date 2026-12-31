#include "../Source/NightRelay/NRBridgeGradeGuard.h"
#include <cassert>
#include <cmath>
#include <iostream>
int main(){
 using NRBridgeGrade::Weight;
 const auto cross=[&](double y){return Weight(600.,y,0.,0.,1250.,0.,360.);};
 assert(cross(0.)==0. && cross(760.)==0. && cross(-760.)==0.);
 assert(cross(1960.)==1. && cross(-1960.)==1.);
 assert(std::abs(cross(1360.)-.5)<1.e-10);
 assert(cross(761.)<1.e-5 && cross(1959.)>1.-1.e-5);
 double previous=0.;
 for(int y=761;y<=1960;++y){
  const double w=cross(y);
  assert(w>=previous && w<=1.);
  assert(std::abs(w-Weight(600.,y,1250.,0.,0.,0.,360.))<1.e-10);
  assert(std::abs(w-cross(-y))<1.e-10);
  previous=w;
 }
 assert(Weight(-755.,0.,0.,0.,1250.,0.,360.)==0.);
 assert(Weight(2005.,0.,0.,0.,1250.,0.,360.)==0.);
 // Fingerprint from the isolated public map example; never used by the engine.
 assert(Weight(-34408.,-42421.8,-34491.84894558,-42639.39629452,
     -34045.22585033,-41471.90847412,360.)==0.);
 assert(Weight(0.,0.,0.,0.,0.,0.,360.)==0.);
 std::cout<<"bridge grade guard: all boundary, orientation and measured approach cases passed\n";
}
