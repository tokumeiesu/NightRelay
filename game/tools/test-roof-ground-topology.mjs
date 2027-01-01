import assert from 'node:assert/strict';
import {semanticPhotoReview} from './roof-ground-topology.mjs';
const ring=[[.2,.2],[.6,.2],[.6,.6],[.2,.6]],hint={ring},span=32;
const point=(x,y,z)=>[x,y,z,118,90,57,.38+(x-.4),.44+(y-.4)];
const geom=shape=>{
 const a=point(.201,.201,5),b=point(.599,.201,5),c=point(.599,.599,5),d=point(.201,.599,5);
 const z=shape==='flat'?5:shape==='gable'?6.7:3.4;
 const e=point(.4,.201,z),f=point(.4,.599,z);
 return [[a,e,f,0],[a,f,d,0],[e,b,c,0],[e,c,f,0]];
};
const map={sample:([x,y])=>1.5*x+.3*y,source:'independent tilted terrain fixture'};
const h=[{role:'aerial-ortho',lines:[{kind:'shade',role:'aerial-ortho',points:[[.4,.2],[.4,.6]],source:'aerial fixture'}]}];
const root=faces=>({faces,visualOnly:true,datum:'JGD-orthometric-local-v1',reviewSurfaceEvidence:{inferred:[]}});
const offscreen=[point(.79,.79,9),point(.87,.79,10),point(.84,.9,10),0];
const bare=[point(.09,.12,map.sample([.09,.12])),point(.13,.12,map.sample([.13,.12])),point(.09,.15,map.sample([.09,.15])),0];
const src=root([...geom('gable'),offscreen,bare]);
const ridge=semanticPhotoReview(src,[hint],map,span,h);
assert.equal(ridge.stats.roofFaces,4,JSON.stringify(ridge.stats));
assert.equal(ridge.stats.inferredWallFaces,12);
assert.equal(ridge.stats.assemblies,1);assert.equal(ridge.stats.fullyConnected,1);
assert.equal(ridge.stats.ridges,1);assert.equal(ridge.stats.valleys,0);
assert.equal(ridge.stats.imageBackedFolds,1);
assert.equal(ridge.stats.groundFaces,1);assert.equal(ridge.stats.unsupported,1);
for(const [i,tag] of ridge.scene.semanticReview.roles.entries()){
 const mask=tag>=10?tag-10:0;
 if(!mask)continue;
 const face=ridge.scene.faces[i];assert.equal(face.length,3,'inferred wall has no registered texture');
 for(const [k,v] of face.entries())if(mask&(1<<k))assert.equal(v[2],map.sample(v),'each endpoint is on its own sloping terrain height');
 assert.ok(face.every(v=>Math.abs(v[0]-.4)>.12||Math.abs(v[1]-.201)<.001||Math.abs(v[1]-.599)<.001),'no interior walls at the ridge');
}
const f=semanticPhotoReview(root(geom('flat')),[hint],map,span,h);
assert.equal(f.stats.ridges+f.stats.changes+f.stats.valleys,0);assert.equal(f.stats.appearanceSeams,1);
const v=semanticPhotoReview(root(geom('valley')),[hint],map,span,h);assert.equal(v.stats.valleys,1);
const low=semanticPhotoReview(src,[hint],map,span,[{role:'satellite-ortho',lines:[{kind:'appearance',role:'satellite-ortho',gsd:10,points:[[.4,.2],[.4,.6]],source:'coarse satellite fixture'}]}]);
assert.equal(low.stats.imageBackedFolds,0);
const fine=semanticPhotoReview(src,[hint],map,span,[{role:'satellite-ortho',lines:[{kind:'appearance',role:'satellite-ortho',gsd:.75,points:[[.4,.2],[.4,.6]],source:'fine satellite fixture'}]}]);
assert.equal(fine.stats.imageBackedFolds,1);
assert.equal(semanticPhotoReview(src,[hint],null,span,h).scene.faces.length,0);
const measured={...src,visualOnly:false};assert.equal(semanticPhotoReview(measured,[hint],map,span,h).scene,measured);
console.log('PASS roof/ground separation, gable/valley, paint-only seam, sloping perimeter wall bases, native satellite resolution, unsupported-height and measured-layer protection');

