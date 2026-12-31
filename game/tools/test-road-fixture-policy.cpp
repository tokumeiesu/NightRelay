#include "../Source/NightRelay/NRRoadFixturePolicy.h"
#include <cassert>
#include <iostream>
#include <limits>
int main(){
    using namespace NRRoadFixture;
    assert(ValidShape(Kind::Signal,1)&&ValidShape(Kind::Sign,1));
    assert(!ValidShape(Kind::Signal,2)&&!ValidShape(Kind::Threshold,1)&&!ValidShape(Kind::Invalid,2));
    assert(ValidShape(Kind::Guardrail,2)&&ValidShape(Kind::Curb,32)&&!ValidShape(Kind::Curb,33));
    assert(VisibleSign(Sign::Stop,false)==Sign::Generic&&VisibleSign(Sign::Stop,true)==Sign::Stop);
    assert(VisibleSign(Sign::Yield,false)==Sign::Generic&&VisibleSign(Sign::Yield,true)==Sign::Yield);
    assert(GoodBearing(0.)&&GoodBearing(359.999)&&!GoodBearing(360.)&&!GoodBearing(-1.));
    const auto n=Facing(0.),e=Facing(90.),s=Facing(180.);
    assert(n.x==1.&&n.y==0.&&std::abs(e.x)<1.e-9&&std::abs(e.y-1.)<1.e-9&&std::abs(s.x+1.)<1.e-9);
    assert(Grade(.3,2.,.89,.865)&&Grade(0.,.3,.75,.75));
    assert(!Grade(2.,2.,1.,1.)&&!Grade(-3.,4.,1.,1.)&&!Grade(.2,2.,.61,1.)&&!Grade(1.,0.,1.,1.));
    const auto clipped=Around({-200,20},{200,20});
    assert(clipped.valid&&std::abs(clipped.a-.125)<1.e-10&&std::abs(clipped.b-.875)<1.e-10);
    const auto reversed=Around({200,18},{-200,18});
    assert(reversed.valid&&reversed.a==clipped.a&&reversed.b==clipped.b);
    assert(!Around({-200,151},{200,151}).valid&&!Around({200,-200},{200,200}).valid);
    assert(!Around({0,0},{0,0}).valid&&!Around({0,0},{std::numeric_limits<double>::infinity(),0}).valid);
    assert(Profile(Kind::Guardrail).clearance>.4&&Profile(Kind::Curb).height>.09&&Profile(Kind::Threshold).height<.06);
    assert(Quota(10)==4&&Quota(22)==2&&Quota(50)==1);
    std::cout<<"PASS road fixtures point/line admission, verified direction, grade discontinuity, safe local extents and budget\n";
}
