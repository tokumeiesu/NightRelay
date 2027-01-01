#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace NRDriveRoute {
struct XY {double x,y;};
inline XY add(XY a,XY b){return {a.x+b.x,a.y+b.y};}
inline XY sub(XY a,XY b){return {a.x-b.x,a.y-b.y};}
inline XY mul(XY a,double s){return {a.x*s,a.y*s};}
inline double dot(XY a,XY b){return a.x*b.x+a.y*b.y;}
inline double norm(XY a){return std::hypot(a.x,a.y);}
inline XY unit(XY a){const double n=norm(a);return n>1.e-9?mul(a,1./n):XY{0.,0.};}
struct State {std::size_t edge=0;double progress=0.;};
struct Command {double turn=0.,throttle=-1.,progress=0.,lateral=0.,desiredMetresSec=0.;bool finished=false;};
struct Route {
 std::vector<XY> p;
 std::vector<double> length,curve;
 bool init(const std::vector<XY>& in){
  p.clear();length.clear();curve.clear();
  if(in.size()<2||in.size()>4096)return false;
  double s=0.;
  for(const auto q:in){
   if(!std::isfinite(q.x)||!std::isfinite(q.y)||std::abs(q.x)>20000.||std::abs(q.y)>20000.)return false;
   if(!p.empty()){
    const double d=norm(sub(q,p.back()));if(d<.10||d>500.)return false;
    s+=d;
   }
   p.push_back(q);length.push_back(s);
  }
  curve.assign(p.size(),0.);
  for(std::size_t i=1;i+1<p.size();++i){
   const XY a=sub(p[i],p[i-1]), b=sub(p[i+1],p[i]);
   const double na=norm(a),nb=norm(b);
   const double turn=std::acos(std::clamp(dot(a,b)/(na*nb),-1.,1.));
   // The polyline is a mapped centre line, not a drivable spline. Pick a conservative combined corner radius.
   curve[i]=turn/std::clamp(std::min(na,nb),3.,32.);
  }
  return true;
 }
 XY at(double s)const{
  const auto i=std::upper_bound(length.begin(),length.end(),s);
  if(i==length.end())return p.back();
  if(i==length.begin())return p.front();
  const std::size_t b=i-length.begin(),a=b-1;
  return add(p[a],mul(sub(p[b],p[a]),(s-length[a])/(length[b]-length[a])));
 }
 Command tick(State& state,XY pos,double yaw,double speed,double cap)const{
  if(p.size()<2||curve.size()!=p.size()||!std::isfinite(yaw)||!std::isfinite(speed)||!std::isfinite(cap))return {};
  speed=std::max(0.,speed);cap=std::max(0.,cap);
  double best=1.e90,lateral=1.e90,bestProgress=state.progress;auto bestEdge=state.edge;
  const std::size_t first=state.edge>0?state.edge-1:0;
  // Bound forward reassociation by distance so nearby branches cannot teleport route progress.
  for(auto i=first;i+1<p.size()&&length[i]<=state.progress+std::max(12.,speed*.65);++i){
   const XY d=sub(p[i+1],p[i]);
   const double t=std::clamp(dot(sub(pos,p[i]),d)/dot(d,d),0.,1.);
   const double s=length[i]+t*(length[i+1]-length[i]);
   if(s+3.<state.progress)continue;
   const double err=norm(sub(pos,add(p[i],mul(d,t))));
   if(err<best){best=err;lateral=err;bestProgress=s;bestEdge=i;}
  }
  state.edge=bestEdge;state.progress=std::max(state.progress,bestProgress);
  const double left=length.back()-state.progress;
  const XY endDir=unit(sub(p.back(),p[p.size()-2]));
  const bool finish=left<2.5&&lateral<3.&&dot(sub(pos,p.back()),endDir)>-2.5;
  // GTA-like arcade target limiting stays within the existing chassis acceleration/turn caps.
  // Slow before bends rather than only reacting to a large heading error on the bend.
  double desired=std::min(cap,std::sqrt(6.5*std::max(left,0.)));
  for(auto i=state.edge+1;i+1<p.size()&&length[i]-state.progress<580.;++i){
   if(curve[i]<.00001)continue;
   const double allowed=std::sqrt(4.2/curve[i]);
   const double metres=std::max(0.,length[i]-state.progress-3.);
   desired=std::min(desired,std::sqrt(allowed*allowed+8.*metres));
  }
  const double ahead=std::clamp(4.+speed*.28,4.,18.);
  const XY aim=sub(at(std::min(state.progress+ahead,length.back())),pos);
  const double alpha=std::remainder(std::atan2(aim.y,aim.x)-yaw,6.283185307179586);
  const double curv=2.*std::sin(alpha)/std::max(2.,norm(aim));
  const double turn=std::clamp(std::atan(2.49*curv)*(1.+speed*.052)/.54,-1.,1.);
  const double error=desired-speed;
  const double power=error>1.?1.:error<-.35?std::max(-1.,error*.22):std::clamp(.22+speed*.004+error*.48,0.,1.);
  return {turn,finish?-1.:power,state.progress,lateral,desired,finish};
 }
};
}

