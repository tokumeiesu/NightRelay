#pragma once
#include "NRGameplayState.h"
namespace NRFacility {
// Fictional session currency and services. Mapped points are role hints only;
// this grants no real service or property access. No weapons transaction.
enum class Role {None,Medical,Retail};
struct Wallet {
 int credits=100; double nextService=0,nextAward=0;
 bool Trade(Role role,NRGameplay::Inventory& inventory,double now,double meters,bool onGround){
  if(!onGround||!std::isfinite(now)||!std::isfinite(meters)||meters<0||meters>30||now<nextService||!std::isfinite(inventory.health)||inventory.health<=0||inventory.health>100)return false;
  if(role==Role::Medical){if(credits<25||inventory.health>=100)return false;credits-=25;inventory.health=std::min(100.,inventory.health+35.);}
  else if(role==Role::Retail){if(credits<15||inventory.medkits<0||inventory.medkits>=5)return false;credits-=15;++inventory.medkits;}
  else return false;
  nextService=now+30;return true;
 }
 bool AwardTrial(double now){if(!std::isfinite(now)||now<nextAward||credits>=10000)return false;credits=std::min(10000,credits+25);nextAward=now+60;return true;}
};
}
