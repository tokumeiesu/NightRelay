#pragma once
#include <cmath>
#include <initializer_list>
namespace NRRoadAdmission {
struct Vec { double x,y; };
inline double dot(Vec a,Vec b){return a.x*b.x+a.y*b.y;}
inline Vec sub(Vec a,Vec b){return {a.x-b.x,a.y-b.y};}
inline Vec add(Vec a,Vec b){return {a.x+b.x,a.y+b.y};}
inline Vec scale(Vec a,double v){return {a.x*v,a.y*v};}
inline bool inCorridor(Vec p,Vec heading,Vec a,Vec b,double halfWidth,double front=192.,double side=87.){
 const Vec axis=sub(b,a);const double l=std::hypot(axis.x,axis.y),h=std::hypot(heading.x,heading.y);
 if(!std::isfinite(l)||!std::isfinite(h)||l<70||h<.1||!std::isfinite(halfWidth)||halfWidth<100)return false;
 const Vec u=scale(axis,1./l),v={-u.y,u.x},f=scale(heading,1./h),g={-f.y,f.x};
 if(std::abs(dot(f,u))<.84)return false;
 for(double dx:{-front,front})for(double dy:{-side,side}){
  const Vec c=sub(add(add(p,scale(f,dx)),scale(g,dy)),a);
  const double s=dot(c,u),t=dot(c,v);
  if(!std::isfinite(s)||!std::isfinite(t)||s< -25.||s>l+25.||std::abs(t)>halfWidth-14.)return false;
 }
 return true;
}
}

