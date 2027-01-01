import assert from 'node:assert/strict';
import {mkdtemp,rm,writeFile,readFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';import {join} from 'node:path';
import {tileAt} from './import-map.mjs';import {classifyPlaces,placeTile,CREDIT} from './world-places.mjs';import {worldRoads,sceneSection} from './live-enrichment.mjs';import {convert,bounds} from './overture.mjs';
const t=tileAt(35.6595,139.7005),xy=[139.7005,35.6595];
const feature=(id,properties,coordinates=xy)=>({type:'Feature',id,geometry:{type:'Point',coordinates},properties});
const collection={type:'FeatureCollection',features:[feature('a',{taxonomy:{primary:'hospital'},confidence:.9,names:{primary:'Fixture hospital'}}),feature('b',{categories:{primary:'bus_stop'}}),feature('c',{taxonomy:{primary:'special_store',hierarchy:['retail_store','special_store']}}),feature('d',{basic_category:'airport',operating_status:'permanently_closed'}),feature('e',{basic_category:'police_station',confidence:.1}),feature('f',{basic_category:'gas_station'},[0,0]),feature('g',{names:{primary:'police_station'}}),feature('h',{taxonomy:{primary:'gun_shop'}}),feature('i',{basic_category:'car_dealer'}),feature('i',{basic_category:'hospital'}),feature('j',{basic_category:'apartment_building'}),feature('k',{basic_category:'railway_station'}),feature('named-only',{basic_category:'museum',names:{primary:'美術館'}}),feature('control',{names:{primary:'bad\u202Evalue'}}),feature('conflicted',{names:{primary:'One'}}),feature('conflicted',{names:{primary:'Two'}})]};
const mapped=classifyPlaces(t,collection);assert.deepEqual(mapped.places.map(r=>r.role),['medical','bus','retail','property','rail']);assert(mapped.places.every(r=>r.accessVerified===false));assert.equal(mapped.source,CREDIT);assert.equal(mapped.places[0].name,'Fixture hospital');assert.throws(()=>classifyPlaces(t,{type:'bad'}));
assert.deepEqual(mapped.mapLabels.map(x=>x.name),['Fixture hospital','police_station','美術館']);
assert(!mapped.places.some(r=>r.id==='named-only'));assert.equal(mapped.mapLabels.find(r=>r.id==='named-only').visitKind,'sight');assert(!mapped.mapLabels.find(r=>r.id==='g').visitKind);
const [west,south,east,north]=bounds(t);const bxy=(x,y)=>[west+x*(east-west),south+y*(north-south)];
const building={type:'FeatureCollection',features:[{type:'Feature',id:'roof-a',properties:{names:{primary:'Source label'}} ,geometry:{type:'Polygon',coordinates:[[[.24,.25],[.62,.25],[.62,.35],[.34,.35],[.34,.63],[.24,.63],[.24,.25]].map(q=>bxy(...q))]}}]};
const vectors=convert(t,building,{type:'FeatureCollection',features:[]});
const label=vectors.buildings[0].mapLabel;assert.equal(label.name,'Source label');
const x=(label.lon-west)/(east-west),y=(label.lat-south)/(north-south);
assert(x>.24&&x<.62&&y>.25&&y<.63&&!(x>.34&&y>.35),'concave building name stays inside source outline');
assert.equal(vectors.buildings[0].observedHeight,undefined);
const scene=await sceneSection('.',t,1,0,{load:async()=>vectors});
assert.deepEqual(scene.mapLabels,[label]);assert.equal(scene.buildings.length,1);assert.equal(scene.buildings[0].observedHeight,undefined);
const root=await mkdtemp(join(tmpdir(),'nr-context-'));try{
 let queries=0;const query=async(type,bbox)=>{queries++;assert.equal(type,'place');assert.equal(bbox.length,4);return collection;};
 assert.deepEqual(await placeTile(root,t,{query}),mapped);assert.deepEqual(await placeTile(root,t,{query}),mapped);assert.equal(queries,1);assert.deepEqual(await placeTile(root,t,{allowNetwork:false}),mapped);
 const file=join(root,'places-v1',`14-${t.x}-${t.y}.json`);await writeFile(file,'{}');assert.equal(await placeTile(root,t,{allowNetwork:false}),null);assert.deepEqual(await placeTile(root,t,{query}),mapped);assert.equal(queries,2);
 let roads=0;const vquery=async()=>{roads++;return {type:'FeatureCollection',features:[]};};assert(await worldRoads(root,t,{query:vquery}));assert(await worldRoads(root,t,{query:vquery}));assert.equal(roads,2);await writeFile(join(root,'overture-vectors-v3',`14-${t.x}-${t.y}.json.traffic.json`),'{}');assert.equal(await worldRoads(root,t,{allowNetwork:false}),false);assert(await worldRoads(root,t,{query:vquery}));assert.equal(roads,3);
 console.log('PASS current/legacy taxonomy, role allowlist, duplicates, bounds, closed/low confidence, cache hashes, offline and traffic/mobility sidecar repair');
}finally{await rm(root,{recursive:true,force:true});}
