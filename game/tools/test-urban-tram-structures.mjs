
import assert from 'node:assert/strict';
import {sceneInfrastructure} from './scene-infrastructure.mjs';
import {connectRoads} from './road-structures.mjs';
const p=[.005,-.005],left=[.004,-.005],right=[.006,-.005];
const W=(i,props,pts)=>({id:'way/'+i,properties:props,geometry:{type:'LineString',coordinates:pts}});
const N=(i,props,pt)=>({id:'node/'+i,properties:props,geometry:{type:'Point',coordinates:pt}});
const base=[W(1,{railway:'tram','railway:embedded':'yes'},[left,p,right]),W(2,{highway:'primary',lanes:'4'},[left,p,right]),W(3,{highway:'primary'},[[.005,-.006],p,[.005,-.004]]),N(4,{railway:'tram_level_crossing','crossing:barrier':'yes'},p)];
const read=data=>sceneInfrastructure([0,-.012,.012,0],data,{grounds:[]},[],{code:'JP'}).fixtures;
const urban=read(base);
assert(urban.some(x=>x.kind==='tram-flush'));
assert(!urban.some(x=>x.kind==='level-crossing'));
assert(read([...base,W(8,{railway:'rail'},[[.005,-.006],p,[.005,-.004]])]).some(x=>x.kind==='level-crossing'));
const area={id:'way/51',properties:{railway:'station',name:'Railway Central'},geometry:{type:'Polygon',coordinates:[[[.0048,-.0072],[.0052,-.0072],[.0052,-.0070],[.0048,-.0070],[.0048,-.0072]]]}};
const stop=N(50,{railway:'station',name:'Railway Central'},[.005,-.0071]);
const route=W(25,{railway:'rail',bridge:'yes',layer:'1'},[[.004,-.007],[.006,-.007]]);
const st=read([area,stop,route]).filter(x=>x.label==='Railway Central');
assert.equal(st.length,1);assert.equal(st[0].stationGeom.grade,1);
assert.equal(read([area,route]).find(x=>x.label==='Railway Central').stationGeom.heightM,5.55);
const out=connectRoads([
 {a:[0,0],b:[10,0],width:2,class:'steps',bridge:true,level:1,tileSection:0},
 {a:[10,0],b:[37,0],width:2.5,class:'footway',tileSection:0},
 {a:[37,0],b:[47,0],width:2,class:'steps',bridge:true,level:1,tileSection:0},
 {a:[8,4],b:[36,4],width:3,class:'footway',tileSection:0}
]);
assert(out.some(r=>r.footDeckLink&&r.structure==='footbridge'&&r.riseA>=5.2&&r.riseB>=5.2));
assert(out.some(r=>r.a[1]===4&&!r.bridge));
console.log('PASS: embedded crossing, real level crossing, named elevated station, pedestrian link with no nearby false link');
