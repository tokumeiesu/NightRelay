#include "../Source/NightRelay/NRMapProjection.h"
#include <cassert>
#include <limits>
#include <iostream>
using namespace NRMapProjection;
int main(){
    NRMapProjection::LabelRect a{},b{};
    assert(NRMapProjection::mapLabelBox(180,200,100,640,480,false,a));
    assert(!NRMapProjection::mapLabelBox(620,200,90,640,480,false,b));
    assert(NRMapProjection::mapLabelBox(620,200,90,640,480,true,b));
    assert(!NRMapProjection::overlaps(a,b));
    assert(NRMapProjection::mapLabelBox(190,201,105,640,480,false,b));
    assert(NRMapProjection::overlaps(a,b));
    assert(!NRMapProjection::mapLabelBox(200,60,90,640,480,false,b));
    assert(!NRMapProjection::mapLabelBox(200,400,90,640,480,false,b));

 constexpr double w=1280.,h=720.,r=600.;
 const Geo zero{0.,0.};
 auto north=playerMarker(zero,{.0001,0.},true,zero,r,w,h);
 assert(north.kind==PlayerMarkerKind::Position&&north.hasDirection);
 assert(std::abs(north.x-w*.5)<1.e-7&&std::abs(north.y-h*.48)<1.e-7&&std::abs(north.dx)<1.e-9&&north.dy<-.999);
 auto east=playerMarker({1.,2.},{1.,2.001},true,zero,r,w,h);
 assert(east.kind==PlayerMarkerKind::Position&&east.x>north.x&&east.y<north.y&&east.dx>.99);
 auto cart=playerMarker({1.,2.},{.999,2.},true,zero,r,w,h);
 assert(cart.kind==PlayerMarkerKind::Position&&cart.dy>.99); // active pawn turned while map remained open
 auto moved=playerMarker({2.,3.},{2.,3.001},true,zero,r,w,h);
 assert(moved.kind==PlayerMarkerKind::Position&&moved.x>east.x&&moved.y<east.y);
 auto off=playerMarker({0.,5.},{0.,5.001},true,zero,20000.,w,h);
 assert(off.kind==PlayerMarkerKind::Offscreen&&off.dx>.999&&off.x==w-15.);
 auto above=playerMarker({5.,0.},{5.001,0.},true,zero,20000.,w,h);
 assert(above.kind==PlayerMarkerKind::Offscreen&&above.dy<-.999&&above.y==MapHeader+15.);
 auto back=playerMarker({0.,160.},{0.,160.1},true,zero,r,w,h);
 assert(back.kind==PlayerMarkerKind::Behind&&!back.hasDirection);
 auto reset=playerMarker({0.,160.},{0.,160.1},true,{0.,160.},r,w,h);
 assert(reset.kind==PlayerMarkerKind::Position&&reset.hasDirection&&std::abs(reset.x-w*.5)<1.e-7);
 auto seam=playerMarker({45.,179.999},{45.,-179.999},true,{45.,179.999},r,w,h);
 assert(seam.kind==PlayerMarkerKind::Position&&seam.dx>.999&&std::abs(seam.dy)<.001);
 auto upright=playerMarker({1.,1.},{1.,1.},true,zero,r,w,h);
 assert(upright.kind==PlayerMarkerKind::Position&&!upright.hasDirection);
 auto missing=playerMarker({std::numeric_limits<double>::quiet_NaN(),0.},zero,false,zero,r,w,h);
 assert(missing.kind==PlayerMarkerKind::Unavailable);
 assert(recenterHit(1150,28,w)&&!recenterHit(1090,28,w)&&!recenterHit(1150,52,w));
 // Latitude/longitude and viewport anchoring remain exact after crossing the
 // antimeridian, changing zoom and reopening from a distant map center.
 for(const Geo here: {Geo{32.84280,129.83555},Geo{-56.23887,-179.999},Geo{49.61,6.13}})
  for(double zoom:{0.,4.,12.,16.}){
   const auto m=playerMarker(here,here,false,here,radius(260.,zoom),w,h);
   assert(m.kind==PlayerMarkerKind::Position&&std::abs(m.x-w*.5)<1.e-6&&std::abs(m.y-h*.48)<1.e-5);
  }
 std::cout<<"PASS map player: movement, yaw, warp, dateline, edge and backside, no fabricated fix, recenter hit\n";
}
