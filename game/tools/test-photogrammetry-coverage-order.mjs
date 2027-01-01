import assert from 'node:assert/strict';
import {combineDatedPhotogrammetry} from './photogrammetry.mjs';

const patch={z:17,x:65536,y:65536};
const span=40075016.68557849/131072;
const uv=(n)=>n/span;
const rectangle=(x,y,z,color,surface)=>{
 const v=(a,b,c)=>[uv(a),uv(b),c,...color];
 return surface==='wall'
  ?[v(x,y,z),v(x,y+1,z),v(x,y,z+1)]
  :[v(x,y,z),v(x+1,y,z),v(x,y+1,z)];
};
const fill=(offset,color,type)=>Array.from({length:3072},(_,i)=>rectangle(
 offset+(i%48)*1.45,20+Math.floor(i/48)*1.45,15,color,type));
const modern='2026-01-01',old='2020-08-15';
const east={captureDate:modern,faces:fill(20,[170,80,40],'roof'),cameras:[0,1]};
const west={captureDate:modern,faces:fill(195,[80,170,40],'wall'),cameras:[1,2]};
const stale={captureDate:old,faces:fill(20,[40,80,170],'roof'),cameras:[0,3]};
const fused=combineDatedPhotogrammetry([stale,east,west],patch);
assert.equal(fused.captureDate,modern);
assert.equal(fused.faces.length,3072);
assert.equal(fused.faces.filter(q=>q[0][3]===170).length,1536);
assert.equal(fused.faces.filter(q=>q[0][4]===170).length,1536);
assert(!fused.faces.some(q=>q[0][5]===170));
const duplicate={...west,faces:east.faces.map(q=>q.map(([x,y,z])=>[x,y,z,50,50,50]))};
const one=combineDatedPhotogrammetry([east,duplicate],patch);
assert.equal(one.faces.length,3072);
assert(one.faces.every(q=>q[0][3]===170));
const weak={...duplicate,angleProof:{tier:'reciprocal-subpixel'}};
assert(combineDatedPhotogrammetry([weak,east],patch).faces.every(q=>q[0][3]===170));
console.log('PASS exact 3072-face renderer cap retains both widely separated face regions (1536 roof, 1536 wall), obsolete/wrong-band and duplicates not emitted');
