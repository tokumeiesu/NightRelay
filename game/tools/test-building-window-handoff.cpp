#include "../Source/NightRelay/NRBuildingWindowHandoff.h"
#include <cassert>
#include <limits>
using namespace NRBuildingWindowHandoff;
int main(){
 assert(ShouldHold({100000,8333,48,0,40,false,true}));
 assert(ShouldHold({100000,0,48,5,40,false,true}));
 assert(!ShouldHold({100000,8333,48,45,40,false,true}));
 assert(!ShouldHold({28000,8333,48,0,40,false,true}));
 assert(!ShouldHold({54000,8333,48,0,40,false,true}));
 assert(!ShouldHold({100000,0,48,0,40,true,true}));
 assert(!ShouldHold({100000,0,48,0,40,false,false}));
 assert(!ShouldHold({100000,0,0,0,0,false,true}));
 assert(!ShouldHold({100000,0,48,0,1,false,true}));
 assert(!ShouldHold({std::numeric_limits<double>::quiet_NaN(),0,48,0,40,false,true}));
 assert(WrappedTiles(16383.75)==-.25);
 assert(WrappedTiles(-16383.75)==.25);
}
