#pragma once
#include <cmath>
#include <algorithm>
namespace NRWaterMotion {
struct Sample {double seconds,meters;};
// Observations in one vertical datum, UTC epoch seconds. No extrapolation or invented tide.
inline bool Tide(const Sample* s,int n,double now,double& z){
 if(!s||n<2||n>4096||!std::isfinite(now))return false;
 for(int i=0;i<n;++i){if(!std::isfinite(s[i].seconds)||!std::isfinite(s[i].meters)||std::abs(s[i].meters)>20||(i&&s[i].seconds<=s[i-1].seconds))return false;}
 if(now<s[0].seconds||now>s[n-1].seconds)return false;
 for(int i=1;i<n;++i)if(now<=s[i].seconds){double d=s[i].seconds-s[i-1].seconds;if(d>10800)return false;z=s[i-1].meters+(s[i].meters-s[i-1].meters)*(now-s[i-1].seconds)/d;return true;}return false;
}
struct Wave {double height=0,vertical=0;};
// Gameplay wave approximation, not measured sea state. Metres and seconds.
inline Wave At(double x,double y,double t,double amplitude){
 if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(t)||!std::isfinite(amplitude))return {};
 amplitude=std::clamp(amplitude,0.,.35);double p=.72*x+.34*y-1.9*t,q=-.28*x+.91*y-2.4*t;
 return {amplitude*(.7*std::sin(p)+.3*std::sin(q)),amplitude*(-1.33*std::cos(p)-.72*std::cos(q))};
}
inline bool BedCell(double a,double b,double c,double d,bool ocean,bool sameDatum){return ocean&&sameDatum&&std::isfinite(a)&&std::isfinite(b)&&std::isfinite(c)&&std::isfinite(d)&&std::max({a,b,c,d})<-1.&&std::min({a,b,c,d})>=-12000.;}
}
