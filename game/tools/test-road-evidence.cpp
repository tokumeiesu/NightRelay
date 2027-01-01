#include "../Source/NightRelay/NRRoadEvidence.h"
#include <cassert>
#include <map>
using namespace NRRoadEvidence;
using Rows=std::map<int,Row>;
int main(){
 const Row mapped{11.5,1,4,0}, corrected{15.2,1,4,0}, survey{11.5,2,4,0};
 assert(CanReplace(true,true,true,Rows{{1,mapped}},Rows{{1,corrected}}));
 assert(CanReplace(true,true,true,Rows{{1,mapped}},Rows{{1,Row{11.5,1,5,0}}}));
 assert(CanReplace(true,true,true,Rows{{1,Row{11.5,1,4,1}}},Rows{{1,Row{11.5,1,4,-1}}}));
 assert(!CanReplace(true,true,true,Rows{{1,mapped}},Rows{{1,mapped}}));
 assert(!CanReplace(true,true,true,Rows{{1,mapped}},Rows{{1,Row{11.52,1,4,0}}}));
 assert(!CanReplace(true,true,true,Rows{{1,survey}},Rows{{1,corrected}}));
 assert(!CanReplace(true,true,true,Rows{{1,mapped}},Rows{{1,Row{15.2,0,4,0}}}));
 assert(!CanReplace(true,true,true,Rows{{1,mapped}},Rows{{1,Row{15.2,1,0,0}}}));
 assert(!CanReplace(false,true,true,Rows{{1,mapped}},Rows{{1,corrected}}));
 assert(!CanReplace(true,false,true,Rows{{1,mapped}},Rows{{1,corrected}}));
 assert(!CanReplace(true,true,false,Rows{{1,mapped}},Rows{{1,corrected}}));
 assert(!CanReplace(true,true,true,Rows{{1,mapped},{2,survey}},Rows{{1,corrected},{3,survey}}));
 assert(CanReplace(true,true,true,Rows{{1,mapped}},Rows{{1,mapped},{2,survey}}));
}
