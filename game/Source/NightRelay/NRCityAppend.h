#pragma once
#include <map>
#include <set>
#include <vector>
#include <utility>

// This policy never merges divergent geometry/authority, never drops old
// rows and never guesses identities. Keep resident proxy/appearance actors
// only when every old verified source row belongs to the new snapshot.
namespace NRCityAppend {
constexpr int MaxRows=2400;
template<class Key,class OldKey,class NewKey,class Exact>
bool Plan(int oldCount,int newCount,OldKey oldKey,NewKey newKey,Exact exact,std::vector<int>& additions){
    additions.clear();
    if(oldCount<=0||newCount<=oldCount||newCount>MaxRows)return false;
    std::map<Key,int> old;
    for(int i=0;i<oldCount;++i){
        auto k=oldKey(i);
        if(k.empty()||!old.emplace(k,i).second)return false;
    }
    std::set<Key> seen;
    std::vector<int> staged;
    for(int i=0;i<newCount;++i){
        auto k=newKey(i);
        if(k.empty()||!seen.insert(k).second)return false;
        const auto found=old.find(k);
        if(found==old.end()){staged.push_back(i);continue;}
        if(!exact(found->second,i))return false;
        old.erase(found);
    }
    if(!old.empty()||staged.empty())return false;
    additions=std::move(staged);
    return true;
}
}
