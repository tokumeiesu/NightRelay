import assert from 'node:assert/strict';
import {normalizeLandscape} from './mapped-landscape.mjs';
import {readFile} from 'node:fs/promises';
const tile={z:14,x:8192,y:8191}, c=[.0109863,.0109863];
const pt=(x,y)=>[c[0]+x/111319.49,c[1]+y/111319.49];
const ring=(x,y,a,b)=>[pt(x,y),pt(a,y),pt(a,b),pt(x,b),pt(x,y)];
const f=(id,properties,type,coordinates)=>({id,properties,geometry:{type,coordinates}});
const features=[
 f('point-live',{natural:'tree',height:'12',species:'Jacaranda mimosifolia'},'Point',pt(18,24)),
 f('road-rejected',{natural:'tree'},'Point',pt(0,20)),
 f('water-rejected',{natural:'tree'},'Point',pt(43,42)),
 f('building-rejected',{natural:'tree'},'Point',pt(61,60)),
 f('row',{natural:'tree_row'},'LineString',[pt(20,-55),pt(20,-13)]),
 f('road',{highway:'residential',width:'9'},'LineString',[pt(0,-110),pt(0,110)]),
 f('water',{natural:'water'},'Polygon',[ring(35,35,50,50)]),
 f('building',{building:'yes'},'Polygon',[ring(55,55,66,66)]),
 f('forest',{landuse:'forest',leaf_type:'needleleaved'},'Polygon',[ring(-110,-110,110,110),ring(-60,55,-30,85)]),
];
const a=normalizeLandscape(tile,{features});
assert.equal(a.schema,2);
assert.deepEqual(normalizeLandscape(tile,{features}),a);
assert.equal(a.rows.find(r=>r[1]==='point-live')?.[4],'jacaranda');
for(const id of ['road-rejected','water-rejected','building-rejected'])assert(!a.rows.some(r=>r[1]===id));
assert(a.rows.filter(r=>r[5]==='mapped-tree-row').length>=4);
assert(a.rows.filter(r=>r[5]==='mapped-woodland-area').length>=25);
assert(!a.rows.some(r=>r[0]==='forest'&&r[4]==='jacaranda'));
function meters(q){return q.map((a,i)=>(a-c[i])*111319.49);}
for(const r of a.rows){
 const [x,y]=meters(r[2]);
 assert(Math.abs(x)>=6.2 || Math.abs(y)>112);
 for(const [l,b,h,t] of [[35,35,50,50],[55,55,66,66],[-60,55,-30,85]])assert(!(x>l&&x<h&&y>b&&y<t));
}
const native=await readFile(new URL('../Source/NightRelay/NRGameMode.cpp',import.meta.url),'utf8');
const cache=native.slice(native.indexOf('    if(bRefreshHeldTerrain){'),native.indexOf('    // Retain the occupied level'));
assert(cache.includes('PendingBuildings.Add')&&cache.includes('return;')&&!cache.includes('ClearRegion()'));
const apply=native.slice(native.indexOf('void ANRGameMode::ApplyEnrichment'),native.indexOf('void ANRGameMode::EndPlay'));
assert(apply.indexOf('if(Resident&&!Resident->Actors.IsEmpty())')<apply.indexOf('ReleaseObjects(Section,true)'));
console.log(JSON.stringify({syntheticEvidence:true,counts:a.counts,roadWaterBuildingAndPolygonHole:'excluded',deterministic:true,residentSnapshotGuards:'passed'}));


const walk=f('sidewalk',{highway:'footway',footway:'sidewalk'},'LineString',[pt(150,-200),pt(150,200)]);
const overflow=normalizeLandscape(tile,{features:[...features,...Array.from({length:174},(_,i)=>({...walk,id:'dense-walk-'+i}))]});
assert(overflow.vegetationOnly);
assert.equal(overflow.counts.tree,a.counts.tree);
assert.equal(overflow.counts.forest,a.counts.forest);
console.log('PASS dense sidewalk budget does not discard independently complete tree/woodland rows');
