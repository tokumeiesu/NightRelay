#include "../Source/NightRelay/NRWorldContextPolicy.h"
#include "../Source/NightRelay/NRMeasuredStreamPolicy.h"
#include "../Source/NightRelay/NRFacilityPolicy.h"
#include <cassert>
#include <iostream>
#include <limits>
int main(){using namespace NRWorldContext;
 const Tile a{100,200},b{101,200}; Scheduler s;
 assert(At(-.1,200.2).x==16383);assert(At(16384.2,200.2).x==0);assert(!At(10,-.1).valid());assert(!At(std::numeric_limits<double>::infinity(),20).valid());
 assert(Ahead(16383.9,200.2,.1,200.4)==(Tile{0,200}));assert(!Ahead(100.1,200.1,105.1,200.1).valid());
 const auto greenwich=WebMercator14(0.,0.),tokyo=WebMercator14(35.67,139.76),dateLine=WebMercator14(0.,180.);
 assert(greenwich.x==8192.&&greenwich.y==8192.);
 assert(At(tokyo.x,tokyo.y)==(Tile{14552,6452}));
 assert(dateLine.x==16384.&&At(dateLine.x,dateLine.y)==(Tile{0,8192}));
 assert(WebMercator14(89.,0.).y==WebMercator14(85.,0.).y);
 assert(!At(WebMercator14(std::numeric_limits<double>::quiet_NaN(),0.).x,
            WebMercator14(std::numeric_limits<double>::quiet_NaN(),0.).y).valid());
 auto job=s.Select(a,b,1);assert(job.kind==Kind::Roads&&job.tile==a);s.Finish(job,true,1);
 job=s.Select(a,b,2);assert(job.kind==Kind::Places&&job.tile==a);s.Finish(job,false,2);
 job=s.Select(a,b,3);assert(job.kind==Kind::Roads&&job.tile==b);s.Finish(job,true,3);
 assert(s.Select(a,b,16).kind==Kind::None);job=s.Select(a,b,17);assert(job.kind==Kind::Places);s.Finish(job,true,17);
 assert(s.Select(a,b,18).kind==Kind::None);job=s.Select(b,{},19);assert(job.kind==Kind::Places&&job.tile==b);
 s.Move(a);s.Finish(job,true,19);assert(s.Select(a,b,20).kind==Kind::Places);s.Finish({Kind::Places,a},true,20);
 assert(s.Select(a,b,600).kind==Kind::None);assert(s.Select(a,b,601).kind==Kind::Roads);
 Scheduler f;job=f.Select(a,{},0);f.Finish(job,false,0);assert(f.Select(a,{},1).kind==Kind::Places);f.Finish({Kind::Places,a},true,1);assert(f.Select(a,{},14).kind==Kind::None);job=f.Select(a,{},15);f.Finish(job,false,15);assert(f.Select(a,{},44).kind==Kind::None);assert(f.Select(a,{},45).kind==Kind::Roads);
 assert(DistanceMeters(0,179.999,0,-179.999)>200&&DistanceMeters(0,179.999,0,-179.999)<230);
 NRMeasuredStream::Pressure p;for(int i=0;i<7;i++)assert(!p.Update(50));assert(p.Update(50)&&p.limited);for(int i=0;i<8;i++)assert(!p.Update(30));for(int i=0;i<7;i++)assert(!p.Update(20));assert(p.Update(20)&&!p.limited);assert(NRMeasuredStream::FeatureBudget(true).loads==1&&NRMeasuredStream::FeatureBudget(true).sse==16);
 NRFacility::Wallet w;NRGameplay::Inventory inv;inv.health=40;assert(!w.Trade(NRFacility::Role::Medical,inv,1,31,true));assert(!w.Trade(NRFacility::Role::Medical,inv,1,5,false));assert(w.Trade(NRFacility::Role::Medical,inv,1,5,true)&&inv.health==75&&w.credits==75);assert(!w.Trade(NRFacility::Role::Retail,inv,2,5,true));assert(w.Trade(NRFacility::Role::Retail,inv,31,5,true)&&inv.medkits==2&&w.credits==60);assert(!w.Trade(NRFacility::Role::None,inv,61,5,true));assert(w.AwardTrial(60)&&w.credits==85);assert(!w.AwardTrial(61));assert(w.AwardTrial(120));inv.medkits=5;assert(!w.Trade(NRFacility::Role::Retail,inv,120,5,true));
 std::cout<<"PASS antimeridian and adjacent-only prediction; current-road/place priority; cache and retry; stale result isolation; sustained frame pressure; fictional services and credits\n";
}
