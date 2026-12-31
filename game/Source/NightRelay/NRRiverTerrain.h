#pragma once
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>
namespace NRRiver {
struct Section {
 double y0,y1,l0,r0,l1,r1;
 double left(double y)const{return l0+(l1-l0)*std::clamp((y-y0)/(y1-y0),0.,1.);}
 double right(double y)const{return r0+(r1-r0)*std::clamp((y-y0)/(y1-y0),0.,1.);}
 bool valid()const{return y1>y0&&y0>=0&&y1<=1&&l0>=0&&l1>=0&&r0<=1&&r1<=1&&r0>=l0&&r1>=l1;}
};
inline double surface(double center,double left,double right,double widthCm) {
 // A bounded visual estimate, never persisted as elevation or used for navigation.
 const double lowerBank=std::min(left,right);
 const double preferred=std::min(center,lowerBank-std::clamp(widthCm*.035,30.,145.));
 // Keep the estimated grade close to the reach's center when both banks
 // and the center were sampled on different DEM grades. Never float above
 // the lower bank. This is not a gauge reading.
 return std::min(lowerBank-15.,std::max(preferred,center-435.));
}
inline double smooth01(double t) {
 const double c=std::clamp(t,0.,1.);
 return c*c*(3.-2.*c);
}
#include "NRReachSurface.h"
// Shared urban river-bridge datum guard: prevents DSM building-roof spikes on one bank
// from twisting a flat city river bridge into an 8m ramp, while leaving real mountain gorges intact.
inline void flatBankDatum(double waterZ,double spanLenCm,double& zA,double& zB,bool& outClamped){
 outClamped=false;
 const double lo=std::min(zA,zB),hi=std::max(zA,zB);
 if(hi-waterZ>420.&&lo-waterZ<380.){
  const double cap=lo+std::max(115.,spanLenCm*0.025);
  if(zA>cap){zA=cap;outClamped=true;}
  if(zB>cap){zB=cap;outClamped=true;}
 }
}
// Tightened outer-bank fade so carved riverbeds sit cleanly behind the
// near-vertical concrete embankment walls without mossy wedges jutting into water.
template<class Mask>
inline double bankFactor(double u,double v,double lo,double hi,double span,Mask&& wet) {
 const double widthCm=std::max(1.,(hi-lo)*span);
 const double eps=std::max(1.e-6,22./std::max(1.,span));
 const bool leftOpen=(lo-eps>0.)&&wet(lo-eps,v);
 const bool rightOpen=(hi+eps<1.)&&wet(hi+eps,v);
 // Crisp near-vertical bank drop tucked cleanly behind the concrete seawall face.
 const double fadeWidth=std::clamp(widthCm*.03,18.,38.);
 double dLeft=leftOpen?fadeWidth:std::max(0.,(u-lo)*span);
 double dRight=rightOpen?fadeWidth:std::max(0.,(hi-u)*span);
 const double dNorth=wet(u,std::min(1.-1.e-6,v+eps))?fadeWidth:0.;
 const double dSouth=wet(u,std::max(1.e-6,v-eps))?fadeWidth:0.;
 double edge=std::min(dLeft,dRight);
 if(dNorth==0.||dSouth==0.)edge=std::min(edge,fadeWidth*.35);
 return smooth01(edge/fadeWidth);
}
inline double cutWithFactor(double base,double water,double widthCm,double factor) {
 if(factor<=0.)return base;
 const double target=water-std::clamp(widthCm*.075,65.,175.);
 const double cutLimit=std::clamp(260.+widthCm*.22,300.,860.);
 return base+std::clamp(target-base,-cutLimit,0.)*factor;
}
inline double bed(double base,double water,double widthCm,double fraction) {
 if(fraction<=0||fraction>=1)return base;
 const double blend=smooth01(std::min(fraction,1.-fraction)*5.5);
 return cutWithFactor(base,water,widthCm,blend);
}
struct Profile {double width=0,fraction=0,level=0;};
template<class Mask,class DEM>
Profile localProfile(double u,double v,double lo,double hi,double span,Mask&& wet,DEM&& h){
 double ux=1.,uy=0.,neg=(u-lo)*span,pos=(hi-u)*span;
 const auto isWet=[&](double x,double y){return x>=0&&x<=1&&y>=0&&y<=1&&wet(x,y);};
 for(const auto d:{std::pair<double,double>{0.,1.},{.7071067811865476,.7071067811865476},{.7071067811865476,-.7071067811865476}}){
  const double limit=std::min(6000.,neg+pos);
  if(limit<250.)break;
  auto march=[&](double sign,double cap){
   double last=0.;
   for(double dist=std::min(200.,cap);dist<=cap+1.e-7;dist=std::min(dist+400.,cap)){
    const double du=sign*d.first/span,dv=sign*d.second/span;
    const double x=u+du*dist,y=v+dv*dist;
    if(x<=0||x>=1||y<=0||y>=1)return cap+1.;
    if(!isWet(x,y)){
     double a=last,b=dist;
     for(int k=0;k<3;++k){const double mid=(a+b)*.5;if(isWet(u+du*mid,v+dv*mid))a=mid;else b=mid;}
     return (a+b)*.5;
    }
    if(dist>=cap)break;
    last=dist;
   }
   return cap+1.;
  };
  const double a=march(-1.,limit);if(a>=limit)continue;
  const double b=march(1.,limit-a);
  if(a+b+30.<neg+pos&&a+b>=50.){neg=a;pos=b;ux=d.first;uy=d.second;}
 }
 const double width=std::max(1.,neg+pos);
 const double Left=h(u-ux*neg/span,v-uy*neg/span),Right=h(u+ux*pos/span,v+uy*pos/span);
 const double Mid=(pos-neg)*.5,Center=h(u+ux*Mid/span,v+uy*Mid/span);
 return {width,neg/width,surface(Center,Left,Right,width)};
}
}
