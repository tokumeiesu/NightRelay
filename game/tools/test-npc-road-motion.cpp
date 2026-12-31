#include "../Source/NightRelay/NRTrafficMath.h"
#include <cassert>
#include <iostream>
#include <string>
#include <vector>
using namespace NRTrafficMath;
int main(int argc,char**){
    assert(SpawnRideHeightCm-100.<0.); // previous spawn origin's obstacle sphere started below flat ground
    const double safeBottom=SpawnRideHeightCm+ObstacleLiftCm-ObstacleRadiusCm;
    assert(safeBottom>=45.);
    assert(GroundStep(1.,0.,100.)&&GroundStep(.87,40.,100.));
    assert(!GroundStep(.95,110.,100.)&&!GroundStep(.45,0.,100.));
    assert(!GroundStep(.9,-300.,100.)); // hole / missing support never authorizes movement
    assert(!Recycle(60.,0.,11.)&&Recycle(60.,0.,12.01));
    assert(!Recycle(0.,3.,.1)&&Recycle(0.,0.,.1));
    const NRPathMath::Point route[]={{0,0},{40,0},{40,20},{65,20}};
    LaneSample corner;
    assert(At(route,4,40.,corner)&&corner.Position.X==40.&&corner.Position.Y==0.&&corner.Direction.Y==1.);
    assert(At(route,4,60.,corner)&&corner.Direction.X==1.);
    assert(!At(route,4,86.,corner));
    assert(PickSpawn(route,4,{500,500}).Along<0.);
    auto Check=[&](const NRPathMath::Point* lane,int n,NRPathMath::Point player,double sign){
        auto spawn=PickSpawn(lane,n,player);
        assert(spawn.Along>=5.&&spawn.Range>=15.&&spawn.Range<=85.&&spawn.End-spawn.Along>=8.);
        LaneSample before,after;
        assert(At(lane,n,spawn.Along,before));
        double s=spawn.Along,speed=0.,timeAtStop=-1.;
        int steps=0;
        for(;steps<1400;++steps){
            if(steps>=40&&steps<60){if(steps==40)timeAtStop=s;speed=0.;assert(s==timeAtStop);continue;}
            const double ds=Advance(speed,spawn.End-s,3.,.05);assert(ds>=0.&&speed<=3.);
            s+=ds;assert(s<=spawn.End+1e-8);assert(At(lane,n,s,after));
            if(Recycle(spawn.End-s,speed,0.))break;
        }
        assert(steps<1400&&s>spawn.Along+7.0);
        assert(std::abs(s-spawn.End)<.15);
        if(sign)assert((after.Position.X-before.Position.X)*sign>7.);
        return (s-spawn.Along);
    };
    Check(route,4,{39.,-2.},0.);
    const NRPathMath::Point east[]={{0,1.5},{85,1.5}},west[]={{85,-1.5},{0,-1.5}};
    Check(east,2,{25,0},1.);Check(west,2,{25,0},-1.);
    if(argc>1){
        std::string name;int n=0;double sign=0.;int count=0;
        while(std::cin>>name>>sign>>n){assert(n>=2&&n<=128);std::vector<NRPathMath::Point> p(n);
            for(auto& x:p)assert(bool(std::cin>>x.X>>x.Y));
            const double moved=Check(p.data(),n,{0,0},sign);std::cout<<name<<": "<<moved<<" m, correct directed lane\n";++count;
        }
        assert(count==4);
    }
    std::cout<<"PASS NPC controller: old ground-overlap reproduced, directed movement resumes, blocked hold, connector stop, stale-slot recycle\n";
}
