#pragma once
#include <algorithm>
#include <cmath>
namespace NRGameplay {
struct Inventory {
 double health=100.; int medkits=1; int equipped=0; // 0 hands, 1 torch, 2 equipped firearm (type and magazines live on the character)
 bool torch=false;
 bool Select(int slot){if(slot<0||slot>2)return false;equipped=slot;if(slot!=1)torch=false;return true;}
 bool ToggleTorch(){if(equipped!=1)return false;torch=!torch;return true;}
 bool Damage(double amount){if(!std::isfinite(amount)||amount<=0||health<=0)return false;health=std::max(0.,health-amount);return true;}
 bool Heal(){if(medkits<=0||health<=0||health>=100)return false;health=std::min(100.,health+35.);--medkits;return true;}
};
// Fictional gameplay state only; no real-world location or police records.
struct Wanted {
 double heat=0; double since=0;
 void Incident(double points){if(!std::isfinite(points)||points<=0)return;heat=std::min(5.,heat+points);since=0;}
 void Tick(double dt){if(!std::isfinite(dt)||dt<=0||dt>1)return;since+=dt;if(since>60)heat=std::max(0.,heat-dt/30.);}
 int Stars()const{return int(std::ceil(heat));}
};
struct Trial {
 bool running=false,finished=false;int next=0,total=0;double seconds=0;
 bool Start(int count){if(count<2||count>10000)return false;running=true;finished=false;next=0;total=count;seconds=0;return true;}
 void Tick(double dt){if(running&&std::isfinite(dt)&&dt>0&&dt<=1)seconds+=dt;}
 bool Check(int index,double distance,double radius=8.){if(!running||index!=next||!std::isfinite(distance)||distance<0||distance>radius)return false;if(++next>=total){running=false;finished=true;}return true;}
 void Cancel(){*this=Trial{};}
};
}
