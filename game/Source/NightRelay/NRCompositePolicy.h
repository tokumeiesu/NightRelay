#pragma once
#include <cmath>
#include <algorithm>
#include <cstdint>
namespace NRComposite {
constexpr int Extent=131072,MaxPatches=5,MaxBuildings=384,MaxRing=32;
struct Patch{int x=-1,y=-1;bool valid()const{return x>=0&&x<Extent&&y>=0&&y<Extent;}};
inline Patch At(double x,double y){if(!std::isfinite(x)||!std::isfinite(y)||y<0||y>=Extent/8)return {};x=std::fmod(x,Extent/8.);if(x<0)x+=Extent/8.;return {int(x*8),int(y*8)};}
inline Patch Offset(Patch p,int x,int y){return p.valid()?Patch{(p.x+x+Extent)%Extent,p.y+y}:Patch{};}
inline bool Nearby(Patch a,Patch b){if(!a.valid()||!b.valid())return false;const int d=std::abs(a.x-b.x);return std::min(d,Extent-d)<=1&&std::abs(a.y-b.y)<=1;}
// Regional reference plane: same z14 origin and centimetre scale as the region worker.
// An invalid or out-of-window position must not be clamped onto an unrelated building.
struct RegionalPoint { double north=0,east=0;bool valid=false; };
inline RegionalPoint RegionalXY(Patch p,double u,double v,int cx,int cy,double span,double half){
 if(!p.valid()||cx<0||cx>=Extent/8||cy<0||cy>=Extent/8||!std::isfinite(u)||!std::isfinite(v)||!std::isfinite(span)||span<=0||!std::isfinite(half)||half<=0)return {};
 double dx=(p.x+u)/8.-cx-.5;dx-=std::round(dx/(Extent/8.))*(Extent/8.);
 const double north=(cy+.5-(p.y+v)/8.)*span,east=dx*span;
 return {north,east,std::isfinite(north)&&std::isfinite(east)&&std::max(std::abs(north),std::abs(east))<half};
}
inline bool FacadeHeightAligned(bool datumMatches,double base,double top,double minGround,double maxGround,double height){
 if(!std::isfinite(base)||!std::isfinite(top)||!std::isfinite(minGround)||!std::isfinite(maxGround)||!std::isfinite(height)||top-base<=.5||height<=.5)return false;
 if(datumMatches)return std::abs(base-minGround)<=.3&&std::abs(base-maxGround)<=.3&&std::abs(top-((minGround+maxGround)*.5+height))<=.3;
 // Exact edge/id already matched by the image worker. Only relative height alignment
 // is allowed across datums; it is not a recovered absolute elevation.
 return maxGround-minGround<=.3&&std::abs((top-base)-height)<=.3;
}
inline bool Owns(double u,double v){return std::isfinite(u)&&std::isfinite(v)&&u>=0&&u<1&&v>=0&&v<1;}
struct UV{double u,v;bool valid()const{return std::isfinite(u)&&std::isfinite(v)&&u>=0&&u<=1&&v>=0&&v<=1;}};
inline UV ImageUV(Patch p,int grid,double u,double v){return grid==2?UV{u,v}:grid==1?UV{(p.x%8+u)/8.,(p.y%8+v)/8.}:UV{-1,-1};}
struct RoofRegistration{double east=0.,south=0.;bool applied=false;};
inline RoofRegistration CheckRoofRegistration(bool currentPhoto,double east,double south,double span,double shift,double edges){
 if(!currentPhoto||!std::isfinite(east)||!std::isfinite(south)||!std::isfinite(span)||
    !std::isfinite(shift)||!std::isfinite(edges)||span<40.||span>400.||std::abs(east)>.026||
    std::abs(south)>.026||shift<.72||shift>4.||edges<4.||edges>12.||edges!=std::floor(edges)||
    std::abs(std::hypot(east,south)*span-shift)>.045)return {};
 return {east,south,true};
}
inline UV RoofImageUV(Patch p,int grid,double u,double v,RoofRegistration a){
 return ImageUV(p,grid,u+(grid==2&&a.applied?a.east:0.),v+(grid==2&&a.applied?a.south:0.));
}
struct RGB{int r=0,g=0,b=0;bool valid=false;};
inline RGB NeutralWall(std::uint32_t seed){
    const int shade=int(seed%7u)*5,clay=int((seed>>5)%5u)-2;
    return {133+shade+clay*5,128+shade,121+shade-clay*4,true};
}
// Camera-local rebuilt geometry gets real contact shadows if frame time
// has margin. Hysteresis prevents enabling/disabling as frames bounce.
inline bool CompositeShadow(bool center,int solids,double frameMs,bool previous){
 return center&&solids>0&&std::isfinite(frameMs)&&frameMs>0.&&frameMs<=(previous?38.:25.);
}
inline double PhotoColorSupport(double hour){
 if(!std::isfinite(hour)||hour<6.||hour>=18.)return 0.;
 const double daylight=std::max(0.,std::sin((hour-6.)*.2617993877991494));
 return std::round(std::sqrt(daylight)*19.)*.01;
}
inline int FrameQuota(double frameMs){return !std::isfinite(frameMs)||frameMs>28.?1:frameMs>18.?2:4;}
inline int ShareEdgeBudget(int remaining,int edges){return remaining>0&&edges>0?std::max(1,remaining/edges):0;}
inline bool OpticalHeight(double height,bool confirmed,bool highPhoto){
    return highPhoto&&confirmed&&std::isfinite(height)&&height>=3.4&&height<=8.4;
}
enum class HeightSource { PhotoOnly, MappedPhoto, MappedOutline, RelativeLaser, SingleOutline };
inline bool BuildVisual(double height,HeightSource source,bool confirmed,bool highPhoto){
    if(!confirmed||!std::isfinite(height))return false;
    switch(source){
        case HeightSource::PhotoOnly:return OpticalHeight(height,true,highPhoto);
        case HeightSource::MappedPhoto:return height>=3.4&&height<=8.4;
        case HeightSource::MappedOutline:return height>=3.4&&height<=9.8;
        case HeightSource::RelativeLaser:return height>=2.4&&height<=65.;
        case HeightSource::SingleOutline:return height>=2.5&&height<=26.;
    }
    return false;
}
inline int ViewBits(double mask){
    if(!std::isfinite(mask)||mask<1.||mask>255.||mask!=std::floor(mask))return 0;
    unsigned bits=static_cast<unsigned>(mask);int count=0;
    while(bits){count+=int(bits&1u);bits>>=1u;}
    return count;
}
inline bool RelativeRPCHouse(double height,double relief,double roofCells,double groundCells,double step){
    return std::isfinite(height)&&std::isfinite(relief)&&relief>=3.&&relief<=85.&&std::abs(height-relief)<=.003&&
        std::isfinite(roofCells)&&roofCells>=8.&&roofCells<=3100.&&roofCells==std::floor(roofCells)&&
        std::isfinite(groundCells)&&groundCells>=12.&&groundCells<=3100.&&groundCells==std::floor(groundCells)&&
        std::isfinite(step)&&step>=.49&&step<=1.25;
}
inline bool RegisteredSingle(bool sameDatum,double anchor,double lo,double hi,double mask,double count){
    if(!std::isfinite(anchor)||!std::isfinite(lo)||!std::isfinite(hi)||lo>hi||
       anchor< -500.||anchor>9000.||mask!=1.||count!=1.)return false;
    // The single image used its separately registered ellipsoid anchor for
    // projection. Orthometric terrain anchors rendering only; compare local
    // relief, never absolute numbers in different reference systems.
    return sameDatum?(std::abs(lo-anchor)<=1.5&&std::abs(hi-anchor)<=1.5):hi-lo<=1.5;
}
inline bool RPCPhotoCoverage(double coverage,bool partial,double stretch,bool mask){
    if(!std::isfinite(coverage)||coverage>1.)return false;
    if(!partial)return coverage>=.48;
    return coverage>=.28&&std::isfinite(stretch)&&stretch>=1.&&stretch<=7.5&&mask;
}
template<class C> inline RGB Hex(const C* s,int length){if(!s||length!=7||s[0]!='#')return {};int v[6];for(int i=0;i<6;++i){auto c=s[i+1];v[i]=c>='0'&&c<='9'?int(c-'0'):c>='a'&&c<='f'?int(c-'a')+10:c>='A'&&c<='F'?int(c-'A')+10:-1;if(v[i]<0)return {};}return {16*v[0]+v[1],16*v[2]+v[3],16*v[4]+v[5],true};}
// High-quality roof texture only if every vertex is inside the same image.
// Do not smear edge pixels onto buildings that cross an unavailable image boundary.
}
