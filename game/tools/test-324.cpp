#include "../Source/NightRelay/NRPathMath.h"
#include <cassert>
#include <cmath>
int main(){using namespace NRPathMath;assert(Steering({1,0},{1,1})>0);assert(Steering({1,0},{1,-1})<0);assert(Steering({1,0},{1,0})==0);assert(CornerSpeed({0,0},{1,0},{2,0},3)==3);assert(CornerSpeed({0,0},{1,0},{1,1},3)==1.5);assert(NearMode(false,80));assert(!NearMode(false,81));assert(NearMode(true,110));assert(!NearMode(true,121));}
