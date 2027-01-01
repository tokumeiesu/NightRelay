import assert from 'node:assert/strict';
import {mkdtemp,readFile,writeFile,readdir,mkdir} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {sceneDetailGeneration,upgradeRegion,upgradeActiveScene} from './scene-cache-upgrade.mjs';
const tile={z:14,x:8400,y:5460}, roads=[
 {a:[-100,0],b:[0,0],width:6,class:'residential'},
 {a:[0,0],b:[100,0],width:6,class:'residential'},
 {a:[0,0],b:[0,100],width:6,class:'residential'},
];
const region={schema:1,tile,lat:2,lon:3,size:2000,window:{width:1,tiles:[{...tile,ix:0,iy:0}]},
 terrain:{n:2,heights:[11,12,13,14]},roads,buildings:[{id:'retained'}]};
const result=upgradeRegion(region,tile);
assert.equal(result.sceneDetailGeneration,sceneDetailGeneration);
assert.equal(result.terrain,region.terrain);
assert.equal(result.buildings,region.buildings);
assert.equal(result.lat,region.lat);
assert.equal(result.lon,region.lon);
assert.ok(result.roads.some(r=>r.apronA||r.apronB));
assert.ok(!roads.some(r=>r.apronA||r.apronB));
const profiled={...region,roads:[{...roads[0],structure:'tunnel',tunnelGroup:'registered-pieces'}]};
assert.deepEqual(upgradeRegion(profiled,tile).roads,profiled.roads);
assert.throws(()=>upgradeRegion(result,tile),/current/);
assert.throws(()=>upgradeRegion(region,{...tile,x:8401}),/invalid/);
assert.throws(()=>upgradeRegion({...region,measuredLocalGeo:{}},tile),/Registered/);
assert.throws(()=>upgradeRegion({...region,terrain:{...region.terrain,conditioning:{version:1}}},tile),/Obsolete/);
const root=await mkdtemp(resolve(tmpdir(),'nr-scene-upgrade-')),old=JSON.stringify(region),base=resolve(root,'region.json');
await mkdir(resolve(root,'runtime'));await writeFile(base,old);
const out=resolve(root,'runtime','candidate.json');await upgradeActiveScene(root,tile,out);
assert.equal(await readFile(base,'utf8'),old);
assert.deepEqual(JSON.parse(await readFile(out,'utf8')),result);
const names=await readdir(resolve(root,'scene-cache-history'));assert.equal(names.length,1);
assert.equal(await readFile(resolve(root,'scene-cache-history',names[0]),'utf8'),old);
console.log('PASS offline cached scene upgrade, road apron, no terrain/building mutation, idempotence, prior profiles, archive, survey/obsolete/wrong-area rejection');
