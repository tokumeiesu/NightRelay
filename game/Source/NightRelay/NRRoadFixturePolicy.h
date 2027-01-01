#pragma once
#include <algorithm>
#include <cmath>
namespace NRRoadFixture {
enum class Kind {Signal,Sign,Guardrail,Curb,Threshold,Tactile,Toll,GuideEntry,GuideReturn,GuideBoard,Railway,TramFlush,Mono,LevelCrossing,ParkingAisle,ParkingRow,StreetContext,Invalid};
enum class Sign {Generic,Stop,Yield,StopJP,StopUS,NoEntry,SpeedRound,SpeedUS,StopJPB,SlowJPA,SlowJPB,StopLineSignJP};
constexpr int FileMaxRows=768, MaxPointCount=32, NearbyRows=88, MaxSpans=12, MaxParts=920;
constexpr double ViewMetres=150., RebuildMetres=35.;
inline bool PointFeature(Kind k){return k==Kind::Signal||k==Kind::Sign||k==Kind::Toll||k==Kind::GuideBoard||k==Kind::LevelCrossing;}
inline bool ValidShape(Kind k,int n){return k==Kind::StreetContext?(n>=2&&n<=128):k!=Kind::Invalid&&(PointFeature(k)?n==1:n>=2&&n<=MaxPointCount);}
inline bool GoodBearing(double a){return std::isfinite(a)&&a>=0.&&a<360.;}
inline Sign VisibleSign(Sign verified,bool direction){return direction?verified:Sign::Generic;}
inline bool Grade(double rise,double length,double normalA,double normalB){
    return std::isfinite(rise)&&std::isfinite(length)&&std::isfinite(normalA)&&std::isfinite(normalB)&&
        length>=.18&&normalA>=.73&&normalB>=.73&&std::abs(rise)<=std::min(1.65,.18+.50*length);
}
inline int Quota(double ms){return !std::isfinite(ms)||ms>36.?1:ms>20.?2:4;}
struct XY{double x,y;};
inline XY Facing(double clockwiseDegrees){
    const double a=clockwiseDegrees*.017453292519943295;
    return {std::cos(a),std::sin(a)};
}
struct Body{double width,height,clearance;};
inline Body Profile(Kind k){
    switch(k){
        case Kind::Guardrail:return {.14,.25,.44};
        case Kind::Curb:return {.18,.13,.008};
        case Kind::Tactile:return {.30,.012,.002};
        case Kind::Threshold:return {.37,.055,.009};case Kind::GuideEntry:case Kind::GuideReturn:return {.11,.012,.12};
        default:return {};
    }
}
inline double KerbHeight(double h,bool lowered,double t){return lowered?std::max(.015,h*std::min({1.,t*4.,(1.-t)*4.})):h;}
// New explicit profiles model a seam, not the former tall tapered block.
// The data can carry a measured low height; a missing value stays a style default.
inline double ExplicitCurbHeight(bool flush,double h){return flush?0.:(std::isfinite(h)&&h>=.005&&h<=.04?h:.025);}
// Choose the nearest pitch, never split one valid 30-40 cm tile into two undersized modules.
inline int TactileModuleCount(double lengthCm){return std::isfinite(lengthCm)?std::clamp(int(std::floor(std::clamp(lengthCm,0.,65000.)/31.+.5)),1,1600):1;}
inline bool HoldPreviousTile(int dx,int dy){return std::abs(dx)<=1&&std::abs(dy)<=1;}
struct Clip{double a=0.,b=1.;bool valid=false;};
// Clip before subdividing a long source segment; do not fill gaps or extend it.
inline Clip Around(XY a,XY b,double radius=ViewMetres){
    Clip c;
    if(!std::isfinite(a.x)||!std::isfinite(a.y)||!std::isfinite(b.x)||!std::isfinite(b.y)||
        !std::isfinite(radius)||radius<=0.)return c;
    const double d[2]={b.x-a.x,b.y-a.y},origin[2]={a.x,a.y};
    if(std::hypot(d[0],d[1])<.18)return c;
    for(int i=0;i<2;++i){
        if(std::abs(d[i])<1e-9){if(std::abs(origin[i])>radius)return c;continue;}
        double p=(-radius-origin[i])/d[i],q=(radius-origin[i])/d[i];
        if(p>q)std::swap(p,q);
        c.a=std::max(c.a,p);c.b=std::min(c.b,q);
    }
    c.valid=c.b>c.a&&std::hypot(d[0],d[1])*(c.b-c.a)>=.18;
    return c;
}
}
