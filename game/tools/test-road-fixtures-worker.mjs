import assert from 'node:assert/strict';
import {mkdir,mkdtemp,readFile,rm,writeFile} from 'node:fs/promises';
import {resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {bbox,ROAD_CREDIT,streetFixtures,normalizeRoadFixtures} from './road-fixtures.mjs';
import {tileAt,sha} from './import-map.mjs';
import {worldRoads} from './live-enrichment.mjs';
const root=await mkdtemp(resolve(tmpdir(),'nr-roads-')),t=tileAt(35.73648,139.75845),b=bbox(t),local=u=>[b[0]+(b[2]-b[0])*u[0],b[1]+(b[3]-b[1])*u[1]];
const point=(id,q,tags)=>({id:'node/'+id,properties:tags,geometry:{type:'Point',coordinates:local(q)}});
const path=(id,q,tags)=>({id:'way/'+id,properties:tags,geometry:{type:'LineString',coordinates:q.map(local)}});
const features=[
 point(1,[.5,.35],{highway:'traffic_signals'}),
 point(2,[.5,.37],{traffic_sign:'DE:206',direction:'90'}),
 point(3,[.51,.37],{traffic_sign:'JP:301'}),
 point(4,[.42,.38],{highway:'stop'}),
 point(5,[.42,.3],{highway:'crossing','crossing:markings':'zebra'}),
 point(6,[.12,.14],{highway:'crossing','crossing:markings':'zebra'}),
 path(7,[[.4165,.30],[.4235,.30]],{highway:'footway',footway:'crossing'}),
 path(8,[[.6165,.60],[.6235,.60]],{highway:'footway',footway:'crossing',crossing:'marked'}),
 path(9,[[.5365,.57],[.5425,.57]],{road_marking:'stop_line'}),
 path(10,[[.5365,.58],[.5425,.58]],{road_marking:'stop_line',stroke:'sharks_teeth'}),
 path(11,[[.70,.71],[.73,.74]],{barrier:'guard_rail'}),
 path(12,[[.66,.46],[.66,.49]],{barrier:'kerb'}),
 path(13,[[.73,.51],[.734,.51]],{barrier:'threshold'}),
 path(14,[[.80,.42],[.82,.42]],{barrier:'guard_rail',bridge:'yes'}),
 point(15,[.1001,.1],{highway:'traffic_signals',layer:'1'}),
 path(16,[[.3201,.2],[.321,.2015],[.325,.2]],{footway:'crossing',highway:'footway','crossing:markings':'zebra'}),
 path(17,[[.999,.13],[1.001,.14]],{barrier:'kerb'})
];
const before=process.env.NIGHTRELAY_OFFLINE;process.env.NIGHTRELAY_OFFLINE='1';
const source={type:'FeatureCollection',features};
try{
 const norm=normalizeRoadFixtures(t,source);
 assert.ok(norm.fixtures.length>7);
 assert.deepEqual([...new Set(norm.fixtures.map(x=>x.kind))].sort(),['curb','guardrail','sign','signal','threshold']);
 assert.equal(norm.fixtures.find(x=>x.id==='osm:n2').type,'stop');
 assert.equal(norm.fixtures.find(x=>x.id==='osm:n3').type,'generic');
 assert.deepEqual(norm.marks.map(x=>x.kind).sort(),['crossing-zebra','stop-line']);
 assert(norm.marks.every(x=>x.shape.length===2));
 const input=resolve(root,'road-fixture-inputs-v1');
 const id='14-'+t.x+'-'+t.y;
 await mkdir(input,{recursive:true});await writeFile(resolve(input,id+'.geojson'),JSON.stringify(source));
 // Ordinary regional/Cesium road refresh queues the same worker (an offline
 // input is used here so no network or third-party tool is needed by tests).
 await worldRoads(root,t,{query:async()=>({type:'FeatureCollection',features:[]}),allowNetwork:false});
 const output=resolve(root,'road-fixtures-v1',id+'.json');
 let bytes,digest;
 for(let i=0;i<40;i++){
  try{bytes=await readFile(output);digest=(await readFile(output+'.sha256','utf8')).trim();break;}catch{}
  await new Promise(r=>setTimeout(r,75));
 }
 assert(bytes&&digest&&sha(bytes)===digest);
 const manifest=JSON.parse(bytes);
 assert.equal(manifest.spatial.fixtures,norm.fixtures.length);
 assert.equal(manifest.spatial.marks,norm.marks.length);
 const recovered={fixtures:[],marks:[]};
 for(const [type,,digest,count] of manifest.spatial.pages){
  const page=await readFile(output+'.pages/'+digest+'.json');
  assert.equal(sha(page),digest);
  const rows=JSON.parse(page).rows;assert.equal(rows.length,count);recovered[type].push(...rows);
 }
 for(const type of ['fixtures','marks'])assert.deepEqual(recovered[type].sort((a,b)=>a.id.localeCompare(b.id)),norm[type].slice().sort((a,b)=>a.id.localeCompare(b.id)));
 assert.equal((await streetFixtures(root,t)).cached,true);
 await writeFile(output,'tampered');
 assert.equal((await streetFixtures(root,t)).cached,false,'local ODbL input rebuilds the failed cache');
 assert.equal(JSON.parse(await readFile(output,'utf8')).source,ROAD_CREDIT);
 const west={...t,x:(t.x-1+16384)%16384};
 assert.equal((await streetFixtures(root,west)).state,'not cached offline');
 console.log('PASS real road refresh entry and SHA sidecar, geometric cache clipping, signal/sign/rail/curb/threshold plus valid crosswalk/stop-line, no synthetic unsupported marks');
}finally{
 if(before===undefined)delete process.env.NIGHTRELAY_OFFLINE;else process.env.NIGHTRELAY_OFFLINE=before;
 await rm(root,{recursive:true,force:true});
}
