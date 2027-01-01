#pragma once
#include <algorithm>
#include <cmath>
#include "NRPathMath.h"
namespace NRTrafficMath {
inline double StopSpeed(double gap,double maxSpeed){if(!std::isfinite(gap)||!std::isfinite(maxSpeed))return 0;return std::min(std::max(0.,maxSpeed),std::sqrt(6.*std::max(0.,gap)));}
inline double Advance(double& speed,double gap,double limit,double dt){if(!std::isfinite(dt)||dt<=0||dt>.25||!std::isfinite(speed)||!std::isfinite(gap)){speed=0;return 0;}speed=std::max(0.,std::min(StopSpeed(gap,limit),speed+2.*dt));return std::min(std::max(0.,gap),speed*dt);}
// Local traffic only follows the directed lane the worker provided. A last
// five-metre reserve keeps it out of unverified connector/intersection space.
constexpr double LeadIn=5., EndReserve=5., SpawnMinAhead=13.;
inline double DriveEnd(double metres){return std::max(0.,metres-EndReserve);}
inline double SpawnAlong(double projected,double metres,double shift){
    if(!std::isfinite(metres)||!std::isfinite(projected)||!std::isfinite(shift)||metres<30.)return -1.;
    return std::clamp(projected+shift,LeadIn,metres-SpawnMinAhead);
}
inline bool SpawnRange(double range){return std::isfinite(range)&&range>=15.&&range<=85.;}
inline bool Recycle(double remaining,double speed,double stopped){
    return (remaining<=.15&&speed<.2)||stopped>12.;
}
// A ground contact inside a vehicle-body visibility sweep is not an obstacle.
constexpr double ObstacleLiftCm=45., ObstacleRadiusCm=65., SpawnRideHeightCm=90.;
inline bool GroundStep(double normal,double rise,double horizontal){
    return std::isfinite(normal)&&std::isfinite(rise)&&std::isfinite(horizontal)&&normal>=.79&&
        std::abs(rise)<=std::max(28.,horizontal*.60);
}
struct LaneSample {NRPathMath::Point Position{}, Direction{};int Segment=0;};
inline bool At(const NRPathMath::Point* points,int count,double along,LaneSample& out){
    if(!points||count<2||!std::isfinite(along)||along<0.)return false;
    bool found=false;
    for(int i=1;i<count;++i){
        const auto a=points[i-1],b=points[i];const double len=NRPathMath::Distance(a,b);
        if(!std::isfinite(len))return false;
        if(len<1e-6)continue;
        const NRPathMath::Point d{(b.X-a.X)/len,(b.Y-a.Y)/len};
        const double t=std::min(len,along);
        out={{a.X+d.X*t,a.Y+d.Y*t},d,i};
        found=true;
        if(along<len)return true;
        along-=len;
    }
    return found&&along<1e-5;
}
struct Spawn {double Along=-1., Range=1e9, End=0.;};
inline Spawn PickSpawn(const NRPathMath::Point* points,int count,NRPathMath::Point player){
    Spawn out;
    if(!points||count<2||!std::isfinite(player.X)||!std::isfinite(player.Y))return out;
    const auto near=NRPathMath::Project(points,count,player);
    if(near.Error>85.||near.Total<30.||near.Total>2250.)return out;
    out.End=DriveEnd(near.Total);
    LaneSample at;
    for(double shift:{0.,-21.,21.,-42.,42.}){
        const double s=SpawnAlong(near.Along,near.Total,shift);
        if(s<0.||!At(points,count,s,at))continue;
        const double range=NRPathMath::Distance(at.Position,player);
        if(SpawnRange(range)&&range<out.Range){out.Along=s;out.Range=range;}
    }
    return out;
}
}
