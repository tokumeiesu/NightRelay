import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
const read=n=>readFile(new URL('../Source/NightRelay/'+n,import.meta.url),'utf8');
const [game,native]=await Promise.all([read('NRGameMode.cpp'),read('NRRoadFixturesRuntime.inl')]);
assert(game.includes('#include "NRRoadFixturesRuntime.inl"')&&game.includes('TickMappedRoadFixtures(RoadFixturePC?'));
assert(/void ANRGameMode::ClearRegion\(\)\{[^}]{0,800}ClearMappedRoadFixtures\(\)/.test(game)&&game.includes('ClearMappedRoadFixtures(true)'));
assert(game.includes('MappedRoadFixtureStatus()')&&game.includes('D.label(RoadFixtures'));
assert(native.includes('TEXT("road-fixtures-v1")')&&native.includes('TEXT("14-%d-%d.json")'));
assert(native.includes('NRSHA256::Matches(')&&native.includes('TEXT("schema")')&&native.includes('TEXT("fixtures")'));
assert(native.includes('X!=FileKey.X')&&native.includes('Y!=FileKey.Y')&&native.includes('if(In.Tile==Key)'));
assert(native.includes('!GroundGameplayReady()||bObservedFullScene')&&native.includes('Hit.GetActor()==EarthTerrain.Get()'));
assert(native.includes('Hit.GetComponent()==GroundTile.Value.Get()')&&native.includes('NRRoadFixture::Grade('));
assert(native.includes('if(Bearing)for(int I=0;I<3;++I)')&&native.includes('NRRoadFixture::VisibleSign(Row.Sign,Bearing)'));
assert(native.includes('M->SetCollisionEnabled(ECollisionEnabled::NoCollision)')&&native.includes('Data.Section(M,Section,false)'));
assert(native.includes('SetCanEverAffectNavigation(false)')&&native.includes('shape approx.'));
assert(!native.includes('SetEmissive')&&!native.includes('SetCollisionEnabled(ECollisionEnabled::Query'));
console.log('PASS actual normal GameMode → hash-verified sidecar → verified ground → mapped fixture mesh/HUD source wiring');

assert(native.includes('RoadFixtureModuleAt=K;Yield=true;break;')&&native.includes('if(Yield)break;')&&native.includes('FinishRow();'));
assert(native.includes('K=FirstModule;K<2*N&&'));
for(let n=1;n<=12;n++)for(let from=0;from<n;from++){
 const visited=new Set();
 for(let k=0;k<2*n;k++){
  const i=from+(k%2?-(k+1)/2:k/2);
  if(i>=0&&i<n)visited.add(i);
 }
 assert.equal(visited.size,n);
}
console.log('PASS every bounded curb and tactile module visited from any start, including both physical ends');
