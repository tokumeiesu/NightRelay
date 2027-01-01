#include <cassert>
#include <limits>
#include <iostream>
#include "../Source/NightRelay/NRPhotogrammetryPolicy.h"
using namespace NRPhotogrammetry;
int main(){
 const Anchor a[]={{0,0,-32.43},{20,1,-32.39},{2,26,-32.45},{18,26,-32.41},{27,15,-32.42}};
 const auto verified=AlignLaser(a,5);assert(verified.verified&&std::abs(verified.shift+32.42)<.02);
 assert(!AlignLaser(a,3).verified);
 const Anchor phantom[]={{0,0,-20.},{24,2,-21.},{2,25,-32.},{22,26,-28.}};
 assert(!AlignLaser(phantom,4).verified);
 const Anchor extreme[]={{0,0,-80.},{24,2,-80.},{2,25,-80.},{22,26,-80.}};
 assert(!AlignLaser(extreme,4).verified);
 assert(LaserProof(2899,101,12,3000,12));assert(!LaserProof(2899,102,12,3000,12));
 assert(!LaserProof(2899,101,12,3000,3));assert(!LaserProof(0,60,12,60,12));
 assert(!LaserProof(NAN,101,12,3000,12));assert(!LaserProof(2899,100.5,12,3000,12));
 std::cout<<"PASS verified surveyed points require native live ground alignment and complete finite mesh/anchor proof\n";
}
