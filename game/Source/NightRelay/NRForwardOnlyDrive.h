#pragma once
#include <cmath>
namespace NRForwardOnlyDrive {
// A controller assigned to an NPC must never use the pawn's player-oriented
// automatic brake-to-reverse mode. Template keeps this independently testable.
template<class Movement> void Configure(Movement& m) {
    m.bReverseAsBrake=false;
    m.bThrottleAsBrake=false;
    m.SetRequiresControllerForInputs(false);
    m.SetUseAutomaticGears(true);
    m.SetTargetGear(1,true);
}
template<class Movement> void Apply(Movement& m,double alongSpeed,double limit,float throttle,float brake,double gap,double deadband) {
    const bool reverseGear=m.GetCurrentGear()<0||m.GetTargetGear()<0;
    if(reverseGear)m.SetTargetGear(1,true);
    // Negative projected speed means rolling backwards. It is not an
    // invitation to give throttle (or command reverse) while correcting it.
    const bool hold=reverseGear||!std::isfinite(alongSpeed)||!std::isfinite(limit)||alongSpeed<-.15||limit<=0;
    const double speed=hold?0.:alongSpeed;
    m.SetThrottleInput(!hold&&limit>speed+gap?throttle:0.f);
    m.SetBrakeInput(hold||limit<speed+deadband?brake:0.f);
    m.SetHandbrakeInput(hold&&std::isfinite(alongSpeed)&&std::abs(alongSpeed)<.2);
}
}
