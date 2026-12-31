#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
namespace NRTunnel {
struct Rect{
 double x=0,y=0,dx=1,dy=0,length=0,half=0;
 bool good()const{return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(dx)&&std::isfinite(dy)&&
    std::abs(std::hypot(dx,dy)-1.)<.001&&length>=120&&length<=1320&&half>=140&&half<=1530;}
};
struct Vertex{
 double x=0,y=0,z=0,u=0,v=0;
 Vertex lerp(const Vertex& q,double t)const{return {x+(q.x-x)*t,y+(q.y-y)*t,z+(q.z-z)*t,u+(q.u-u)*t,v+(q.v-v)*t};}
};
using Poly=std::vector<Vertex>;
inline double edge(const Vertex& p,const Rect& r,int i){
 const double x=p.x-r.x,y=p.y-r.y,f=x*r.dx+y*r.dy,s=-x*r.dy+y*r.dx;
 return i==0?f:i==1?r.length-f:i==2?r.half+s:r.half-s;
}
inline bool overlap(const Poly& p,const Rect& r){
 for(int i=0;i<4;++i)if(std::none_of(p.begin(),p.end(),[&](auto q){return edge(q,r,i)>.003;}))return false;
 return true;
}
inline Poly polygonHalf(const Poly& p,const Rect& r,int i,bool keepInside){
 Poly out;const double sign=keepInside?1.:-1.;
 if(p.size()<3)return out;
 for(std::size_t j=0;j<p.size();++j){
  const auto& a=p[j];const auto& b=p[(j+1)%p.size()];const double x=sign*edge(a,r,i),y=sign*edge(b,r,i);
  if(x>=0.)out.push_back(a);
  if((x>0.&&y<0.)||(x<0.&&y>0.))out.push_back(a.lerp(b,x/(x-y)));
 }
 return out;
}
inline std::vector<Poly> subtract(Poly p,const Rect& r){
 if(!r.good()||!overlap(p,r))return {p};
 std::vector<Poly> out;
 for(int i=0;i<4&&p.size()>=3;++i){
  auto o=polygonHalf(p,r,i,false);if(o.size()>=3)out.push_back(std::move(o));
  p=polygonHalf(p,r,i,true);
 }
 return out;
}
inline double area(const Poly& p){
 double s=0.;for(std::size_t j=0;j<p.size();++j){const auto& a=p[j];const auto& b=p[(j+1)%p.size()];s+=a.x*b.y-b.x*a.y;}return .5*std::abs(s);
}
}

