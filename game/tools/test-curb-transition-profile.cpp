#include "../Source/NightRelay/NRRoadFixturePolicy.h"
#include <cassert>
#include <cmath>
int main(){
 using NRRoadFixture::ExplicitCurbHeight;
 assert(ExplicitCurbHeight(true,.13)==0.);
 assert(ExplicitCurbHeight(false,.016)==.016);
 assert(ExplicitCurbHeight(false,.13)==.025);
 assert(ExplicitCurbHeight(false,std::nan(""))==.025);
}
