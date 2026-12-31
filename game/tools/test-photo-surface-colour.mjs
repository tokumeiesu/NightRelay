
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {combineDatedPhotogrammetry} from './photogrammetry.mjs';
import {photographedLaserScene} from './nagasaki-lidar.mjs';
const p={z:17,x:68244,y:46134};
const dates=['1999-05-22','2000-04-24'];
const faces=[0,.08,.16,.24,.32].map((off,i)=>[
 [.25+off,.3,10,i===0?255:86,i===0?255:99,i===0?255:111],
 [.275+off,.3,10,i===0?255:85,i===0?255:96,i===0?255:110],
 [.25+off,.32,10,i===0?255:87,i===0?255:99,i===0?255:112]]);
const uv=[[.2,.3],[.32,.3],[.2,.46]];
const colored=f=>f.map((v,i)=>[...v,...uv[i]]);
const tex=i=>({manifest:{sha256:createHash('sha256').update(String(i)).digest('hex')}});
const current={faces:faces.slice(0,4),captureDate:dates[1],cameras:[0,1]};
const broad={faces:[colored(faces[0]),colored(faces[1])],captureDate:dates[1],cameras:[2,3],texture:tex(1)};
const old={faces:[colored(faces[2])],captureDate:dates[0],cameras:[4,5],texture:tex(2)};
const independent={faces:[faces[4]],captureDate:dates[1],temporal:true,cameras:[6,7],proofCameras:[0,6,7],proofDates:dates};
const r=combineDatedPhotogrammetry([current,broad,old,independent],p);
assert.equal(r.temporalFaces,1);
assert.equal(r.historicalTextures,1,'other temporal depth must not exclude a compatible historical photo');
assert.equal(r.faces.filter(f=>f.length===4).length,3);
assert.equal(r.faces.length,5,'only existing supported geometry');
assert(r.contributing.has(4)&&r.contributing.has(5));
assert.deepEqual(r.faces[0].slice(0,3).map(v=>v.slice(3,6)),[[255,255,255],[255,255,255],[255,255,255]]);
assert(r.faces.find(f=>f[0][0]===faces[3][0][0]).length===3,'unsupported atlas retains its own measured RGB');
const changed=structuredClone(old);changed.faces[0].forEach(v=>v[2]+=.25);
assert.equal(combineDatedPhotogrammetry([current,changed,independent],p).historicalTextures,0);
const opposite=structuredClone(old);[opposite.faces[0][1],opposite.faces[0][2]]=[opposite.faces[0][2],opposite.faces[0][1]];
assert.equal(combineDatedPhotogrammetry([current,opposite],p).historicalTextures,0);
const laser={id:'fixture',faces:faces.slice(0,4),evidence:{roofFaces:3,wallFaces:1,buildings:1,measuredPoints:160,providerIds:[1],bytes:4096,requests:1,checks:4,validatedVerticalDeltaM:0,color:'orthophoto roof color only'}};
const coloured=photographedLaserScene(laser);
assert.equal(coloured.faces.length,3);
assert.equal(coloured.evidence.wallFaces,0);
assert.notEqual(coloured.id,laser.id);
assert.equal(laser.faces.length,4);
assert.equal(photographedLaserScene({...laser,evidence:{...laser.evidence,color:'neutral measured surface'}}),null);
assert.equal(photographedLaserScene({...laser,evidence:{...laser.evidence,color:'provider RGB'}}).faces.length,4);
console.log('PASS same-face original textures across views and dates, authentic white and vertex fallback, no neutral lidar surface');
