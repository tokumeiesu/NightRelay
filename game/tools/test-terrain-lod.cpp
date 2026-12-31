#include "../Source/NightRelay/NRTerrainGrid.h"
#include <algorithm>
#include <cassert>
#include <map>
#include <utility>
#include <cstdio>

using NRTerrainGrid::Point;
using Edge=std::pair<int,int>;

int main(){
    assert(NRTerrainGrid::RetainWide(3,1,8192,8192,8193,8193,16384));
    assert(NRTerrainGrid::RetainWide(3,1,0,8192,16383,8192,16384));
    assert(!NRTerrainGrid::RetainWide(3,1,0,8192,16382,8192,16384));
    assert(!NRTerrainGrid::RetainWide(3,3,8192,8192,8193,8193,16384));
    for(int size:{64,96,63})for(int stride:{1,4}){
        if(size%stride)continue;
        double twiceArea=0;int count=0;std::map<Edge,int> edges;
        auto id=[&](Point p){assert(p.x>=0&&p.y>=0&&p.x<=size&&p.y<=size);return p.y*(size+1)+p.x;};
        auto add=[&](int a,int b){++edges[std::minmax(a,b)];};
        NRTerrainGrid::Triangles(size,stride,[&](Point a,Point b,Point c){
            const int area=(b.y-a.y)*(c.x-a.x)-(b.x-a.x)*(c.y-a.y);
            assert(area>0);twiceArea+=area;++count;add(id(a),id(b));add(id(b),id(c));add(id(c),id(a));
        });
        assert(twiceArea==2*size*size);
        for(int i=0;i<size;++i)for(auto edge:{Edge{id({i,0}),id({i+1,0})},Edge{id({i,size}),id({i+1,size})},Edge{id({0,i}),id({0,i+1})},Edge{id({size,i}),id({size,i+1})}}){
            assert(edges[edge]==1);edges.erase(edge);
        }
        for(const auto& entry:edges)assert(entry.second==2);
        if(stride==4)assert(count<2*size*size/3);
        else assert(count==2*size*size);
    }
    std::puts("PASS near/far mesh terrain topology: every shared boundary segment matches, no holes/overlaps/degenerate triangles; far interior remains reduced");
}
