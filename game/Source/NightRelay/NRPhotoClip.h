#pragma once
#include <array>
#include <vector>
#include <utility>
#include <cmath>
namespace NRPhotoClip {
struct P { double x,y; }; // east, south; same projected plane as XYZ imagery
inline std::vector<P> Clip(std::vector<P> in,double left,double top,double right,double bottom){
 for(int edge=0;edge<4;++edge){std::vector<P> out;if(in.empty())return out;
  auto value=[&](P p){return edge==0?p.x-left:edge==1?right-p.x:edge==2?p.y-top:bottom-p.y;};
  auto prev=in.back();double a=value(prev);for(P cur:in){double b=value(cur);if((a>=0)!=(b>=0)){double t=a/(a-b);out.push_back({prev.x+(cur.x-prev.x)*t,prev.y+(cur.y-prev.y)*t});}if(b>=0)out.push_back(cur);prev=cur;a=b;}in=std::move(out);
 }return in;
}
inline P UV(P p,double left,double top,double span){return {(p.x-left)/span,(p.y-top)/span};}
inline double Area(P a,P b,P c){return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);}
}
