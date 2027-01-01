#pragma once
#include <cmath>
namespace NRTriangleSample {
struct Point{double x,y,z;};
inline bool Verify(Point a,Point b,Point c,Point q,double expected){
 double ux=b.x-a.x,uy=b.y-a.y,vx=c.x-a.x,vy=c.y-a.y,wx=q.x-a.x,wy=q.y-a.y,d=ux*vy-uy*vx;
 if(!std::isfinite(d)||std::abs(d)<1e-8)return false;double s=(wx*vy-wy*vx)/d,t=(ux*wy-uy*wx)/d,z=a.z+s*(b.z-a.z)+t*(c.z-a.z);
 return s>=-.001&&t>=-.001&&s+t<=1.001&&std::abs(z-expected)<=.025&&std::abs(z-q.z)<=.025;
}
}
