#pragma once
#include <algorithm>
#include <cmath>
namespace NRLineMath {
inline bool Usable(double d){return std::isfinite(d)&&d>300&&d<=9000;}
inline bool Tethered(double d,double length){
    return std::isfinite(d)&&std::isfinite(length)&&length>=175.&&length<=9000.&&d>145.&&d<length+730.;
}
inline double Length(double length,double distance,bool wind,double dt){
    return std::max(175.,std::min(length,distance+145.)-std::clamp(dt,0.,.08)*(wind?1080.:74.));
}
inline double InwardSpeed(double distance,double length,double radialSpeed,double dt){
    if(distance<length-1.)return 0.;
    const double pull=std::min(960.,std::max(0.,distance-length)*11.);
    return std::clamp(radialSpeed+pull,0.,std::max(radialSpeed,0.)+std::clamp(dt,0.,.08)*2810.);
}
}
