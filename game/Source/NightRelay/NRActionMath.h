#pragma once
#include <algorithm>
#include <cmath>
namespace NRAction {
struct Rotor {
 double rpm=0,collective=0;
 void Step(double dt,double command,bool powered){if(!std::isfinite(dt)||dt<=0||dt>.25||!std::isfinite(command))return;collective=std::clamp(command,0.,1.);const double target=powered?1.:0.;rpm+=(target-rpm)*(1.-std::exp(-dt/(powered?2.:4.)));}
 double Lift(double mass,double altitude,double verticalSpeed)const{if(!std::isfinite(mass)||mass<=0||!std::isfinite(altitude)||!std::isfinite(verticalSpeed))return 0;const double density=std::exp(-std::max(0.,altitude)/8500.);return std::max(0.,mass*9.80665*1.9*rpm*rpm*collective*density-std::clamp(verticalSpeed,-20.,20.)*mass*.18*rpm*rpm);}
};
struct Combat {
 int ammo=12,reserve=36; double cooldown=0;
 void Tick(double dt){if(std::isfinite(dt)&&dt>0)cooldown=std::max(0.,cooldown-dt);}
 bool Fire(){if(cooldown>0||ammo<=0)return false;--ammo;cooldown=.35;return true;}
 bool Reload(){if(cooldown>0||ammo>=12||reserve<=0)return false;int n=std::min(12-ammo,reserve);ammo+=n;reserve-=n;cooldown=1.2;return true;}
};
// Keep slot 2 and the original sidearm round counts readable in v1 saves.
struct Weapon {
 int capacity,stock,pellets;
 double interval,load,damage,reach,cone,kick;
 bool automatic;
};
enum EWeapon : int { Pistol, Carbine, Shotgun, Marksman, Saber, Baton, WeaponCount };
inline constexpr bool Blade(int weapon){return weapon==Saber||weapon==Baton;}
inline constexpr Weapon Guns[WeaponCount]={
 {12,48,1,.205,1.43,31.,9500.,.0038,1.3,false},
 {30,120,1,.090,2.50,19.,16500.,.0055,.74,true},
 {6,30,8,.81,2.15,13.,4800.,.044,3.35,false},
 {5,25,1,1.03,2.52,132.,82000.,.00065,3.2,false},
 {0,0,1,.48,0.,33.,96.,0.,0.,false},
 {0,0,1,.34,0.,26.,66.,0.,0.,false}
};
struct Snapshot {double lat=0,lon=0,yaw=0,elevation=0,health=100,heat=0;int medkits=1,slot=0,ammo=12,reserve=36,outfit=0;
 int weapon=0,rifle=30,rifleStock=120,shells=6,shellStock=30,precision=5,precisionStock=25,combatXP=0;
 bool valid()const{return std::isfinite(lat)&&std::abs(lat)<=85&&std::isfinite(lon)&&std::abs(lon)<=180&&std::isfinite(yaw)&&std::abs(yaw)<=360&&std::isfinite(elevation)&&elevation>=-12000&&elevation<=15000&&std::isfinite(health)&&health>0&&health<=100&&std::isfinite(heat)&&heat>=0&&heat<=5&&medkits>=0&&medkits<=100&&slot>=0&&slot<=2&&ammo>=0&&ammo<=12&&reserve>=0&&reserve<=1000&&weapon>=0&&weapon<WeaponCount&&precision>=0&&precision<=5&&precisionStock>=0&&precisionStock<=1000&&combatXP>=0&&combatXP<=99999999&&rifle>=0&&rifle<=30&&rifleStock>=0&&rifleStock<=1000&&shells>=0&&shells<=6&&shellStock>=0&&shellStock<=1000&&outfit>=0&&outfit<4;}};
inline double Depth(double surface,double bed){return std::isfinite(surface)&&std::isfinite(bed)&&surface>bed?surface-bed:0.;}
}
