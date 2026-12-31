#include "../Source/NightRelay/NRPhotogrammetryPolicy.h"
#include <cassert>
#include <limits>
int main(){
    using namespace NRPhotogrammetry;
    assert(ValidObservationCounts(240,24,22,20));
    assert(ValidObservationCounts(24,24,24,24));
    assert(ValidObservationCounts(160,24,17,0)); // distinct dates need not yield geometry
    assert(ValidObservationCounts(0,0,0,0));
    assert(ValidObservationCounts(480,48,48,47));
    assert(!ValidObservationCounts(481,48,48,47));
    assert(!ValidObservationCounts(60,49,22,20));
    assert(!ValidObservationCounts(24,23,24,20));
    assert(!ValidObservationCounts(24,24,19,20));
    assert(!ValidObservationCounts(24,24,20,1));
    assert(!ValidObservationCounts(24,24,20,2.5));
    assert(!ValidObservationCounts(24,24,20,std::numeric_limits<double>::quiet_NaN()));
}
