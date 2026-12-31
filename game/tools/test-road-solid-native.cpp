#include "../Source/NightRelay/NRRoadPaint.h"
#include <algorithm>
#include <cassert>
#include <cmath>
static bool at(const std::vector<NRRoadPaint::Quad>& items,double x) {
   return std::any_of(items.begin(),items.end(),[x](const auto& q){
       return std::min(q[0].xy.x,q[2].xy.x)<=x+1e-5 && std::max(q[0].xy.x,q[2].xy.x)>=x-1e-5;
   });
}
int main(){
   using namespace NRRoadPaint;
   assert(PavementOnly(Type("white-turn-approach","turn:lanes=dedicated")));
   assert(PavementOnly(Type("white-turn-approach","turn:lanes=inferred-existing-width")));
   assert(Type("white-turn-approach","unverified")==Kind::None);
   assert(Type("orange-opposing-deck-layout","lanes=mapped;position=even-model;boundary=opposing;surface=verified-deck")==Kind::OpposingDeck);
   assert(Type("orange-opposing-deck-layout","unverified")==Kind::None);
   auto ground=[](XY,double& z){z=0;return true;};
   std::vector<Quad> solid,broken;
   assert(Drape(Kind::OpposingApprox,{{0,0},{1200,0}},ground,solid));
   for(int x=0;x<=1200;++x)assert(at(solid,double(x)));
   std::vector<Quad> deck;
   assert(Drape(Kind::OpposingDeck,{{0,0},{1200,0}},ground,deck));
   for(int x=0;x<=1200;++x)assert(at(deck,double(x)));
   std::vector<Quad> partly;
   assert(Drape(Kind::OpposingDeck,{{0,0},{1200,0}},[](XY p,double& z){z=0;return p.x>=300.;},partly));
   assert(!at(partly,100)&&at(partly,600)&&at(partly,1200));
   assert(Drape(Kind::LaneApprox,{{0,0},{1200,0}},ground,broken));
   assert(!at(broken,0)&&at(broken,300)&&!at(broken,600)&&at(broken,900)&&!at(broken,1200));
   assert(Drape(Kind::OpposingApprox,{{1200,0},{1215,0}},ground,solid));
   assert(at(solid,1200)&&at(solid,1215));
   assert(!Drape(Kind::OpposingApprox,{{0,0},{1200,0}},[](XY p,double& z){z=0;return p.x<500;},solid));
}
