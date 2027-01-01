import assert from 'node:assert/strict';
import {bbox,normalizeRoadFixtures} from './road-fixtures.mjs';
const tile={z:14,x:4957,y:6060},bb=bbox(tile);
const ll=(x,y)=>[bb[0]+x*.00001,bb[1]+y*.00001];
const way=(i,q,tags)=>({id:'way/'+i,properties:tags,geometry:{type:'LineString',coordinates:q.map(x=>ll(...x))}});
const node=(i,x,y,tags)=>({id:'node/'+i,properties:tags,geometry:{type:'Point',coordinates:ll(x,y)}});
const cross={highway:'footway',footway:'crossing','crossing:markings':'lines'};
const flush={barrier:'kerb',kerb:'flush'},low={barrier:'kerb',kerb:'lowered','kerb:height':'16 mm'};
const features=[
 way(101,[[50,50],[55,50],[60,50]],cross),node(1,50,50,flush),node(2,60,50,low),
 node(3,55,50,{...flush,highway:'crossing'}),node(4,10,10,flush),node(5,55,50,{...flush,layer:'1'}),
 way(102,[[50,60],[60,60]],cross),way(103,[[50,60],[55,65]],cross),node(6,50,60,flush),
 way(104,[[50,70],[60,70]],cross),way(105,[[50,68],[50,72]],{barrier:'kerb'}),node(7,50,70,flush),
 way(106,[[50,80],[60,80]],flush),way(107,[[50,85],[60,85]],low),
 way(108,[[50,90],[60,90]],{barrier:'kerb',kerb:'no'}),way(109,[[50,95],[60,95]],{...flush,'kerb:height':'9cm'})
];
const out=normalizeRoadFixtures(tile,{features}),rows=out.fixtures.filter(x=>x.kind==='curb');
assert.deepEqual(rows.map(x=>x.id).sort(),['osm:n1:crossing-kerb','osm:n2:crossing-kerb','osm:w105:0','osm:w106:0','osm:w107:0']);
const a=rows.find(x=>x.id==='osm:n1:crossing-kerb'),b=rows.find(x=>x.id==='osm:n2:crossing-kerb');
assert.equal(a.profile,'flush-level');assert.equal(a.sourceWay,'osm:w101');assert.equal(a.placement,'mapped-crossing-end');assert.equal(b.heightM,.016);assert.equal(a.bearing,90);assert.equal(b.bearing,270);
assert.ok(a.shape.every(x=>Math.abs(x[0]-ll(50,50)[0])<1e-8));assert.equal(out.marks.filter(v=>v.id==='osm:w101:mark').length,1);
console.log('PASS explicit flush/lowered crossing endpoints and curb lines; rejects orphan, center, ambiguous, duplicate, wrong-layer and contradictory fixtures.');
