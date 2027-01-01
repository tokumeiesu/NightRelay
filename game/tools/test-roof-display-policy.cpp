#include "../Source/NightRelay/NRCompositePolicy.h"
#include <cassert>
#include <iostream>
#include <limits>
int main(){
    using namespace NRComposite;
    const Patch p{64004,61724};
    const auto a=CheckRoofRegistration(true,.012,-.008,260.,3.75,4.);
    assert(a.applied);
    auto b=RoofImageUV(p,2,.4,.6,a);
    assert(b.valid()&&std::abs(b.u-.412)<1.e-12&&std::abs(b.v-.592)<1.e-12);
    assert(!RoofImageUV(p,2,.994,.5,a).valid());
    assert(RoofImageUV(p,1,.4,.6,a).u==ImageUV(p,1,.4,.6).u);
    for(auto bad:{CheckRoofRegistration(false,.012,-.008,260.,3.75,4.),
         CheckRoofRegistration(true,.012,-.008,260.,3.75,3.),
         CheckRoofRegistration(true,.012,-.008,260.,3.75,4.5),
         CheckRoofRegistration(true,.012,-.008,260.,2.75,4.),
         CheckRoofRegistration(true,.05,.05,100.,3.75,4.),
         CheckRoofRegistration(true,.015,.02,260.,4.1,4.),
         CheckRoofRegistration(true,std::numeric_limits<double>::quiet_NaN(),0.,260.,3.75,4.)}){
        assert(!bad.applied);
        assert(RoofImageUV(p,2,.4,.6,bad).u==.4);
    }
    assert(CompositeShadow(true,80,16.,false));
    assert(!CompositeShadow(false,80,16.,true));
    assert(!CompositeShadow(true,0,16.,false));
    assert(!CompositeShadow(true,80,29.,false)&&CompositeShadow(true,80,29.,true));
    assert(!CompositeShadow(true,80,39.,true));
    assert(PhotoColorSupport(0.)==0.&&PhotoColorSupport(23.)==0.&&PhotoColorSupport(18.)==0.);
    assert(std::abs(PhotoColorSupport(12.)-.19)<1.e-12&&PhotoColorSupport(17.7)<PhotoColorSupport(13.));
    std::cout<<"PASS verified-photo UV only, invalid edge/offset rejection, local shadow budget and daylight colour support\n";
}
