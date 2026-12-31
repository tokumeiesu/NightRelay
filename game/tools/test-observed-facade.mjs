import assert from 'node:assert/strict';
import {semanticPhotoReview} from './roof-ground-topology.mjs';
const span=32,ring=[[.2,.2],[.6,.2],[.6,.6],[.2,.6]];
const ground={sample:([x,y])=>x+y*.18,source:'Synthetic slope'};
const v=(x,y,z,r)=>[x,y,z,r,79,34];
const wall=[v(.31,.2,4,126),v(.36,.2,4.1,126),v(.334,.2,2,126)];
const roof=[v(.31,.2,4.4,17),v(.36,.2,4.5,17),v(.334,.35,5,17)];
function inspect(faces){
 return semanticPhotoReview({datum:'JGD-orthometric-local-v1',visualOnly:true,faces,
 appearance:{method:'depth-aligned-original-rgb-v1',faces:faces.length}},[{ring}],ground,span);
}
const yes=inspect([wall,roof]), {stats,scene}=yes;
assert.equal(stats.roofFacadeIntegrated,1,JSON.stringify(stats));
assert.equal(stats.fullyConnected,0,'partial assembly is not a completed building');
assert.equal(stats.roofFaces,1);
assert.ok(stats.observedWallFaces&&stats.roofFacadeInferredCap);
const roles=scene.semanticReview.roles;
const cap=scene.faces.filter((_,i)=>roles[i]===10);
assert.ok(roof.slice(0,2).every(r=>cap.some(t=>t.some(p=>p.slice(0,3).every((u,i)=>u===r[i])&&p[3]===126))));
for(const [i,role] of roles.entries())if(role>10) for(const [j,p] of scene.faces[i].entries()){
 if((role-10)&(1<<j))assert.equal(p[2],ground.sample(p));
}
for(const wrong of [[],[roof.map(x=>[x[0],x[1]+.2,...x.slice(2)])],[roof.map(x=>[x[0],x[1],x[2]+2,...x.slice(3)])]]){
 const result=inspect([wall,...wrong]);assert.equal(result.stats.roofFacadeIntegrated,0);assert.equal(result.stats.observedWallFaces,0);
}
console.log('PASS exact XYZ eave seam, photo provenance, inferred continuation and DEM foot; detached/wrong roof withheld');

