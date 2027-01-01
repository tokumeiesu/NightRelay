#pragma once
#include <cmath>
#include <limits>
namespace NRPrefetch {
struct Step { int dx=0,dy=0; double seconds=0; bool Valid() const {return dx!=0||dy!=0;} };
// Only prefetch a cardinal neighbor, choosing the first boundary crossed. Coordinates are tile fractions; velocity is tiles/second.
inline Step Predict(double x,double y,double vx,double vy,double horizon=25.) {
    if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(vx)||!std::isfinite(vy)||!std::isfinite(horizon)||x<0||x>=1||y<0||y>=1||horizon<=0)return {};
    const double tx=vx>0?(1-x)/vx:vx<0?-x/vx:std::numeric_limits<double>::infinity();
    const double ty=vy>0?(1-y)/vy:vy<0?-y/vy:std::numeric_limits<double>::infinity();
    if(tx<=ty&&tx<=horizon)return {vx>0?1:-1,0,tx};
    if(ty<=horizon)return {0,vy>0?1:-1,ty};
    return {};
}
}
