import assert from 'node:assert/strict';
import {mkdtemp,readFile,rm,writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {execFileSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';
const include=fileURLToPath(new URL('../Source/NightRelay/',import.meta.url));
const source=async f=>(await readFile(join(include,f),'utf8')).split(/\r?\n/);
const paint=await source('NRRoadPaintRuntime.inl'),fixtures=await source('NRRoadFixturesRuntime.inl');
const select=(s,rx,n)=>{
  const lines=s.filter(l=>rx.test(l));
  assert.equal(lines.length,n);
  return lines.join('\n');
};
const pCleanup=select(paint,/auto\* Paint=RoadPaintSurface.Get\(\).*GetOwner\(\)/,2);
const fCleanup=select(fixtures,/auto\* M=RoadFixtureLive.Get\(\).*auto\* FixtureActor=/,1);
const fLambda=select(fixtures,/if\(auto\* M=Slot.Get\(\)\).*GetOwner\(\)/,1);
const fDatum=select(fixtures,/const double (?:ReceiptCenterLongitude|ActiveCenterLongitude)=/,2);
const geo=select(paint,/const auto M=NRWorldContext::WebMercator14\(Lat,Lon\);/,1);
assert(!paint.some(l=>/\bMercator\s*\(/.test(l)));
assert(!fixtures.some(l=>/\b(?:CenterLon|Owner)\b/.test(l)));
// Compile the actual offending statements in the relevant inherited class
// scopes and before any unrelated Unreal .cpp projection declaration. The
// stand-in only models fields/getters, not Unreal's build or ABI.
const stub=`#include "NRWorldContextPolicy.h"
using int32=int; struct IntPoint {int X,Y;};
struct MeshActor { void Destroy(){} };
struct Mesh { MeshActor* GetOwner(){ return nullptr; } };
struct SlotType { Mesh* Get(){return nullptr;} void Reset(){} };
struct GameModeBase { MeshActor* Owner=nullptr; };
struct GameMode : GameModeBase {
 double CenterLon=0.; SlotType RoadPaintSurface,RoadFixtureLive;
 void ClearPaint(){${pCleanup}}
 void ClearFixtures(){ auto cleanup=[](SlotType& Slot){${fLambda}};cleanup(RoadFixtureLive); ${fCleanup} }
 int Apply(double Lat,double Lon,IntPoint Key){
    ${fDatum}
    ${geo}
    return int(M.x+M.y+ReceiptCenterLongitude+ActiveCenterLongitude);
 }
};
int main(){GameMode g;g.ClearPaint();g.ClearFixtures();return g.Apply(0,0,{8192,8192})<0;}
`;
const dir=await mkdtemp(join(tmpdir(),'nr-road-shadow-'));
try{
  const cpp=join(dir,'probe.cpp'),exe=join(dir,'probe');
  await writeFile(cpp,stub);
  execFileSync(process.env.CXX??'c++',['-std=c++17','-Wshadow','-Werror=shadow','-I',include,cpp,'-o',exe],{stdio:'inherit'});
  execFileSync(exe,[],{stdio:'inherit'});
  console.log('PASS extracted game-mode road statements compile before global projection and with inherited shadow warnings as errors');
}finally{await rm(dir,{force:true,recursive:true});}
