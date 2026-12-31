#include "../Source/NightRelay/NRPhotoClip.h"
#include <cassert>
#include <iostream>
using namespace NRPhotoClip;
int main(){std::vector<P> tri={{-1,0},{1,0},{0,1}};double total=0;for(int i=-1;i<1;++i){auto v=Clip(tri,i,0,i+1,1);for(auto p:v){auto uv=UV(p,i,0,1);assert(uv.x>=-1e-10&&uv.x<=1+1e-10&&uv.y>=0&&uv.y<=1);}for(size_t k=1;k+1<v.size();++k)total+=std::abs(Area(v[0],v[k],v[k+1]));}assert(std::abs(total-2)<1e-10);assert(Clip(tri,2,2,3,3).empty());std::cout<<"PASS cross-tile roof clipping / area conservation / UV bounds\n";}
