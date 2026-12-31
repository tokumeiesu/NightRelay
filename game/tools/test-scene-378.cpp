#include "../Source/NightRelay/NRCompositePolicy.h"
#include "../Source/NightRelay/NRFrontage.h"
#include <cassert>
#include <iostream>
#include <set>
#include <limits>
// Portable tests for the actual UE-side selection and shared wall policy.
int main(){
 using namespace NRComposite;
 assert(FrameQuota(16.)==4&&FrameQuota(22.)==2&&FrameQuota(40.)==1);
 assert(FrameQuota(std::numeric_limits<double>::quiet_NaN())==1);
 assert(OpticalHeight(3.4,true,true)&&OpticalHeight(8.4,true,true));
 assert(!OpticalHeight(11.,true,true)&&!OpticalHeight(4.2,false,true)&&!OpticalHeight(4.2,true,false));
 assert(BuildVisual(5.,HeightSource::PhotoOnly,true,true)&&!BuildVisual(5.,HeightSource::PhotoOnly,true,false));
 assert(BuildVisual(5.,HeightSource::MappedOutline,true,false)&&!BuildVisual(10.,HeightSource::MappedOutline,true,false));
 assert(BuildVisual(38.,HeightSource::RelativeLaser,true,false)&&!BuildVisual(66.,HeightSource::RelativeLaser,true,false));
 assert(BuildVisual(14.,HeightSource::SingleOutline,true,false)&&!BuildVisual(14.,HeightSource::SingleOutline,false,true));
 assert(RegisteredSingle(true,55.,54.,56.,1.,1.)&&!RegisteredSingle(true,55.,45.,45.1,1.,1.));
 assert(RegisteredSingle(false,55.,10.,11.,1.,1.)&&!RegisteredSingle(false,55.,10.,13.,1.,1.));
 assert(!RegisteredSingle(false,55.,10.,11.,3.,1.)&&!RegisteredSingle(false,55.,10.,11.,1.,2.));
 assert(RPCPhotoCoverage(.28,true,7.5,true)&&!RPCPhotoCoverage(.27,true,7.5,true));
 assert(!RPCPhotoCoverage(.35,false,0.,true)&&RPCPhotoCoverage(.48,false,0.,true));
 assert(!RPCPhotoCoverage(.35,true,7.51,true)&&!RPCPhotoCoverage(.48,true,4.,false));
 std::set<int> colors;
 for(int i=0;i<140;++i){
  RGB c=NeutralWall(i);
  assert(c.valid&&c.r<175&&c.g<160&&c.b<160&&c.r>=110&&c.g>=110&&c.b>=110);
  colors.insert(c.r*100000+c.g*100+c.b);
 }
 assert(colors.size()>11);
 int remaining=36;
 for(int faces=4;faces>0;--faces){
  const int share=ShareEdgeBudget(remaining,faces);
  assert(share==9);remaining-=share;
 }
 assert(remaining==0&&ShareEdgeBudget(0,4)==0);
 std::set<int> finishedFloors;
 NRFrontage::Wall side{2600,310,14,NRFrontage::Street,717,0,{160,146,130}};
 int budget=26,bands=0;
 NRFrontage::Build(side,false,budget,[&](NRFrontage::Face face,double x,double y,double z,double w,double h,NRFrontage::Color c){
    assert(face==NRFrontage::Front&&x>0&&x+w<side.width&&h>=19);
    if(y<2){++bands;return;}
    finishedFloors.insert(int(std::floor(-z/side.storey)));
 });
 assert(finishedFloors.size()>=4&&finishedFloors.count(0)&&finishedFloors.count(13)&&bands>=5&&budget>=0);
 side.levels=54;side.storey=390.;finishedFloors.clear();bands=0;budget=48;
 NRFrontage::Build(side,false,budget,[&](NRFrontage::Face face,double x,double y,double z,double w,double h,NRFrontage::Color c){
    if(y<2){++bands;return;}
    finishedFloors.insert(int(std::floor(-z/side.storey)));
 });
 assert(finishedFloors.count(0)&&finishedFloors.count(53)&&finishedFloors.size()>=5&&bands>5&&budget>=0);
 std::cout<<"PASS candidate confidence/texture gates, no bright neutral fallback, equal face budget, upper/intermediate/ground openings\n";
}
