#include "../Source/NightRelay/NRWarpDiagnosticIdentity.h"
#include <cassert>
#include <cstdint>
#include <string>
#include <string_view>

using V=std::string_view;
bool same(V a,V b){return NRWarpDiagnosticIdentity::same(a,b,V("\"runtimeWarnings\""));}
int main(){
 const V untouched=R"({"terrain":[5,4],"roads":[[0,1]],"water":{"datum":"JGD"},"runtimeWarnings":[],"lat":35})";
 assert(same(untouched,R"({"terrain":[5,4],"roads":[[0,1]],"water":{"datum":"JGD"},"runtimeWarnings":["a,]x","\\"],"lat":35})"));
 assert(same(untouched,R"({"runtimeWarnings":["prefix"],"terrain":[5,4],"roads":[[0,1]],"water":{"datum":"JGD"},"lat":35})"));
 assert(same(untouched,R"({"terrain":[5,4],"roads":[[0,1]],"water":{"datum":"JGD"},"lat":35})"));
 assert(!same(untouched,R"({"terrain":[5.1,4],"roads":[[0,1]],"water":{"datum":"JGD"},"runtimeWarnings":[],"lat":35})"));
 assert(!same(untouched,R"({"terrain":[5,4],"roads":[[1,0]],"water":{"datum":"JGD"},"runtimeWarnings":[],"lat":35})"));
 assert(!same(untouched,R"({"terrain":[5,4],"roads":[[0,1]],"water":{"datum":"other"},"runtimeWarnings":[],"lat":35})"));
 assert(!same(untouched,R"({"terrain":[5,4],"roads":[[0,1]],"water":{"datum":"JGD"},"runtimeWarnings":[],"lat":36})"));
 assert(!same(untouched,R"({"terrain":[5,4],"roads":[[0,1]],"water":{"datum":"JGD","runtimeWarnings":[1]},"runtimeWarnings":[],"lat":35})"));
 assert(!same(untouched,R"({"terrain":[5,4],"roads":[[0,1]],"water":{"datum":"JGD"},"runtimeWarnings":[],"lat":35,"runtimeWarnings":["duplicate"]})"));
 assert(!same(untouched,R"({"terrain":[5,4],"roads":[[0,1]],"water":{"datum":"JGD"},"runtimeWarnings":5,"lat":35})"));
 assert(!same(R"({"x":{"runtimeWarnings":["a"]}})",R"({"x":{"runtimeWarnings":["b"]}})"));
 assert(same(R"({"runtimeWarnings":[1]})",R"({})"));
 assert(!same(R"({"runtimeWarnings":[1])",R"({})"));
 const std::wstring_view k=L"\"runtimeWarnings\"";
 assert(NRWarpDiagnosticIdentity::same(std::wstring_view(L"{\"a\":0,\"runtimeWarnings\":[\"x\"]}"),std::wstring_view(L"{\"a\":0}"),k));
}
