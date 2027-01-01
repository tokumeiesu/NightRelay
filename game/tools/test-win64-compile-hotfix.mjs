// Compile fragments extracted from the actual photograph build function.
// This exercises the real bounds math without requiring Unreal headers.
import assert from 'node:assert/strict';
import {mkdtemp,readFile,writeFile,rm} from 'node:fs/promises';
import {execFileSync,spawnSync} from 'node:child_process';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {fileURLToPath} from 'node:url';

const installed=fileURLToPath(new URL('../Source/NightRelay/',import.meta.url));
const compiler=process.env.NR_TEST_CXX??'g++';
async function candidate(folder,part){
 const game=await readFile(resolve(folder,'NRGameMode.cpp'),'utf8');
 const batch=game.slice(game.indexOf('void ANRGameMode::BuildPhotogrammetryBatch'),
  game.indexOf('void ANRGameMode::BuildCompositeBatch'));
 let use;
 if(part==='bounds'){
  const start=batch.indexOf('const FVector Mid=(T.P[0]+T.P[1]+T.P[2])/3.;'),end=batch.indexOf('if(B.ObservedRoof',start);
  const block=batch.slice(start,end),decl=block.match(/^\s*const auto \w+=NRPhotogrammetry::Box\(Q\);$/m)?.[0]??'';
  const guard=block.match(/^\s*if\(!NRPhotogrammetry::Intersects\(B\.Bounds,\w+\)\|\|B\.Side==0\.\)continue;$/m)?.[0];
  assert(guard);
  use='const NRPhotogrammetry::Coord Q[]={{.06,.08,27.},{.13,.08,29.},{.06,.16,28.}};'+
   'struct Block{NRPhotogrammetry::Bounds Bounds;double Side;};const Block cases[]={{{.08,.09,.14,.15},1.},{{.3,.3,.4,.4},1.},{{.06,.08,.12,.13},0.}};int hits=0;'+
   decl+'\nfor(const auto& B:cases){'+guard+'\n++hits;}\nassert(hits==1);';
 }else{
  const anchor=batch.indexOf('HiZ-LoZ<=FMath::Min(Height*50.,1000.)'),tail=batch.slice(anchor,anchor+600);
  const line=tail.match(/const FString (\w+)=RegionalBuildingKey\(SourceRing,Height,Provenance\);/);assert(line);
  use='const int SourceRing=0,Provenance=0;const double Height=10.;\n'+line[0]+'\nassert('+line[1]+'==42);';
 }
 return '#include "NRPhotogrammetryPolicy.h"\n#include <cassert>\nusing FString=int;\n'+
  'struct T{static int RegionalBuildingKey(int,double,int){return 42;}void probe(int Key){ { '+use+
  '} assert(Key==99);}};int main(){T t;t.probe(99);}';
}

const root=await mkdtemp(resolve(tmpdir(),'nr-compile-401-'));
try{
 for(const part of ['bounds','key']){
  const path=resolve(root,part+'.cc'),bin=resolve(root,part);
  const flags=['-std=c++17','-Werror=shadow','-I',installed,path,'-o',bin];
  if(process.argv[2]){
   await writeFile(path,await candidate(resolve(process.argv[2]),part));
   const failed=spawnSync(compiler,flags,{encoding:'utf8'});
   assert(failed.status!==null&&failed.status!==0,part+' old source should fail');
   assert.match(failed.stderr,part==='key'?/shadow/i:/not declared/i,part);
  }
  await writeFile(path,await candidate(installed,part));
  execFileSync(compiler,flags,{stdio:'pipe'});
  execFileSync(bin,{stdio:'pipe'});
  console.log('PASS actual C++ photogrammetry fragment:',part);
 }
}finally{await rm(root,{recursive:true,force:true});}
