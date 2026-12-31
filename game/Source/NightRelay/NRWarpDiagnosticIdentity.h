#pragma once
#include <cstddef>
#include <string_view>

// The caller still parses and validates the complete candidate JSON first.
// This comparison ignores one literal top-level array field only; formatting
// and every other token must match the active loaded file.
namespace NRWarpDiagnosticIdentity {
struct Range {std::size_t begin=0,end=0;bool valid=true;};
template<class C>
bool whitespace(C c){return c==C(' ')||c==C('\r')||c==C('\n')||c==C('\t');}
template<class C>
std::size_t quoted(std::basic_string_view<C> s,std::size_t i){
 for(++i;i<s.size();++i){
  if(s[i]==C('\\')){if(++i>=s.size())return s.size();}
  else if(s[i]==C('"'))return i;
 }
 return s.size();
}
template<class C>
Range diagnostic(std::basic_string_view<C> s,std::basic_string_view<C> field){
 auto nonspace=[&](std::size_t i){while(i<s.size()&&whitespace(s[i]))++i;return i;};
 const auto start=nonspace(0);if(start==s.size()||s[start]!=C('{'))return {0,0,false};
 Range found;int depth=1;bool key=true;std::size_t delimiter=start;
 for(std::size_t i=start+1;i<s.size();++i){
  const C c=s[i];
  if(c==C('"')){
   const auto last=quoted(s,i);if(last==s.size())return {0,0,false};
   if(depth==1&&key&&s.substr(i,last-i+1)==field){
    if(found.end>found.begin)return {0,0,false};
    const auto colon=nonspace(last+1);
    if(colon==s.size()||s[colon]!=C(':'))return {0,0,false};
    const auto open=nonspace(colon+1);
    if(open==s.size()||s[open]!=C('['))return {0,0,false};
    int nested=1;std::size_t end=open+1;
    for(;end<s.size()&&nested;++end){
     if(s[end]==C('"')){end=quoted(s,end);if(end==s.size())return {0,0,false};}
     else if(s[end]==C('[')||s[end]==C('{'))++nested;
     else if(s[end]==C(']')||s[end]==C('}'))--nested;
    }
    if(nested)return {0,0,false};
    const auto after=nonspace(end);
    if(after==s.size()||(s[after]!=C(',')&&s[after]!=C('}')))return {0,0,false};
    if(delimiter==start)found={i,s[after]==C(',')?after+1:end,true};
    else found={delimiter,end,true};
    i=end-1;key=false;continue;
   }
   if(depth==1)key=false;
   i=last;continue;
  }
  if(c==C('{')||c==C('[')){++depth;key=false;}
  else if(c==C('}')||c==C(']')){
   if(--depth==0)return c==C('}')&&nonspace(i+1)==s.size()?found:Range{0,0,false};
  }else if(c==C(',')&&depth==1){delimiter=i;key=true;}
 }
 return {0,0,false};
}
template<class C>
bool same(std::basic_string_view<C> a,std::basic_string_view<C> b,std::basic_string_view<C> field){
 const auto x=diagnostic(a,field),y=diagnostic(b,field);
 if(!x.valid||!y.valid)return false;
 // At most two slices per input. Fast path needs just two native comparisons.
 if(x.begin==y.begin&&a.size()-x.end==b.size()-y.end)
   return a.substr(0,x.begin)==b.substr(0,y.begin)&&a.substr(x.end)==b.substr(y.end);
 // The optional diagnostic can move or be absent. Walk the smaller number of
 // contiguous chunks rather than allocating or copying complete region JSON.
 std::size_t i=0,j=0;
 while(true){
  if(i==x.begin&&x.end>x.begin)i=x.end;
  if(j==y.begin&&y.end>y.begin)j=y.end;
  if(i==a.size()||j==b.size())return i==a.size()&&j==b.size();
  const auto left=(i<x.begin?x.begin:a.size())-i,right=(j<y.begin?y.begin:b.size())-j;
  const auto step=left<right?left:right;
  if(a.substr(i,step)!=b.substr(j,step))return false;
  i+=step;j+=step;
 }
}
}
