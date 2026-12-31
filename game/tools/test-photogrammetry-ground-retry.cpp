#include "../Source/NightRelay/NRPhotogrammetryPolicy.h"
#include <array>
#include <cassert>
#include <iostream>
using namespace NRPhotogrammetry;
int main(){
    const Anchor live[]={{0,0,52.04},{20,0,52.01},{0,20,52.12},{25,22,51.95}};
    auto ready=AlignLaser(live,4);
    assert(ready.verified&&ready.shift>51.99&&ready.shift<52.06);
    DatumRetry delayed;
    assert(delayed.Due(100.,1));
    delayed.Observe(AlignLaser(live,2).verified,2,4,100.,1);
    assert(delayed.state==DatumState::AwaitingTerrain&&!delayed.Terminal()&&delayed.seen==2);
    assert(!delayed.Due(100.49,2)); // even a revision must yield time
    assert(!delayed.Due(100.9,1)&&delayed.Due(101.,1)&&delayed.Due(100.5,2));
    delayed.Observe(ready.verified,4,4,100.5,2);
    assert(delayed.state==DatumState::Ready&&!delayed.Due(105.,3));
    const Anchor mismatch[]={{0,0,51.},{20,0,51.9},{0,20,51.0},{25,22,52.1}};
    DatumRetry wrong;
    wrong.Observe(AlignLaser(mismatch,4).verified,4,4,50.,0);
    assert(wrong.state==DatumState::Disagrees&&wrong.Terminal()&&!wrong.Due(200.,10));
    const Anchor clustered[]={{0,0,51.},{1,0,51.},{0,1,51.},{1,1,51.}};
    DatumRetry dense;
    dense.Observe(AlignLaser(clustered,4).verified,4,4,110.,2);
    assert(dense.state==DatumState::Disagrees&&dense.Terminal());
    DatumRetry noControls;
    noControls.Observe(false,0,3,10.,3);
    assert(noControls.state==DatumState::NoControls&&noControls.Terminal());
    DatumRetry timeout;
    const double t[]={10.,11.,14.,22.};
    for(int i=0;i<DatumMaxProbes;++i){
        assert(timeout.Due(t[i],3));
        timeout.Observe(false,3,4,t[i],3);
    }
    assert(timeout.state==DatumState::TerrainTimeout&&timeout.Terminal());
    assert(!timeout.Due(1000.,8)&&timeout.attempts==DatumMaxProbes);
    DatumRetry same;
    same.Observe(Align(true,nullptr,0).verified,0,0,0.,0);
    assert(same.state==DatumState::Ready);
    std::cout<<"PASS datum handshake: delayed reference collision recovery; minimum spacing, disagreement, revision debounce and maximum retries\n";
}
