#include "../Source/NightRelay/NRPathMath.h"
#include <cassert>
#include <iostream>
int main(){using namespace NRPathMath;Point p[]={{0,0},{100,0},{100,100}};auto a=Project(p,3,{100,40});assert(a.Along==140&&a.Total==200&&a.Error==0&&a.Segment==2);auto b=Project(p,3,{20,5});assert(b.Along==20&&b.Error==5);assert(NearMode(false,80)&&!NearMode(false,90)&&NearMode(true,90)&&!NearMode(true,121));std::cout<<"PASS Mass/Chaos route projection and hysteresis\n";}
