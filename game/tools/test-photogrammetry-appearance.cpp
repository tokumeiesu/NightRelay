#include "../Source/NightRelay/NRPhotogrammetryPolicy.h"
#include <cassert>
#include <iostream>
#include <limits>
using namespace NRPhotogrammetry;
int main(){
    assert(OriginalRgbProof(true,14.,14));
    assert(!OriginalRgbProof(false,14.,14)&&!OriginalRgbProof(true,13.,14)&&!OriginalRgbProof(true,0.,0));
    assert(!OriginalRgbProof(true,14.5,14)&&!OriginalRgbProof(true,std::numeric_limits<double>::quiet_NaN(),14));
    assert(AppearanceFor(false,false,false,false)==Appearance::Reject);
    assert(AppearanceFor(false,false,true,false)==Appearance::Reject); // incomplete shader fallback cannot use undocumented RGB
    assert(AppearanceFor(false,false,false,true)==Appearance::Reject); // proof does not imply GPU upload succeeded
    assert(AppearanceFor(false,false,true,true)==Appearance::OriginalAtlas);
    assert(AppearanceFor(false,true,false,false)==Appearance::OriginalRgb);
    assert(AppearanceFor(false,true,true,false)==Appearance::OriginalAtlas);
    assert(AppearanceFor(true,false,false,false)==Appearance::Survey);
    const int actualWhite[]={255,255,255},actualBlack[]={0,0,0};
    for(const auto observed: {actualWhite,actualBlack})for(int i=0;i<3;++i)assert(Byte(observed[i]));
    std::cout<<"PASS source appearance: proof count, legacy full-mask-only, upload failure, authentic white/black, separate survey\n";
}
