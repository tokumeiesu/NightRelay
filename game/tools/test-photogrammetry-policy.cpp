#include "../Source/NightRelay/NRPhotogrammetryPolicy.h"
#include "../Source/NightRelay/NRSHA256.h"
#include <cassert>
#include <string>
#include <limits>
#include <iostream>
int main(){
 using namespace NRPhotogrammetry;
 assert(Vertex({0,1,27})&&!Vertex({-.001,.5,27})&&!Vertex({.5,.5,19000}));
 assert(Byte(255)&&!Byte(4.1)&&!Byte(-1));
 double clear[3]={.1,.1,.1},slope[3]={.12,3.2,5.1};
 assert(Accept({0,0,0},{6,0,.11},{0,4,.4},clear));
 assert(Accept({0,0,0},{6,0,0},{0,0,8},slope)); // preserve genuine vertical faces
 assert(!Accept({0,0,0},{55,0,0},{0,.1,.2},clear));
 assert(!Accept({0,0,0},{1,1,1},{2,2,2},clear));
 double below[3]={.1,-.8,.1};assert(!Accept({0,0,0},{1,0,.2},{0,1,.2},below));
 double floating[3]={.1,40.,.1};assert(!Accept({0,0,0},{1,0,.2},{0,1,.2},floating));
 Anchor ties[]={{0,0,-31.9},{24,0,-32.1},{0,26,-32.},{24,26,-32.},{12,13,-51.}};
 auto a=Align(false,ties,5);assert(a.verified&&std::abs(a.shift+32.)<.01);
 assert(!Align(false,ties,3).verified&&Align(true,nullptr,0).verified);
 Anchor straight[]={{0,0,-32.},{24,0,-32.},{14,0,-32.},{10,0,-32.}};
 assert(!Align(false,straight,4).verified);
 ties[3].shift=200.;assert(!Align(false,ties,5).verified);
 Anchor local[]={{0,0,.31},{31,0,.30},{0,34,.34},{31,34,.28},{15,18,.32}};
 const auto noShift=AlignLocalOrthometric(true,local,5);
 assert(noShift.verified&&noShift.shift==0&&noShift.median>.25);
 assert(!AlignLocalOrthometric(false,local,5).verified);
 assert(AlignMixedRegionalVisual(local,5).verified);
 assert(!AlignMixedRegionalVisual(straight,4).verified);
 local[0].shift+=8.; assert(!AlignMixedRegionalVisual(local,5).verified); local[0].shift-=8.;
 assert(LocalVisualProof(10,7,2.42,3.027,1.53,.655));
 assert(!LocalGroundProof(10,7,2.42,3.027,1.53,.655));
 assert(!LocalVisualProof(10,7,2.42,3.027,1.53,1.5));
 assert(VisualPlacement(10,-22.3074,4.2873,22.3074));
 assert(!VisualPlacement(10,-22.3074,4.2873,32.3074));
 for(auto& a:local)a.shift+=2.2;
 assert(!AlignLocalOrthometric(true,local,5).verified);
 assert(LocalGroundProof(12,4,.7,1.95,1.51,.51));
 assert(!LocalGroundProof(12,4,.76,1.95,1.51,.51)&&!LocalGroundProof(12,4,.7,2.01,1.51,.51));
 const Coord ring[3]={{.15,.16,0},{.17,.16,0},{.16,.19,1.}};
 assert(Intersects(Box(ring),{.14,.15,.20,.20})&&!Intersects(Box(ring),{.2,.2,.3,.3}));
 assert(Quota(55)==12&&Quota(25)==24&&Quota(17)==48&&UploadFaces*MaxUploads==MaxFaces&&MaxSections==128);
 assert(AtlasShape(1600,1000)&&AtlasShape(1000,1600)&&!AtlasShape(1600,1600)&&!AtlasShape(1601,20)&&!AtlasShape(-1,3));
 assert(AtlasSlot(0)==0&&AtlasSlot(1)==1&&AtlasSlot(2)==2&&AtlasSlot(3)==-1&&AtlasSlot(.7)==-1);
 const UV uv[3]={{.05,.05},{.12,.05},{.06,.11}},line[3]={{.1,.1},{.2,.2},{.3,.3}},bad[3]={{.05,.05},{.12,.05},{-1,.11}};
 assert(TextureFace(uv)&&!TextureFace(line)&&!TextureFace(bad));
 const Point panel[3]={{.1,-.21,1.0},{.9,-.14,1.0},{.92,-.11,2.0}};
 const Point e0{0,0,0},e1{2,0,0};
 const auto wall=AlignFacade(panel,e0,e1,3,1.);
 assert(wall.aligned&&std::abs(wall.vertices[0].y+.015)<1e-10&&wall.vertices[2].z==2.);
 assert(!AlignFacade(panel,e0,e1,1.9,1.).aligned);
 assert(!AlignFacade(panel,{0,.3,0},{2,.3,0},3,1.).aligned);
 assert(!AlignFacade(panel,{.5,0,0},e1,3,1.).aligned);
 const Point roof[3]={{.1,-.21,1.0},{.9,-.14,1.0},{.92,-.43,1.0}};
 assert(!AlignFacade(roof,e0,e1,3,1.).aligned);
 std::array<std::uint8_t,128> mask{};mask.fill(255);assert(OpaqueFace(uv,32,32,mask.data(),int(mask.size())));
 mask[4]=0;assert(!OpaqueFace(uv,32,32,mask.data(),int(mask.size())));
 assert(!OpaqueFace(uv,32,32,mask.data(),1));
 auto check=[](const std::string& bytes,const char* hash){return NRSHA256::Matches(NRSHA256::Hash(reinterpret_cast<const std::uint8_t*>(bytes.data()),bytes.size()),hash,64);};
 assert(check("","e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
 assert(check("abc","ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
 assert(check("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq","248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
 assert(check(std::string(1000000,'a'),"cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
 assert(!check("abc!","ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
 std::cout<<"PASS photogrammetry bounds, plausible surface/vertical face, protected footprint, native frame quota and 4 point robust datum alignment\n";
}
