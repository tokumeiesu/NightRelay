#pragma once
#include <algorithm>
#include <cmath>
namespace NRHUDMath {
struct P {double x=0,y=0;};
inline bool Clip(P& a,P& b,double half){if(!(half>0)||!std::isfinite(half)||!std::isfinite(a.x)||!std::isfinite(a.y)||!std::isfinite(b.x)||!std::isfinite(b.y))return false;double t0=0,t1=1,dx=b.x-a.x,dy=b.y-a.y;auto edge=[&](double p,double q){if(std::abs(p)<1e-12)return q>=0;double t=q/p;if(p<0)t0=std::max(t0,t);else t1=std::min(t1,t);return t0<=t1;};if(!edge(-dx,a.x+half)||!edge(dx,half-a.x)||!edge(-dy,a.y+half)||!edge(dy,half-a.y))return false;P old=a;a={old.x+dx*t0,old.y+dy*t0};b={old.x+dx*t1,old.y+dy*t1};return true;}
inline double Heading(double yaw){return std::fmod(std::fmod(yaw,360.)+360.,360.);}
inline double Bearing(P p){return Heading(std::atan2(p.y,p.x)*180./3.141592653589793);}
inline double Range(P p){return std::hypot(p.x,p.y);}
struct Guidance{bool valid=false;double remaining=0,turnDistance=0;int turn=0;};
// North/east metres, ordered route. Select nearest projected segment, then next meaningful turn.
inline Guidance Guide(const P* points,int count,P pos){Guidance g;if(!points||count<2||count>10000)return g;double best=1e100,frac=0;int selected=-1;for(int i=1;i<count;++i){P a=points[i-1],b=points[i];if(!std::isfinite(a.x)||!std::isfinite(a.y)||!std::isfinite(b.x)||!std::isfinite(b.y))return {};double dx=b.x-a.x,dy=b.y-a.y,dd=dx*dx+dy*dy;if(dd<.01)continue;double t=std::clamp(((pos.x-a.x)*dx+(pos.y-a.y)*dy)/dd,0.,1.),d=std::hypot(pos.x-a.x-t*dx,pos.y-a.y-t*dy);if(d<best){best=d;selected=i;frac=t;}}if(selected<1||best>65)return g;g.valid=true;double sofar=0;for(int i=selected;i<count;++i){P a=points[i-1],b=points[i];double seg=std::hypot(b.x-a.x,b.y-a.y)*(i==selected?1-frac:1);g.remaining+=seg;sofar+=seg;if(!g.turn&&i+1<count){P c=points[i+1];double ux=b.x-a.x,uy=b.y-a.y,vx=c.x-b.x,vy=c.y-b.y;if(std::hypot(ux,uy)>.1&&std::hypot(vx,vy)>.1){double ang=std::atan2(ux*vy-uy*vx,ux*vx+uy*vy)*180./3.141592653589793;if(std::abs(ang)>=35&&std::abs(ang)<=165){g.turn=ang>0?1:-1;g.turnDistance=sofar;}}}}return g;}

}
