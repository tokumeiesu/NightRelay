#include "../Source/NightRelay/NRCityPublishPolicy.h"
#include <cassert>
#include <iostream>
int main(){
 using namespace NRCityPublish;
 Choice close{0,1,1,2,5.14,6000.*6000.,std::numeric_limits<double>::infinity()};
 assert(!EarlyAllowed(close,5.02,0.,9.,2,true));
 assert(EarlyAllowed(close,5.036,0.,9.,2,true));
 assert(!EarlyAllowed(close,5.036,5.,9.,2,true));
 assert(!EarlyAllowed(close,5.036,0.,20.,2,true));
 assert(!EarlyAllowed(close,5.036,0.,9.,2,false));
 assert(!EarlyAllowed(close,5.036,0.,9.,0,true));
 Choice far=close;far.dist2=9001.*9001.;assert(!EarlyAllowed(far,5.036,0.,9.,2,true));
 Choice ahead{0,10,1,12,5.14,30000.*30000.,2.};
 Choice old{3,8,1,12,5.10,35000.*35000.,std::numeric_limits<double>::infinity()};
 Schedule s;s.consider(close,5.036);s.consider(ahead,5.036);s.consider(old,5.036);
 assert(s.first().same(ahead));
 close.expedited=true;s.consider(close,5.036);
 assert(s.first().same(close)&&s.second().same(ahead));
 assert(!EarlyAllowed(close,5.15,0.,9.,2,true));
 Choice remaining=close; remaining.expedited=false; remaining.rows=9; remaining.releasedRows=3;
 assert(Aggregated(remaining,5.07));
 remaining.rows=8; assert(!Aggregated(remaining,5.07)&&Aggregated(remaining,5.14));
 assert(!EarlyAllowed(remaining,5.07,0.,9.,2,true));
 assert(Spare(ahead,old,close,true).same(ahead)&&Spare(ahead,old,close,false).same(old));
 assert(Spare(ahead,Choice{},close,false).same(close));
 assert(Spare(Choice{},Choice{},close,true).same(close)&&!Spare(Choice{},Choice{},close,false).valid());

 std::cout<<"foreground timing, frame budget, minimum distance, and preserved ahead slot passed\n";
}

