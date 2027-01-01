#include "../Source/NightRelay/NRCityPublishPolicy.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <iostream>
using namespace NRCityPublish;
int main(){
 const auto n=Choice{2,1,2,1,.14,18000.*18000.,std::numeric_limits<double>::infinity()};
 const auto f=Choice{3,3,2,4,.13,73000.*73000.,7.5};
 const auto u=Choice{0,1,-2,12,.11,50000.*50000.,std::numeric_limits<double>::infinity()};
 const auto v=Choice{1,2,-2,12,.12,50000.*50000.,std::numeric_limits<double>::infinity()};
 std::array<Choice,4> rows{u,v,n,f};
 int p=0;
 do{
   Schedule s;
   for(auto a:rows)s.consider(a,.15);
   assert(s.first().same(n)&&s.second().same(f));++p;
 }while(std::next_permutation(rows.begin(),rows.end(),[](const Choice&a,const Choice&b){return a.section<b.section;}));
 assert(p==24);
 Schedule idle,only,wait;
 idle.consider(u,0.15);idle.consider(v,0.15);idle.consider(n,0.15);
 assert(idle.first().same(n)&&idle.second().same(u));
 only.consider(f,.15);assert(only.first().same(f)&&!only.second().valid());
 wait.consider(n,.1);wait.consider(f,.1);wait.consider(u,.1);assert(wait.first().same(u)&&!wait.second().valid());
 auto moved=f;moved.dist2=10000.*10000.;moved.eta=0.;
 Schedule reverse;reverse.consider(n,.15);reverse.consider(moved,.15);assert(reverse.first().same(moved)&&reverse.second().same(n));
 std::cout<<"PASS 24 cache insertion orders, near/front split, idle fallback, readiness and reversal; no more than two uploads each tick\n";
}
