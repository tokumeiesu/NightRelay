#include "../Source/NightRelay/NRPhotogrammetryPolicy.h"
#include <cassert>
using namespace NRPhotogrammetry;
int main(){
 Anchor a[12]={{0,0,.1},{90,0,.13},{180,0,-.1},{0,90,-.08},{90,90,.15},{180,90,.03},{0,180,.07},{90,180,.12},{180,180,1.1},{260,0,1.81},{260,90,-1.2},{260,180,-2.1}};
 const auto fit=AlignOfficialArchive(a,12);assert(fit.verified&&fit.shift==0.&&fit.inliers==8);assert(!AlignLaser(a,12).verified);
 assert(OfficialArchiveFootprint(a,12,5,5));assert(!OfficialArchiveFootprint(a,12,179,180));assert(!OfficialArchiveFootprint(a,12,700,10));
 a[0].shift=1.0;assert(!AlignOfficialArchive(a,12).verified);
}
