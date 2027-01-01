#pragma once
#include <cmath>
#include <cstdint>
#include <limits>
namespace NRCityPublish {
constexpr double NearDistanceCm=22000.;
constexpr int UploadSlots=2;
constexpr double BatchHoldSeconds=.14, EarlyWaitSeconds=.035, EarlyCooldownSeconds=.14;
constexpr double EarlyNearCm=9000.;

struct Choice {
 int section=-1,x=0,y=0,rows=0;
 double readyAt=0,dist2=0,eta=std::numeric_limits<double>::infinity();
 bool expedited=false;
 int releasedRows=0;
 bool valid()const{return section>=0;}
 bool same(const Choice& r)const{return section==r.section&&x==r.x&&y==r.y;}
};
inline bool Near(const Choice& c){return c.dist2<=NearDistanceCm*NearDistanceCm;}
inline bool Ahead(const Choice& c){return !Near(c)&&std::isfinite(c.eta)&&c.eta>=0.;}
inline bool Aggregated(const Choice& c,double now){return c.rows+c.releasedRows>=12||c.readyAt<=now;}
inline bool EarlyAllowed(const Choice& c,double now,double previous,double frameMs,int nearRows,bool uploadFree){
 return c.valid()&&uploadFree&&nearRows>0&&c.rows>0&&c.releasedRows==0&&std::isfinite(c.dist2)&&c.dist2>=0.&&
     c.dist2<=EarlyNearCm*EarlyNearCm&&std::isfinite(frameMs)&&frameMs<=18.5&&
     std::isfinite(c.readyAt)&&!Aggregated(c,now)&&
     now-(c.readyAt-BatchHoldSeconds)>=EarlyWaitSeconds-1.e-9&&now>=previous+EarlyCooldownSeconds-1.e-9;
}
inline bool Ready(const Choice& c,double now){return c.expedited||Aggregated(c,now);}
inline Choice Spare(Choice first,Choice second,Choice urgent,bool firstSlot){
 // Do not delay any normally ready upload: only borrow an empty slot.
 if(firstSlot)return first.valid()?first:urgent;
 return second.valid()?second:(first.valid()?urgent:Choice{});
}

inline bool StableBefore(const Choice& a,const Choice& b){
 return a.section!=b.section?a.section<b.section:(a.x!=b.x?a.x<b.x:a.y<b.y);
}
inline bool Older(const Choice& a,const Choice& b){
 return !b.valid()||a.readyAt<b.readyAt||(a.readyAt==b.readyAt&&(a.dist2<b.dist2||(a.dist2==b.dist2&&StableBefore(a,b))));
}
struct Schedule {
 Choice near,forward,old[2];
 void consider(Choice c,double now){
  if(!c.valid()||c.rows<=0||!std::isfinite(c.dist2)||c.dist2<0||!std::isfinite(c.readyAt)||!Ready(c,now))return;
  if(Near(c)&&(!near.valid()||c.dist2<near.dist2||(c.dist2==near.dist2&&Older(c,near))))near=c;
  if(Ahead(c)&&(!forward.valid()||c.eta<forward.eta||(c.eta==forward.eta&&Older(c,forward))))forward=c;
  if(Older(c,old[0])){old[1]=old[0];old[0]=c;}else if(Older(c,old[1]))old[1]=c;
 }
 Choice first()const{return near.valid()?near:forward.valid()?forward:old[0];}
 Choice second()const{
  const auto pick=first();
  if(forward.valid()&&!forward.same(pick))return forward;
  return old[0].same(pick)?old[1]:old[0];
 }
};
}
