#include "../Source/NightRelay/NRVehicleLookahead.h"
#include "../Source/NightRelay/NRRealityPolicy.h"
#include "../Source/NightRelay/NRTriangleSample.h"
#include <cassert>
#include <limits>
#include <iostream>
int main(){using namespace NRVehicleLookahead;assert(Distance(1000)==1000);assert(Distance(10000)==3000);assert(Distance(-2)==0);assert(ProbeCount(3000)==6);assert(ProbeCount(501)==2);assert(ProbeCount(0)==0);assert(Distance(std::numeric_limits<double>::quiet_NaN())==0);assert(Compatible(35,100,.9));assert(!Compatible(36,100,.9));assert(!Compatible(0,100,.5));assert(NRReality::Select(60.17,24.94)==NRReality::Source::Helsinki);assert(NRReality::Select(45.78,3.09)==NRReality::Source::Clermont);assert(NRReality::Select(44.923,2.437)==NRReality::Source::Aurillac);assert(NRReality::Select(45.54,3.25)==NRReality::Source::Issoire);using NRTriangleSample::Verify;assert(Verify({0,0,0},{1,0,1},{0,1,0},{.2,.2,.2},.2));assert(!Verify({0,0,0},{1,0,1},{0,1,0},{.8,.8,.8},.8));assert(!Verify({0,0,0},{1,0,1},{2,0,2},{.2,0,.2},.2));assert(!Verify({0,0,0},{1,0,1},{0,1,0},{.2,.2,.4},.2));std::cout<<"PASS velocity lookahead / slope rejection / Helsinki selection\n";}
