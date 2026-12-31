#include "../Source/NightRelay/NRCityAppend.h"
#include <cassert>
#include <string>
#include <vector>
struct Row {std::string id; int height;};
using Rows=std::vector<Row>;
int main(){
 std::vector<int> out;
 auto test=[&](Rows old,Rows next){
  return NRCityAppend::Plan<std::string>(int(old.size()),int(next.size()),[&](int i){return old[i].id;},[&](int i){return next[i].id;},
    [&](int i,int j){return old[i].height==next[j].height;},out);
 };
 assert(test({{"a",3},{"b",4}},{{"b",4},{"new",6},{"a",3}}));
 assert((out==std::vector<int>{1}));
 assert(!test({{"a",3},{"b",4}},{{"b",8},{"new",6},{"a",3}}));
 assert(out.empty());
 assert(!test({{"a",3},{"b",4}},{{"b",4},{"new",6},{"extra",3}}));
 assert(!test({{"a",3},{"b",4}},{{"b",4},{"new",6},{"a",3},{"a",3}}));
 assert(!test({{"a",3},{"a",3}},{{"b",4},{"new",6},{"a",3}}));
 assert(!test({{"a",3}},{{"a",3},{"",5}}));
 assert(!test({},{{"new",6}}));
 assert(!test({{"a",3}},{{"a",3}}));
 assert(!test({{"a",3}},Rows(NRCityAppend::MaxRows+1,{"a",3})));
}
