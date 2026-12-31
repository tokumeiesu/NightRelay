#include "../Source/NightRelay/NRTrafficMath.h"
#include <cassert>
#include <iostream>
int main(){double p=0,v=0;for(int i=0;i<1000;i++)p+=NRTrafficMath::Advance(v,95-p,20./3.6,.1);assert(p<=95.000001&&p>94.9&&v<.01);assert(NRTrafficMath::StopSpeed(-1,10)==0);assert(NRTrafficMath::Advance(v,10,5,1)==0);std::cout<<"PASS fixed step stopping envelope\n";}
