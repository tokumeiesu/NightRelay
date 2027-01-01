#pragma once
#include <algorithm>
#include <cmath>
#include <limits>

namespace NRDriveStream {
inline constexpr double HorizonSeconds=10.;
inline constexpr double MinSpeedCmS=800.;
inline constexpr double MaxLookAheadCm=120000.;
inline constexpr double NoArrival=std::numeric_limits<double>::infinity();
inline bool Active(double vx,double vy) {
    return std::isfinite(vx)&&std::isfinite(vy)&&std::hypot(vx,vy)>=MinSpeedCmS;
}
inline double Distance(double vx,double vy) {
    return Active(vx,vy)?std::min(MaxLookAheadCm,std::hypot(vx,vy)*HorizonSeconds):0.;
}
// Intersect the driver's horizontal velocity ray with a tile's rectangle.
// A surface/mesh LOD never changes whether the collision tile is due.
inline double Arrival(double px,double py,double vx,double vy,double cx,double cy,double half) {
    if(!Active(vx,vy)||!std::isfinite(px)||!std::isfinite(py)||!std::isfinite(cx)||!std::isfinite(cy)||!std::isfinite(half)||half<=0.)return NoArrival;
    double first=0.,last=Distance(vx,vy)/std::hypot(vx,vy);
    const auto axis=[&](double position,double velocity,double centre){
        const double lo=centre-half,hi=centre+half;
        if(std::abs(velocity)<.000001)return position>=lo&&position<=hi;
        const double a=(lo-position)/velocity,b=(hi-position)/velocity;
        first=std::max(first,std::min(a,b));last=std::min(last,std::max(a,b));return first<=last;
    };
    return axis(px,vx,cx)&&axis(py,vy,cy)?first:NoArrival;
}
inline bool Prefer(double a,double b,double da,double db) {
    if(a==b)return da<db;
    return a<b;
}
}
