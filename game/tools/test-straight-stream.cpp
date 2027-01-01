
#include "../Source/NightRelay/NRDriveRoute.h"
#include "../Source/NightRelay/NRRoadCarMath.h"
#include "../Source/NightRelay/NRDriveStream.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <limits>
#include <string>
namespace R=NRDriveRoute;
using namespace NRRoadCar;
struct Replay {double peak=0,firstCapS=-1,firstCapM=-1,cruiseS=0,cruiseM=0,progress=0,maxErr=0,lastSpeed=0,peakDesired=0,maxProbe=0,noticedAt=-1,crossedAt=-1;bool finish=false,blocked=false;};
Replay run(const R::Route& r,Profile profile,double hz,double tileSpan,bool cold,bool legacy){
 const auto D=R::unit(R::sub(r.p[1],r.p[0]));auto P=r.p[0];double yaw=std::atan2(D.y,D.x);State v;R::State cursor;Replay o;std::size_t edge=1;
 const double cap=TopSpeed(profile); const double probe=std::min(r.length.back()*.68,1450.);
 for(double t=0.;t<170.;t+=1./hz){
  auto cmd=r.tick(cursor,P,yaw,v.speed,cap);
  if(legacy){
   while(edge+1<r.p.size()&&R::dot(R::sub(P,r.p[edge]),R::sub(r.p[edge],r.p[edge-1]))>=0.)++edge;
   const auto a=r.p[edge-1],b=r.p[edge],ab=R::sub(b,a),dir=R::unit(ab),diff=R::sub(P,a);
   const double look=std::clamp(3.+v.speed*3.6*.12,4.,45.);
   auto target=R::add(a,R::mul(dir,std::clamp(R::dot(diff,dir)+look,0.,R::norm(ab))));
   const double extra=look-R::norm(R::sub(P,target));
   if(extra>0.&&edge+1<r.p.size()&&R::norm(R::sub(target,b))<.01){
     const auto n=R::sub(r.p[edge+1],b);
     target=R::add(b,R::mul(R::unit(n),std::min(R::norm(n),extra)));
   }
   const auto aim=R::sub(target,P);
   const double err=std::remainder(std::atan2(aim.y,aim.x)-yaw,6.283185307179586)*57.29577951308232;
   cmd.turn=std::clamp(err*.12,-1.,1.);cmd.throttle=std::abs(err)>17.&&v.speed*3.6>55.?-.8:1.;
   cmd.finished=R::norm(R::sub(P,b))<2.5&&edge+1==r.p.size();
   cmd.lateral=std::abs(dir.x*diff.y-dir.y*diff.x);
   cmd.desiredMetresSec=cap;
  }
  o.progress=cmd.progress;
  o.maxErr=std::max(o.maxErr,cmd.lateral);
  o.peakDesired=std::max(o.peakDesired,cmd.desiredMetresSec);
  if(cmd.lateral>4.5){o.blocked=true;break;}
  if(cmd.finished){o.finish=true;break;}
  if(cmd.progress>=probe&&o.crossedAt<0.)o.crossedAt=t;
  // Artificial zero-width test boundary at a route position; production uses a full z14 tile.
  // The underlying rectangle/ray predicate is exactly the production scheduler.
  const auto entry=r.at(probe);
  const double dx=entry.x-P.x,dy=entry.y-P.y;
  const double sign=(dx*std::cos(yaw)+dy*std::sin(yaw))>=0.?1.:-1.;
  const double metres=std::hypot(dx,dy);
  const double vx=v.speed*100.*std::cos(yaw),vy=v.speed*100.*std::sin(yaw);
  const double eta=NRDriveStream::Arrival(0.,0.,v.speed*100.,0.,(sign*metres+.015)*100.,0.,1.5);
  // This is an optional withheld readiness marker, not an assertion of real collision.
  if(cold&&o.noticedAt<0.&&std::isfinite(eta))o.noticedAt=t;
  if(o.crossedAt>=0.&&cold&&o.noticedAt<0.){o.blocked=true;break;}
  const double half=tileSpan*50.;
  for(auto x:{-1.,0.,1.})for(auto y:{-1.,0.,1.}){
   const auto eta2=NRDriveStream::Arrival(P.x*100.,P.y*100.,vx,vy,x*2.*half,y*2.*half,half);
   if(std::isfinite(eta2))o.maxProbe=std::max(o.maxProbe,eta2);
  }
  for(double rem=1./hz;rem>1.e-5;){
   const auto dt=std::min(rem,MotionStep(profile,v.speed));const auto m=Step(v,{cmd.throttle,cmd.turn,false,false,false},dt,profile);
   const double phi=yaw+m.yaw*.5;P=R::add(P,{m.distance*std::cos(phi),m.distance*std::sin(phi)});
   yaw+=m.yaw;v=m.state;o.peak=std::max(o.peak,v.speed);o.lastSpeed=v.speed;
   if(v.speed>=cap-.25/3.6){
    if(o.firstCapS<0.){o.firstCapS=t;o.firstCapM=cmd.progress;}
    o.cruiseS+=dt;o.cruiseM+=m.distance;
   }
   rem-=dt;
  }
 }
 if(o.firstCapS<0.)assert(o.cruiseS==0.);
 return o;
}
int main(int argc,char** argv){
 if(argc!=3&&argc!=4)return 2;
 const bool legacy=argc==4&&std::string(argv[3])=="legacy";
 std::ifstream f(argv[1]);double px,py;std::vector<R::XY> a;
 while(f>>px>>py)a.push_back({px*.01,py*.01});
 R::Route r;if(!r.init(a))return 3;
 const double tile=std::stod(argv[2]);assert(tile>1000.&&tile<3000.);
 const double v=300./3.6*100.;
 const auto h=NRDriveStream::Distance(v,0.);
 assert(std::abs(h/100.-833.333333)<.001);
 assert(std::abs(NRDriveStream::Arrival(0.,0.,v,0.,h+10.,0.,10.)-10.)<1.e-9);
 assert(!std::isfinite(NRDriveStream::Arrival(0.,0.,v,0.,h+11.,0.,10.)));
 assert(!std::isfinite(NRDriveStream::Arrival(0.,0.,v,0.,-h,0.,10.)));
 assert(!std::isfinite(NRDriveStream::Arrival(0.,0.,v,0.,h/2.,3.e5,10.)));
 std::cout<<std::fixed<<std::setprecision(3);
 std::cout<<"hz,profile_kmh,finished,peak_kmh,first_cap_seconds,first_cap_m,cruise_m,cruise_seconds,max_deviation_m,progress_m,max_planned_kmh,synthetic_gap_notice_before_cross_s,max_z14_eta_seconds\n";
 for(auto hz:{30.,60.,120.})for(auto p:{Profile::Test160,Profile::Test220,Profile::Test300}){
    auto x=run(r,p,hz,tile,true,legacy),warm=run(r,p,hz,tile,false,legacy);
    assert(x.peak==warm.peak&&x.progress==warm.progress&&x.finish==warm.finish);
    const auto warning=x.noticedAt>=0.&&x.crossedAt>=0.?x.crossedAt-x.noticedAt:-1.;
    assert(warning>0.&&x.maxProbe<=10.+1.e-6);
    if(legacy){assert(x.finish&&std::abs(x.peak-TopSpeed(p))<1.e-6&&x.maxErr<.5);}
    std::cout<<hz<<','<<TopSpeed(p)*3.6<<','<<x.finish<<','<<x.peak*3.6<<','<<x.firstCapS<<','<<x.firstCapM<<','
        <<x.cruiseM<<','<<x.cruiseS<<','<<x.maxErr<<','<<x.progress<<','<<x.peakDesired*3.6<<','<<warning<<','<<x.maxProbe<<'\n';
 }
 if(f.bad())return 4;
}


