#include "../Source/NightRelay/NRRoadPaint.h"
#include <cassert>
#include <iostream>
#include <cstdlib>
int main(int argc,char** argv){
 using namespace NRRoadPaint;
 if(argc>=3){
    if(argc>19||argc%2==0)return 2;
    std::vector<XY> path;
    for(int i=3;i+1<argc;i+=2)path.push_back({std::strtod(argv[i],nullptr),std::strtod(argv[i+1],nullptr)});
    std::vector<Quad> proof;
    Drape(Type(argv[1],argv[2]),path,[](XY p,double& z){z=3.+p.x*.08;return true;},proof);
    std::cout<<proof.size();
    return 0;
 }
 assert(Type("crossing-zebra","crossing:markings=zebra")==Kind::Zebra);
 assert(Type("crossing-lines","crossing:markings=lines")==Kind::CrossingLines);
 assert(Type("crossing-lines","crossing:markings=zebra")==Kind::None);
 std::vector<Quad> twin;
 const auto slope=[](XY p,double& z){z=p.x*.03;return true;};
 assert(Drape(Kind::CrossingLines,{{0,0},{620,0}},slope,twin)&&twin.size()==10);
 for(const Quad& strip:twin)for(const P& v:strip){
   assert(std::abs(v.xy.y)>=93.4&&std::abs(v.xy.y)<=105.5);
   assert(v.xy.x>=0&&v.xy.x<=620&&std::abs(v.z-v.xy.x*.03)<.0001);
 }
 const Quad crossingStrip{{{{-200,-6},0},{{-200,6},0},{{200,-6},0},{{200,6},0}}};
 const Triangle nearA{{{{-50,-100},70},{{70,-100},82},{{70,100},82}}};
 const Triangle nearB{{{{-50,-100},70},{{70,100},82},{{-50,100},70}}};
 const Triangle sidewalk{{{{72,-100},70},{{95,-100},82},{{95,100},82}}};
 const auto polyA=OnPavement(crossingStrip,nearA),polyB=OnPavement(crossingStrip,nearB);
 assert(polyA.size()>=3&&polyB.size()>=3);
 const auto area=[](const std::vector<P>& v){double accum=0;for(std::size_t i=0;i<v.size();++i){const auto a=v[i].xy,b=v[(i+1)%v.size()].xy;accum+=a.x*b.y-a.y*b.x;}return std::abs(accum)*.5;};
 assert(std::abs(area(polyA)+area(polyB)-1440.)<.001);
 for(const auto& poly:{polyA,polyB})for(const auto& v:poly){
   assert(v.xy.x>=-50.001&&v.xy.x<=70.001&&std::abs(v.xy.y)<=6.001);
   assert(std::abs(v.z-(71.5+(v.xy.x+50.)*.1))<.001);
 }
 const Quad away{{{{140,-6},0},{{140,6},0},{{200,-6},0},{{200,6},0}}};
 assert(OnPavement(away,sidewalk).empty());
 using std::swap;auto reversed=nearB;swap(reversed[1],reversed[2]);
 assert(std::abs(area(OnPavement(crossingStrip,reversed))-area(polyB))<.001);
 auto broken=nearA;broken[0].z=std::nan("");
 assert(OnPavement(crossingStrip,broken).empty());
 assert(PavementOnly(Kind::StopLine)&&PavementOnly(Kind::CrossingLines));
 assert(PavementOnly(Kind::Zebra)&&!PavementOnly(Kind::AgencyWhite));
 assert(BoundSurface(true,false,true));
 assert(!BoundSurface(true,true,true)&&!BoundSurface(false,false,true)&&!BoundSurface(true,false,false));
 // Same transverse stripes at arbitrary bearings and unrelated local origins.
 // Terrain and an upper crossing deck cannot receive these paint polygons.
 for(const auto& location:std::array<P,3>{{{{0,0},0},{{237414,-580735},1249},{{-91577,201453},-218}}}){
  for(double angle:{0.,.45,1.84,3.2,5.8}){
   const auto world=[&](double x,double y){return XY{location.xy.x+x*std::cos(angle)-y*std::sin(angle),
                                                    location.xy.y+x*std::sin(angle)+y*std::cos(angle)};};
   const auto inv=[&](XY xy){const auto q=xy-location.xy;return XY{q.x*std::cos(angle)+q.y*std::sin(angle),
                                                                   -q.x*std::sin(angle)+q.y*std::cos(angle)};};
   const auto point=[&](double x,double y,double up=0.){return P{world(x,y),location.z+x*.12+y*.03+up};};
   for(const auto kind:{Kind::Zebra,Kind::CrossingLines,Kind::StopLine}){
    std::vector<Quad> raw;
    assert(Drape(kind,{world(-400,0),world(400,0)},[](XY,double& z){z=0.;return true;},raw));
    double covered=0.; std::size_t vertices=0;
    for(const auto& q:raw){
     // Put the two asphalt cells on different sides of a tile boundary.
     for(double shift:{-200.,0.}){
      for(bool deck:{false,true}){
       for(bool visible:{false,true}){
        if(!BoundSurface(true,deck,visible))continue;
        const Triangle t0{{point(shift,-180),point(shift+200,-180),point(shift+200,180)}};
        const Triangle t1{{point(shift,-180),point(shift+200,180),point(shift,180)}};
        for(const auto& t:{t0,t1}){
         const auto poly=OnPavement(q,t);
         covered+=area(poly);vertices+=poly.size();
         for(const auto& p:poly){const auto xy=inv(p.xy);
          assert(xy.x>=shift-.001&&xy.x<=shift+200.001&&std::abs(xy.y)<=180.001);
          assert(std::abs(p.z-location.z-xy.x*.12-xy.y*.03-1.5)<1.e-6);
         }
        }
       }
      }
     }
    }
    assert(covered>0.&&vertices>4);
    if(kind==Kind::StopLine)assert(std::abs(covered-400.*34.)<.01);
    if(kind==Kind::CrossingLines)assert(std::abs(covered-400.*24.)<.01);
   }
  }
 }
 std::vector<Quad> stopProjected;
 assert(Drape(Kind::StopLine,{{-100,0},{100,0}},[](XY,double& z){z=0.;return true;},stopProjected));
 double totalStopArea=0.;
 for(const Quad& q:stopProjected){
   for(const Triangle& tri:{nearA,nearB}){
     const auto clipped=OnPavement(q,tri);totalStopArea+=area(clipped);
     for(const auto& v:clipped){
       assert(v.xy.x>=-50.001&&v.xy.x<=70.001);
       assert(std::abs(v.z-(71.5+(v.xy.x+50.)*.1))<.001);
     }
   }
 }
 assert(std::abs(totalStopArea-4080.)<.1);
 std::vector<Quad> nonroad;
 assert(!Drape(Kind::CrossingLines,{{0,0},{620,0}},
   [](XY p,double& z){z=0;return p.y<0;},nonroad)&&nonroad.empty());
 assert(Type("stop-line","road_marking=stop_line")==Kind::StopLine);
 assert(Type("stop-line","highway=stop")==Kind::None);
 assert(Type("crossing-marked","crossing=marked")==Kind::None);
 assert(Type("crossing-zebra","crossing:markings=no")==Kind::None);
 auto ground=[](XY x,double& z){z=x.x*.12+x.y*.03+3.;return true;};
 std::vector<Quad> stripes;
 assert(Drape(Kind::Zebra,{{0,0},{365,12},{730,0}},ground,stripes)&&stripes.size()==10);
 for(std::size_t i=0;i<stripes.size();++i){
    const auto& q=stripes[i];
    assert(q[0].xy.x>0&&q[2].xy.x<730&&q[2].xy.x-q[0].xy.x>30&&q[2].xy.x-q[0].xy.x<38);
    assert(q[1].xy.y>120&&q[0].xy.y<-120);
    for(const auto& p:q){double z;ground(p.xy,z);assert(std::abs(p.z-z)<1.e-7);}
    if(i)assert(q[0].xy.x>stripes[i-1][2].xy.x);
 }
 std::vector<Quad> line;
 assert(Drape(Kind::StopLine,{{0,0},{280,15},{560,0}},ground,line)&&line.size()==6);
 assert(line.front().front().xy.x>-2&&line.back().back().xy.x<562);
 assert(!Drape(Kind::StopLine,{{0,0}},ground,line)&&line.size()==6);
 assert(!Drape(Kind::Zebra,{{0,0},{500,400},{730,0}},ground,line)&&line.size()==6);
 assert(!Drape(Kind::Zebra,{{0,0},{10000,0}},ground,line)&&line.size()==6);
 assert(!Drape(Kind::Zebra,{{0,0},{NAN,0}},ground,line)&&line.size()==6);
 auto missing=[](XY x,double& z){z=3.;return x.x<=465.;};
 assert(!Drape(Kind::Zebra,{{0,0},{730,0}},missing,line)&&line.size()==6);
 auto ledge=[](XY x,double& z){z=x.x>300.?400.:3.;return true;};
 assert(!Drape(Kind::StopLine,{{0,0},{730,0}},ledge,line)&&line.size()==6);
 std::vector<Quad> p1,p2,p3;
 assert(Drape(Kind::DashWhite,{{0,0},{320,0}},ground,p1,0.)&&p1.size()==1);
 assert(Drape(Kind::DashWhite,{{320,0},{800,0}},ground,p2,320.)&&p2.size()==2);
 assert(std::abs(p1.back()[2].xy.x-p2.front()[0].xy.x)<.001);
 assert(p2.back()[0].xy.x==780.);
 assert(!Drape(Kind::DashYellow,{{440,0},{580,0}},ground,p3,440.));
 std::cout<<"PASS explicit mapped zebra and stop-line rendering, 10 zebra bars and 6 terrain-aware stop segments, rejects unsupported/degenerate ways\n";
}
