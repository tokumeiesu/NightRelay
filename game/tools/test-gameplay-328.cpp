#include "../Source/NightRelay/NRGameplayState.h"
#include <cassert>
#include <limits>
int main(){using namespace NRGameplay;Inventory i;assert(!i.Heal());assert(i.Damage(60));assert(i.Heal()&&i.health==75&&i.medkits==0);assert(!i.Heal());assert(!i.ToggleTorch());assert(i.Select(1)&&i.ToggleTorch()&&i.torch);assert(i.Select(0)&&!i.torch);Wanted w;w.Incident(1.2);assert(w.Stars()==2);for(int n=0;n<160;n++)w.Tick(1);assert(w.Stars()==0);Trial t;assert(t.Start(3));assert(!t.Check(1,0));assert(!t.Check(0,10));assert(t.Check(0,2));t.Tick(.5);assert(t.Check(1,0)&&t.Check(2,0)&&t.finished&&t.seconds==.5);}
