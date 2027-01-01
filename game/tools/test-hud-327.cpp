#include "../Source/NightRelay/NRHUDMath.h"
#include "../Source/NightRelay/NRCraftSite.h"
#include <cassert>
#include <limits>
#include <iostream>
int main(){using namespace NRHUDMath;P a{-20,0},b{20,0};assert(Clip(a,b,10)&&a.x==-10&&b.x==10);a={-20,11};b={20,11};assert(!Clip(a,b,10));a={0,-20};b={0,20};assert(Clip(a,b,10)&&a.y==-10&&b.y==10);a={0,0};b={0,0};assert(Clip(a,b,10));a={std::numeric_limits<double>::quiet_NaN(),0};assert(!Clip(a,b,10));assert(Bearing({0,1})==90&&Bearing({-1,0})==180&&Heading(-90)==270&&Range({3,4})==5);P route[]={{0,0},{100,0},{100,100}};auto g=Guide(route,3,{30,0});assert(g.valid&&g.turn==1&&g.turnDistance==70&&g.remaining==170);assert(!Guide(route,3,{-100,0}).valid);NRCraftSite::Point poly[]={{0,0},{10,0},{10,10},{0,10}};assert(NRCraftSite::Contains(poly,4,{5,5}));assert(!NRCraftSite::Contains(poly,4,{11,5}));std::cout<<"PASS map bounds, clipping, bearing and range\n";}
