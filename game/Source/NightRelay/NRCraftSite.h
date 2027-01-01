#pragma once
#include <cmath>
#include <cstddef>
namespace NRCraftSite {
struct Point{double x,y;};
inline bool Contains(const Point* p,std::size_t n,Point q){if(!p||n<3||n>4096||!std::isfinite(q.x)||!std::isfinite(q.y))return false;bool inside=false;for(std::size_t i=0,j=n-1;i<n;j=i++){auto a=p[i],b=p[j];if(!std::isfinite(a.x)||!std::isfinite(a.y)||!std::isfinite(b.x)||!std::isfinite(b.y))return false;if((a.y>q.y)!=(b.y>q.y)&&q.x<(b.x-a.x)*(q.y-a.y)/(b.y-a.y)+a.x)inside=!inside;}return inside;}
}
