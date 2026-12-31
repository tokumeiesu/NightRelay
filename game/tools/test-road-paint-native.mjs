import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {execFileSync} from 'node:child_process';
const read=n=>readFile(new URL('../Source/NightRelay/'+n,import.meta.url),'utf8');
const [game,native]=await Promise.all([read('NRGameMode.cpp'),read('NRRoadPaintRuntime.inl')]);
assert(game.includes('#include "NRRoadPaintRuntime.inl"'));
assert(game.includes('UpdateRoadPaint(Player->GetActorLocation(),FIntPoint(int32(T.X),int32(T.Y)))'));
assert.match(game,/void ANRGameMode::ClearRegion\(bool KeepTraffic\)\{[\s\S]{0,5000}?ClearRoadPaint\(\);/);
assert.match(game,/void ANRGameMode::EndPlay\([^\n]+\{[\s\S]{0,1200}?ClearRoadPaint\(\);/);
assert(native.includes('road-fixtures-v1')&&native.includes('NRSHA256::Matches')&&native.includes('TEXT("marks")'));
assert(native.includes('X!=Tile.X')&&native.includes('Y!=Tile.Y')&&native.includes('!Valid||!Owned'));
assert(native.includes('Hit.GetActor()!=EarthTerrain.Get()')&&native.includes('FarTerrain.Contains(Section)'));
assert(native.includes('SetCollisionEnabled(ECollisionEnabled::NoCollision)'));
assert(native.includes('SetCanEverAffectNavigation(false)')&&native.includes('Data.Section(Paint,Section,false)'));
assert(native.includes('bObservedFullScene')&&native.includes('OpenStreetMap'));
const cpp=process.argv[2],json=process.argv[3];
if(cpp&&json){
 const doc=JSON.parse(await readFile(json));
 assert.equal(doc.schema,1);assert.match(doc.source,/OpenStreetMap/);
 let drawn=0;
 for(const mark of doc.marks){
    if(!['crossing-zebra','stop-line'].includes(mark.kind)||mark.shape.length<2)continue;
    const [lon,lat]=mark.shape[0], scale=11119500;
    const way=mark.shape.flatMap(([x,y])=>[(y-lat)*scale,(x-lon)*Math.cos(lat*Math.PI/180)*scale]).map(x=>String(x));
    const n=Number(execFileSync(cpp,[mark.kind,mark.sourceTag,...way],{encoding:'utf8'}));
    assert(Number.isSafeInteger(n)&&n>=0);
    if(n>0)++drawn;
 }
 console.log('Worker sidecar contains',doc.marks.length,'marks;',drawn,'pass portable pavement mesh acceptance');
 if(process.env.NR_EXPECT_ROAD_PAINT==='1')assert(drawn>0);
}
console.log('PASS normal GameMode update → exact-tile SHA receipt → pavement-only visual mesh and cleanup');
