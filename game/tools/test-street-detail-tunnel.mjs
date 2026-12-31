
import assert from 'node:assert/strict';
import {normalizeRoadFixtures,bbox} from './road-fixtures.mjs';
import {examineRoadTunnels} from './tunnel-road-audit.mjs';
import {prepareTunnelCorridor} from './tunnel-corridor.mjs';
import {conditionGround} from './ground-rules.mjs';
const t={z:14,x:8299,y:5637},box=bbox(t),origin=[(box[0]+box[2])/2,(box[1]+box[3])/2];
const loc=p=>[origin[0]+.00001*p[0],origin[1]+.00001*p[1]];
const way=(id,q,properties)=>({id,properties,geometry:{type:'LineString',coordinates:q.map(loc)}});
const node=(id,p,properties)=>({id,properties,geometry:{type:'Point',coordinates:loc(p)}});
const norm=normalizeRoadFixtures(t,{features:[
 way(1,[[0,0],[2,0]],{barrier:'kerb',kerb:'lowered','kerb:height':'16 cm'}),
 way(2,[[0,1],[2,1]],{highway:'footway',footway:'sidewalk',tactile_paving:'yes'}),
 way(3,[[0,1],[0,-2]],{highway:'footway',footway:'crossing',tactile_paving:'yes'}),
 way(4,[[0,2],[2,2]],{highway:'footway',footway:'sidewalk',tactile_paving:'yes',bridge:'yes'}),
 node(5,[0,1],{kerb:'lowered',tactile_paving:'yes'}),
 node(6,[4,1],{kerb:'lowered',tactile_paving:'yes'}),
 way(7,[[1,0],[3,0]],{road_marking:'stop_line',color:'yellow'})
]});
assert.equal(norm.fixtures.filter(r=>r.kind==='tactile').length,2);
assert.deepEqual(norm.fixtures.filter(r=>r.kind==='tactile').map(o=>o.profile),['inferred-guidance','inferred-warning']);
assert.equal(norm.fixtures.find(r=>r.kind==='curb').heightM,.16);
assert.equal(norm.fixtures.find(r=>r.kind==='curb').profile,'lowered');assert.equal(norm.marks.length,0);
const road=(x,y,tunnel=false)=>({a:[x,0],b:[y,0],width:6,tunnel,tunnelEvidence:tunnel?'mapped-tunnel-flag':null});
const region={size:80,roads:[road(-28,-16),road(-16,-8,true),road(-8,0,true),road(0,8,true),road(8,16,true),road(16,28)],terrain:{
 datum:'TEST orthometric',n:81,heights:Array.from({length:81*81},(_,i)=>Math.abs(i%81-40)<=10?110:100)
}};
const chain=examineRoadTunnels(region.roads).awaitingProfiles[0];
const profile={source:'Synthetic validation (not a real tunnel)',license:'CC0 1.0',datum:region.terrain.datum,portals:[[-16,0],[16,0]],
 stations:[-16,-8,0,8,16].map(x=>({xy:[x,0],floor:100,width:6,clearance:4.2}))};
assert.equal(chain.trace.length,4);
const roof=prepareTunnelCorridor(region,chain,profile);assert(roof.prepared,roof.reason);assert.equal(roof.floor.length,8);assert.equal(roof.lining.length,24);assert(!roof.openForDriving);
assert.equal(prepareTunnelCorridor(region,chain,{...profile,datum:'different'}).prepared,false);
assert.equal(prepareTunnelCorridor(region,chain,{...profile,stations:profile.stations.map((s,i)=>i===2?{...s,clearance:11}:s)}).reason,'overburden-conflict');
assert.equal(conditionGround({...region,tunnelProfiles:[profile]}).tunnelRoadAudit.corridorsPrepared,1);
assert.equal(conditionGround({...region,tunnelProfiles:[profile]}).tunnelRoadAudit.openForDriving,0);
console.log('PASS sidewalk tactile placement, crossing / bridge exclusion, kerb profile, tunnel shell and surveyed portal / clearance controls');

