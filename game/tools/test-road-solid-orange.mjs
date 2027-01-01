import assert from 'node:assert/strict';
import {joinedOffsets} from './lane-offset.mjs';
import {sceneInfrastructure} from './scene-infrastructure.mjs';
assert.deepEqual(joinedOffsets([[0,0],[10,0],[10,10]],1).map(p=>p.map(x=>Math.round(x*1e8)/1e8)),[[0,1],[9,1],[9,10]]);
assert.throws(()=>joinedOffsets([[0,0],[NaN,0]],1));
const jt=joinedOffsets([[0,0],[1,0],[0,.01]],1);
assert(Math.hypot(jt[1][0]-1,jt[1][1])<=2+1e-9);
const coordinates=[[139.0001,35.0001],[139.00012,35.0001],[139.00014,35.000115],[139.0006,35.0002],[139.001,35.0003]];
const f={id:'way/120',properties:{highway:'primary',lanes:'5','lanes:forward':'2','lanes:backward':'3'},geometry:{type:'LineString',coordinates}};
const profile={code:'JP',side:'left',source:'synthetic'};
const all=(box,r=f)=>sceneInfrastructure(box,[r],{grounds:[]},[],profile).marks;
const isOrange=v=>v.kind==='orange-opposing-lane-layout';
const normal=[139,35,139.002,35.002];
const marks=all(normal),orange=marks.filter(isOrange);
assert(orange.length>=5);
for(let i=1;i<orange.length;i++)assert.deepEqual(orange[i-1].shape[1],orange[i].shape[0]);
assert(marks.some(x=>x.kind==='white-lane-layout'));
const left=all([139,35,139.0005,35.002]).filter(isOrange);
const right=all([139.0005,35,139.002,35.002]).filter(isOrange);
assert(left.length&&right.length);
assert.deepEqual(left.at(-1).shape[1],right[0].shape[0]);
for(const tags of [{junction:'roundabout'},{bridge:'yes',layer:1},{lane_markings:'no'},{'oneway':'yes'}]){
  assert(!all(normal,{...f,properties:{...f.properties,...tags}}).some(isOrange));
}
console.log('PASS shared orange curve joints, short parts and tile edge; existing white/excluded structures preserved');
