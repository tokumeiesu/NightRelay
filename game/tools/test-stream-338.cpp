#include "../Source/NightRelay/NRStreamBudget.h"
#include "../Source/NightRelay/NRPhotoClip.h"
#include <cassert>
#include <iostream>
#include <vector>
int main(){using namespace NRStreamBudget;
 for(int n=1;n<=1000;++n){assert(RoadFits(0,n));assert(RoadFits(RoadVertices-2*(n+1),n));assert(!RoadFits(RoadVertices-2*(n+1)+1,n));}
 assert(!RoadFits(0,1001));assert(!RoadFits(-1,1));assert(!RoadFits(0,0));
 int batches=1,used=0,segments=0;for(int n:{1000,1000,1000,1,999,50,1000}){if(!RoadFits(used,n)){++batches;used=0;}assert(RoadFits(used,n));used+=2*(n+1);++segments;assert(used<=RoadVertices);}assert(segments==7&&batches>1);
 assert(PhotoPriority(false,false)<PhotoPriority(true,false));assert(PhotoPriority(true,false)<PhotoPriority(true,true));
 using namespace NRPhotoClip;std::vector<P> tri={{-1,0},{1,0},{0,1}};double a=0,b=0;int clipped=0;for(int x=-4;x<5;++x)for(int y=-4;y<5;++y){auto v=Clip(tri,x,y,x+1,y+1);double area=0;for(size_t k=1;k+1<v.size();++k)area+=std::abs(Area(v[0],v[k],v[k+1]));a+=area;if(Overlaps(-1,0,1,1,x,y,x+1,y+1)){b+=area;++clipped;}else assert(area==0);}assert(std::abs(a-b)<1e-10&&std::abs(a-2)<1e-10&&clipped<81);
 std::cout<<"PASS 3000 road budget boundary cases, cursor batching, photo priority, conservative roof pruning\n";
}
