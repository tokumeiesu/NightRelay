#include "../Source/NightRelay/NRCompositePolicy.h"
#include <cassert>
#include <limits>
#include <iostream>
int main(){
 assert(NRComposite::ViewBits(3)==2&&NRComposite::ViewBits(34)==2&&NRComposite::ViewBits(63)==6&&NRComposite::ViewBits(128)==1&&NRComposite::ViewBits(255)==8);
 assert(NRComposite::ViewBits(0)==0&&NRComposite::ViewBits(256)==0&&NRComposite::ViewBits(30.5)==0);
 assert(NRComposite::RelativeRPCHouse(12,12,213,180,1.));
 assert(!NRComposite::RelativeRPCHouse(10,12,213,180,1.)&&!NRComposite::RelativeRPCHouse(12,12,213,4,1.));
 assert(!NRComposite::RelativeRPCHouse(12,12,213,180,4.));
using namespace NRComposite;
 assert(At(-.01,100).x==Extent-1);assert(At(16384.01,100).x==0);assert(!At(0,-1).valid());assert(!At(std::numeric_limits<double>::infinity(),10).valid());
 assert(Nearby({0,10},{Extent-1,11}));assert(!Nearby({0,10},{Extent-2,10}));assert(!Offset({0,0},0,-1).valid());assert(Offset({0,10},-1,0).x==Extent-1);
 assert(Owns(0,0));assert(!Owns(1,.5));assert(!Owns(.5,1));assert(!Owns(-.1,.5));
 for(int x=0;x<8;++x)for(int y=0;y<8;++y)for(int i=0;i<=10;++i)for(int j=0;j<=10;++j){double u=i/10.,v=j/10.;auto a=ImageUV({x,y},1,u,v),b=ImageUV({x,y},2,u,v);assert(a.valid()&&b.valid());assert(std::abs(a.u*8-x-u)<1e-10&&std::abs(a.v*8-y-v)<1e-10);assert(b.u==u&&b.v==v);}
 assert(!ImageUV({5,5},2,1.01,.5).valid());assert(ImageUV({5,5},1,1.01,.5).valid());assert(!ImageUV({7,7},1,1.01,.5).valid());assert(!ImageUV({5,5},0,.5,.5).valid());
 auto c=Hex("#aB01fF",7);assert(c.valid&&c.r==171&&c.g==1&&c.b==255);assert(Hex(L"#abcdef",7).valid);assert(!Hex("#nope00",7).valid);assert(!Hex("#fff",4).valid);
 const auto center=RegionalXY({8004,4004},0,0,1000,500,200000,300000);assert(center.valid&&std::abs(center.north)<1e-9&&std::abs(center.east)<1e-9);
 const auto edge=RegionalXY({Extent-1,4004},1,0,0,500,200000,300000);assert(edge.valid&&std::abs(edge.east+100000)<1e-8);
 assert(!RegionalXY({8004,4004},0,0,1000,500,0,300000).valid);
 assert(!RegionalXY({8004,4004},1,1,1001,500,200000,1000).valid);
 assert(FacadeHeightAligned(true,10,22,10,10,12));assert(!FacadeHeightAligned(true,40,52,10,10,12));
 assert(FacadeHeightAligned(false,40,52,10,10,12));assert(!FacadeHeightAligned(false,40,53,10,10,12));assert(!FacadeHeightAligned(false,40,52,10,11,12));
 assert(MaxPatches==9&&MaxBuildings==384&&MaxRing==32);std::cout<<"PASS composite coordinate wrap, 7744 UV pairs, cross-boundary rejection, color validation and limits\n";
}
