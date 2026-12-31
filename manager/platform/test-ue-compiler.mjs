import assert from 'node:assert/strict';
import {mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {spawnSync} from 'node:child_process';
import {tmpdir} from 'node:os';
import {join} from 'node:path';

// Compile the actual source statement against both API shapes. This is a
// focused C++ regression fixture, not a claim of a full Unreal build.
const cpp=readFileSync(new URL('../../game/Source/NightRelay/NRGameMode.cpp',import.meta.url),'utf8');
const section=cpp.match(/auto\* TrafficPC=GetWorld\(\)->GetFirstPlayerController\(\);([\s\S]*?)\bif\(Player\)\{/);
assert(section,'Traffic Tick player acquisition missing');
const actual=section[1].replace(/\/\/[^\r\n]*/g,'').trim();
assert.match(actual,/^APawn\* Player=TrafficPC\?static_cast<APawn\*>\(TrafficPC->GetPawn\(\)\):nullptr;$/);
assert.doesNotMatch(section[1],/auto\s*\*\s+Player\s*=\s*TrafficPC\?/);
const previous='auto* Player=TrafficPC?TrafficPC->GetPawn():nullptr;';
const home=mkdtempSync(join(tmpdir(),'nr-ue-pointer-'));
const compilers=process.platform==='win32'?
 [[process.env.CXX,false],['cl.exe',true],['clang++.exe',false],['g++.exe',false]]:
 [[process.env.CXX,false],['g++',false],['clang++',false],['c++',false]];
function fixture(statement,api){return `
struct APawn {};
template<typename T> struct ObjectPtr {
 T* raw;
 constexpr ObjectPtr(decltype(nullptr)):raw(nullptr){}
 constexpr ObjectPtr(T* p):raw(p){}
 constexpr operator T*() const {return raw;}
};
struct Controller {
 APawn* raw;
 constexpr ${api} GetPawn() const{return raw;}
};
constexpr APawn* selected(const Controller* TrafficPC) {
 ${statement}
 return Player;
}
static_assert(selected(nullptr)==nullptr);
constexpr Controller empty{nullptr};
static_assert(selected(&empty)==nullptr);
APawn expected;
constexpr Controller present{&expected};
static_assert(selected(&present)==&expected);
int main(){return selected(&present)==&expected?0:1;}
`;}
function compile(bin,msvc,statement,api){
 const input=join(home,'test.cpp'),object=join(home,'test.obj');
 writeFileSync(input,fixture(statement,api));
 return spawnSync(bin,msvc?['/nologo','/std:c++20','/c',input,'/Fo'+object]:
 ['-std=c++20','-fsyntax-only','-x','c++',input],{encoding:'utf8',cwd:home,timeout:15000,windowsHide:true});
}
try{
 let selectedCompiler;
 for(const [bin,msvc] of compilers){
  if(!bin)continue;
  const signal=compile(bin,msvc,previous,'APawn*');
  if(signal.status===0){selectedCompiler=[bin,msvc];break;}
 }
 if(!selectedCompiler){
  console.log('SKIP pointer compilation: no available C++20 compiler (production source guard passed)');
 }else{
  const [bin,msvc]=selectedCompiler;
  const rejected=compile(bin,msvc,previous,'ObjectPtr<APawn>');
  assert.notEqual(rejected.status,0,'old auto* should fail with a wrapper-returning GetPawn');
  assert(rejected.stderr||rejected.stdout);
  for(const api of ['APawn*','ObjectPtr<APawn>']){
   const fixed=compile(bin,msvc,actual,api);
   assert.equal(fixed.status,0,`${api}: ${fixed.stderr||fixed.stdout}`);
  }
  console.log('PASS old derived auto* fails with wrapped GetPawn; actual repaired source compiles for both API variants and null controllers/pawns');
 }
}finally{rmSync(home,{recursive:true,force:true});}
