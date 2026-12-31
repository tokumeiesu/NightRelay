#pragma once
#include <algorithm>
#include <cmath>

namespace NRRoadQA {
struct XY { double x,y; };
inline XY Sub(XY a,XY b){return {a.x-b.x,a.y-b.y};}
inline double Dot(XY a,XY b){return a.x*b.x+a.y*b.y;}
inline double Cross(XY a,XY b){return a.x*b.y-a.y*b.x;}
inline bool Good(XY a){return std::isfinite(a.x)&&std::isfinite(a.y);}
enum class GateResult { None, Forward };
inline GateResult FinishCrossing(XY old,XY now,XY finalStart,XY finalEnd,
    bool onFinal,bool normalPhysics,double routeProgress,double routeLength,double maxStep=1800.,double halfWidth=250.){
 if(!onFinal||!normalPhysics||!Good(old)||!Good(now)||!Good(finalStart)||!Good(finalEnd)||
    !std::isfinite(routeProgress)||!std::isfinite(routeLength)||routeLength<=0.||routeProgress<routeLength*.90||
    !std::isfinite(maxStep)||!std::isfinite(halfWidth)||maxStep<=0.||halfWidth<=0.)return GateResult::None;
 const XY d=Sub(finalEnd,finalStart),mv=Sub(now,old);
 const double length=std::hypot(d.x,d.y),step=std::hypot(mv.x,mv.y);
 if(length<10.||step<=1.e-6||step>=maxStep)return GateResult::None;
 const XY direction={d.x/length,d.y/length},a=Sub(old,finalEnd),b=Sub(now,finalEnd);
 const double from=Dot(a,direction),to=Dot(b,direction),forward=to-from;
 if(from>=0.||to<0.||forward/step<.60)return GateResult::None;
 const double lateral=Cross(direction,a)+(Cross(direction,b)-Cross(direction,a))*(-from/forward);
 return std::abs(lateral)<=halfWidth?GateResult::Forward:GateResult::None;
}
inline bool PermitDeckFit(int roadWheels,int deckWheels,bool alreadyTilted,bool blocking,bool penetration,
    bool deckFace,double hitZ,double pitch,double roll){
 if(roadWheels!=4||deckWheels<2||!std::isfinite(pitch)||!std::isfinite(roll)||std::abs(pitch)>16.||std::abs(roll)>16.)return false;
 const double tilt=std::max(std::abs(pitch),std::abs(roll));
 return alreadyTilted?(tilt>=.9):(!penetration&&blocking&&deckFace&&std::isfinite(hitZ)&&hitZ>=.90&&tilt>=2.);
}
inline bool ContinueMeasuredBank(double prevPitch,double prevRoll,double pitch,double roll){
 if(!std::isfinite(prevPitch)||!std::isfinite(prevRoll)||!std::isfinite(pitch)||!std::isfinite(roll))return false;
 return std::max(std::abs(prevPitch),std::abs(prevRoll))>=14.&&std::max(std::abs(pitch),std::abs(roll))<=23.&&
        std::hypot(prevPitch-pitch,prevRoll-roll)<=4.;
}
inline bool PermitTerrainFit(bool alreadyTilted,bool blocking,bool penetration,bool sameFourWheelCollider,bool groundTagged,
    double hitZ,double pitch,double roll){
 if(!sameFourWheelCollider||!groundTagged||!std::isfinite(pitch)||!std::isfinite(roll)||
    std::abs(pitch)>18.1||std::abs(roll)>18.1)return false;
 return alreadyTilted||(!penetration&&blocking&&std::isfinite(hitZ)&&hitZ>=.70&&
    std::max(std::abs(pitch),std::abs(roll))>=1.);
}
}

