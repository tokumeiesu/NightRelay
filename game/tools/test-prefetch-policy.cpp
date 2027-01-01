#include "../Source/NightRelay/NRPrefetchPolicy.h"
#include <cassert>
#include <iostream>
int main(){using NRPrefetch::Predict;
 assert(!Predict(.5,.5,0,0).Valid());assert(!Predict(.5,.5,.01,0).Valid());
 auto a=Predict(.9,.5,.01,0);assert(a.dx==1&&a.dy==0&&a.seconds>9&&a.seconds<11);
 a=Predict(.1,.5,-.01,0);assert(a.dx==-1&&a.dy==0);
 a=Predict(.5,.9,0,.01);assert(a.dx==0&&a.dy==1);
 a=Predict(.5,.1,0,-.01);assert(a.dx==0&&a.dy==-1);
 a=Predict(.9,.99,.01,.01);assert(a.dx==0&&a.dy==1);
 assert(!Predict(-1,.5,.1,0).Valid());assert(!Predict(.5,.5,0,std::numeric_limits<double>::quiet_NaN()).Valid());
 for(int x=0;x<100;++x)for(int y=0;y<100;++y){auto p=Predict(x/100.,y/100.,.03,-.02);if(p.Valid()){assert(std::abs(p.dx)+std::abs(p.dy)==1);assert(p.seconds>=0&&p.seconds<=25);}}
 std::cout<<"PASS prefetch prediction: 10000 positions, cardinal boundary, invalid inputs\n";
}
