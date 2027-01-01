#pragma once
#include <cmath>
namespace NRNearPhoto {
// Local terrain has 64 or 96 cells per z14 tile. A z17 parent covers 1/8 of each axis.
struct Patch {int x=-1,y=-1,section=-1; bool valid()const{return section>=0;}};
inline Patch Locate(double mx,double my,int cx,int cy,int width){
 if(!std::isfinite(mx)||!std::isfinite(my)||cx<0||cx>=16384||cy<0||cy>=16384||my<0||my>=16384||(width!=1&&width!=3&&width!=5))return {};
 mx=std::fmod(mx,16384.);if(mx<0)mx+=16384.;
 const int px=int(std::floor(mx*8.)),py=int(std::floor(my*8.));
 int dx=px/8-cx; if(dx>8192)dx-=16384; if(dx< -8192)dx+=16384;
 const int ix=dx+width/2,iy=py/8-cy+width/2;
 if(ix<0||ix>=width||iy<0||iy>=width)return {};
 return {px,py,iy*width+ix};
}
inline int MosaicOffset(int child,int row){return ((child/2*256+row)*512+child%2*256)*4;}
inline int Cells(int grid){return grid>=9&&(grid-1)%8==0?(grid-1)/8:0;}

// Local verified data does not wait for an unrelated network worker. Geometry,
// rate/cooldown and single in-flight decoder gates still apply to both paths.
enum class Start {Wait,Cached,Provider};
inline Start Choose(bool ready,bool unchanged,bool cooldown,bool usableCache,bool networkBusy){
 if(!ready||unchanged)return Start::Wait;
 if(!cooldown&&usableCache)return Start::Cached;
 if(cooldown||networkBusy)return Start::Wait;
 return Start::Provider;
}
// A worker can publish the canonical photo that it is about to use. Only an
// independent input change may abort it; the terminal photo ID is checked
// against the current manifest before any upload.
struct Refresh {bool abort=false,discardVisible=false,wake=false;};
inline Refresh OnCompositeChange(bool inputsChanged,bool photoChanged,bool photoAvailable,bool visible,bool inFlight){
 if(inputsChanged)return {inFlight,visible,true};
 if(photoChanged&&photoAvailable&&!inFlight)return {false,visible,true};
 return {};
}
}
