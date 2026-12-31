import assert from 'node:assert/strict';
import {roadParts,clippedRoad,planCity} from './city-rules.mjs';
const parts=roadParts([[0,0],[100,0]],{road_flags:[{values:['is_bridge'],between:[.2,.8]}]});
assert(parts.some(p=>p.bridge&&Math.max(p.riseA,p.riseB)>0));assert(parts.some(p=>!p.bridge));assert(parts.every(p=>p.a[0]<=p.b[0]));
for(let i=1;i<parts.length;i++){assert(Math.abs(parts[i-1].b[0]-parts[i].a[0])<1e-6);assert(Math.abs(parts[i-1].riseB-parts[i].riseA)<1e-6)}
assert(roadParts([[0,0],[10,0]],{road_flags:['is_tunnel']}).every(p=>p.tunnel));assert(roadParts([[0,0],[10,0]],{level_rules:[{value:-1}]}).every(p=>p.tunnel));
let p={a:[0,0],b:[10,0],riseA:0,riseB:10};assert.equal(clippedRoad(p,[[2,0],[8,0]]).riseA,2);
const building={ring:[[0,0],[12,0],[12,8],[0,8]],height:9,roofShape:'gabled',city:{style:'tropical',shape:'hipped'}};
const region={lat:35,lon:139,buildings:[building],roads:[{a:[0,0],b:[10,0],width:6,trimA:3},{a:[0,0],b:[0,0],width:6,junction:true}],plants:[{p:[1,2],tree:true}]};
const result=planCity(region);assert.deepEqual(result.buildings,[{ring:building.ring,height:9,roofShape:'gabled'}]);assert.deepEqual(result.roads,[{a:[0,0],b:[10,0],width:6}]);assert.deepEqual(result.plants,[]);assert.equal(result.cityRules.proceduralVisuals,false);assert.deepEqual(result.buildings,planCity({...region,lat:60,lon:-10}).buildings);assert.equal(building.city.style,'tropical');
console.log('PASS road metadata / source geometry preservation / legacy synthetic plans removed / no regional styling');
