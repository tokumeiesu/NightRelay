#include "../Source/NightRelay/NRNearPhotoPolicy.h"
#include <cassert>
#include <iostream>
#include <limits>
int main(){using namespace NRNearPhoto;int count=0;for(int w:{1,3,5})for(int cx:{0,1,8192,16383})for(int cy:{10,8192,16370})for(int dy=-w/2;dy<=w/2;++dy)for(int dx=-w/2;dx<=w/2;++dx)for(int py=0;py<8;++py)for(int px=0;px<8;++px){auto q=Locate(cx+dx+(px+.5)/8.,cy+dy+(py+.5)/8.,cx,cy,w);assert(q.valid());assert(q.section==(dy+w/2)*w+dx+w/2);assert(q.x%8==px&&q.y%8==py);++count;}
assert(!Locate(5,5,10,10,3).valid());assert(!Locate(std::numeric_limits<double>::quiet_NaN(),5,10,10,3).valid());assert(!Locate(10,-1,10,10,3).valid());assert(Cells(65)==8&&Cells(97)==12&&Cells(66)==0);
for(int grid:{65,97})for(int y=0;y<8;y++)for(int x=0;x<8;x++){assert((x+1)*Cells(grid)<=grid-1);assert((y+1)*Cells(grid)<=grid-1);}
bool occupied[512*512]{};for(int child=0;child<4;child++)for(int row=0;row<256;row++)for(int col=0;col<256;col++){int i=MosaicOffset(child,row)/4+col;assert(i>=0&&i<512*512&&!occupied[i]);occupied[i]=true;}for(bool p:occupied)assert(p);
assert(Choose(true,false,false,true,true)==Start::Cached);
assert(Choose(true,false,false,false,true)==Start::Wait);
assert(Choose(true,false,false,false,false)==Start::Provider);
assert(Choose(true,false,true,true,true)==Start::Wait);
assert(Choose(true,true,false,true,true)==Start::Wait);
assert(Choose(false,false,false,true,false)==Start::Wait);
auto R=OnCompositeChange(false,true,true,false,true);
assert(!R.abort&&!R.discardVisible&&!R.wake); // worker published its own first frame
R=OnCompositeChange(false,true,true,true,true);
assert(!R.abort&&!R.discardVisible&&!R.wake); // active result ID will arbitrate concurrent publication
R=OnCompositeChange(false,true,true,true,false);
assert(!R.abort&&R.discardVisible&&R.wake); // actual replacement after an older confirmed render
R=OnCompositeChange(false,true,false,true,false);
assert(!R.abort&&!R.discardVisible&&!R.wake); // preserve live imagery after incomplete cache removal
R=OnCompositeChange(true,true,true,true,true);
assert(R.abort&&R.discardVisible&&R.wake); // non-photo source revision must still invalidate
std::cout<<"PASS decode/cache scheduling, canonical self-publication, real independent revision and "<<count<<" patch coordinates, wrap, invalid and mosaic coverage\n";}
