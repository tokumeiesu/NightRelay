#include "../Source/NightRelay/NRFrontage.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace NRFrontage;
int main(int argc,char** argv){
 if(argc==2&&std::string(argv[1])=="--panels"){
  int group,edge,last=-1,budget=0,nearby;
  Wall w{};
  std::ios::sync_with_stdio(false);std::cin.tie(nullptr);
  while(std::cin>>group>>edge>>nearby>>w.width>>w.storey>>w.levels>>w.role>>w.seed>>w.flags>>w.finish.r>>w.finish.g>>w.finish.b){
   if(last!=group){last=group;budget=nearby?64:32;}
   Build(w,nearby!=0,budget,[&](Face side,double x,double y,double z,double a,double b,Color color){
    std::cout<<group<<' '<<edge<<' '<<int(side)<<' '<<x<<' '<<y<<' '<<z<<' '<<a<<' '<<b<<' '<<color.r<<' '<<color.g<<' '<<color.b<<'\n';
   });
  }
  return 0;
 }
 for(int role=0;role<=6;++role)for(unsigned seed=0;seed<500;seed++){
  Wall w{165.+(seed*67)%8835,205.+seed%346,1+int(seed%32),role,seed,int(seed%64),{163,181,190}};
  for(bool close:{false,true}){
   int budget=64,count=0;
   Build(w,close,budget,[&](Face side,double x,double y,double z,double a,double b,Color color){
    ++count;assert(x>=0&&x<=w.width&&y>0&&y<=60&&a>0&&b>0);
    if(side!=Left&&side!=Right)assert(x+a<=w.width+.001);
    assert(z>=-w.levels*w.storey&&z<=0);
    assert(color.r>=0&&color.r<=255&&color.g>=0&&color.g<=255&&color.b>=0&&color.b<=255);
   });
   if(role==Party)assert(count==0);
   assert(budget>=0&&count<1000);
   if(!close)assert(count<=32+32);
  }
 }
 // Near base wraps up to but never across the inferred entrance bay.
 const auto fixture=[](int flags,bool near){
  Wall w{1200.,290.,3,Street,42u,flags,{166,148,122},true};
  int budget=64,bases=0,sills=0,doorBay=-1;
  constexpr double z0=-870.;
  const auto pattern=Mix(w.seed);
  const int bays=std::clamp(int(std::round(w.width/(305.*(.84+.035*(pattern%11))))),1,14);
  const double stride=w.width/bays;
  if(flags&8)doorBay=(pattern>>8)%bays;
  Build(w,near,budget,[&](Face side,double x,double y,double z,double a,double b,Color){
   if(side==Front&&z==z0+2.&&(y==8.||y==5.)&&b>=30.){
    ++bases;
    if(doorBay!=-1)assert(x+a<doorBay*stride||(doorBay+1)*stride<x);
   }
   if(side==Front&&b==7.&&y>=10.)++sills;
  });
  return std::pair{bases,sills};
 };
 assert(fixture(0,true).first==1&&fixture(0,true).second>0);
 assert(fixture(8,true).first>=1);
 assert(fixture(1,true).first==0);
 assert(fixture(0,false).first==0&&fixture(0,false).second==0);
 std::cout<<"PASS 7000 facade dimensions, party walls, vertex colors and detail limits\n";
}
