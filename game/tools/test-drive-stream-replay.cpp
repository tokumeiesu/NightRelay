#include "NRDriveStream.h"
#include "NRPrefetchPolicy.h"
#include <cassert>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
int main(int argc,char** argv){
 using namespace NRDriveStream;
 const double speed=300.0*100000./3600.;
 assert(std::abs(Distance(speed,0.)-83333.33333)<.01);
 assert(std::abs(Arrival(0,0,speed,0,100000,0,25000)-9.)<.0001);
 assert(!std::isfinite(Arrival(0,0,speed,0,110000,0,25000)));
 assert(!std::isfinite(Arrival(0,0,speed,0,-100000,0,25000)));
 assert(!std::isfinite(Arrival(0,0,speed,0,100000,27000,25000)));
 assert(Arrival(501,0,-speed,0,500,0,500)==0.);
 assert(!std::isfinite(Arrival(0,0,790,0,1000,0,500)));
 assert(Prefer(4.,NoArrival,900000.,1.));
 assert(Prefer(3.,3.,1.,2.));
 assert(std::abs(Distance(30000,0)-120000)<.01);
 assert(!std::isfinite(Arrival(0,0,NoArrival,0,500,0,500)));
 auto fast=NRPrefetch::Predict(.6,.5,.05,0.,HorizonSeconds);
 assert(fast.Valid()&&fast.dx==1&&std::abs(fast.seconds-8.)<.001);
 auto slow=NRPrefetch::Predict(.6,.5,.025,0.,HorizonSeconds);
 assert(!slow.Valid());
 if(argc==2){
  std::ifstream in(argv[1]);assert(in);std::string l;size_t count=0,ahead=0;double min=HorizonSeconds,max=0;
  while(std::getline(in,l)){
   std::istringstream row(l);double px,py,vx,vy,cx,cy,h;
   if(!(row>>px>>py>>vx>>vy>>cx>>cy>>h))continue;
   assert(Active(vx,vy));++count;
   const double at=Arrival(px,py,vx,vy,cx,cy,h);
   if(std::isfinite(at)){assert(at>=0.&&at<=HorizonSeconds);++ahead;min=std::min(min,at);max=std::max(max,at);}
  }
  assert(count>=10&&ahead>0&&ahead<count);
  std::cout<<"Replay samples "<<count<<", collision tiles admitted "<<ahead<<" (lead "<<min<<".."<<max<<" s)\n";
 }
 std::cout<<"PASS drive horizon, direction, earliest tile priority, bound, stationary and invalid inputs\n";
}
