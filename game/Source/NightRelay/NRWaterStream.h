#pragma once
#include "NRDriveStream.h"
namespace NRWaterStream {
struct Rank { int tier; double metric; int section; };
inline Rank rank(double px,double py,double vx,double vy,double cx,double cy,double half,int section) {
    const double x=std::max(0.,std::abs(px-cx)-half),y=std::max(0.,std::abs(py-cy)-half);
    const double dist=x*x+y*y;
    // Current tile and its immediate visible shore are independent of velocity.
    if (dist==0.) return {0,std::hypot(px-cx,py-cy),section};
    const double eta=NRDriveStream::Arrival(px,py,vx,vy,cx,cy,half);
    if (std::isfinite(eta) && eta<=3.) return {1,eta,section};
    if (dist<=14000.*14000.) return {2,dist,section};
    if (std::isfinite(eta)) return {3,eta,section};
    return {4,dist,section};
}
inline bool first(Rank a,Rank b) {
    if(a.tier!=b.tier) return a.tier<b.tier;
    if(a.metric!=b.metric) return a.metric<b.metric;
    return a.section<b.section;
}
}
