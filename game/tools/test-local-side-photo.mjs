
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {mkdtemp,readFile,writeFile,rm,cp} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {positions,photogrammetry} from './photogrammetry.mjs';
const script=name=>fileURLToPath(new URL(name,import.meta.url));
const id='55555555555555555555555555555555',p={z:17,x:65536,y:65536},fname='17-65536-65536.json';
const py=process.env.NR_TEST_PYTHON??process.env.NIGHTRELAY_CAPTURE_PYTHON;
assert(py);
const env={...process.env,NIGHTRELAY_CAPTURE_PYTHON:py,NIGHTRELAY_GEO_PYTHON:py,NIGHTRELAY_OFFLINE:'1'};
Object.assign(process.env,env);
const area=await mkdtemp(resolve(tmpdir(),'nr-local-side-'));
try{
 const geo=resolve(area,'composite-capture');
 execFileSync(py,['-B',script('test-local-side-fixture.py'),geo]);
 const d=JSON.parse(await readFile(resolve(geo,fname)));
 // Only the pair with known light and ground visibility is used in the
 // exact reconstruction comparison; extra viewpoints exercise scheduling.
 await writeFile(resolve(geo,fname),JSON.stringify({...d,views:d.views.slice(0,2)}));
 const s=await photogrammetry(area,p);
 assert(s.scene,JSON.stringify(s));
 assert.equal(s.scene.coverage.localSidePairs,1);
 assert(s.scene.coverage.steepFaces>=100);
 assert.deepEqual(s.scene.observations,{candidates:2,registered:2,attempted:2,contributed:2});
 execFileSync(process.execPath,[script('world-composite.mjs'),p.x,p.y,id],{env:{...env,NIGHTRELAY_WORLD_DIR:area}});
 const c=JSON.parse(await readFile(resolve(area,'runtime',id+'.composite.json')));
 assert.deepEqual(c.photogrammetry.faces,s.scene.faces);
 const blue=v=>v[5]-v[4]>30&&v[4]-v[3]>13;
 const face=c.photogrammetry.faces.filter(f=>f.slice(0,3).every(blue));
 const span=40075016.68557849/131072;
 const error=face.flatMap(f=>f.slice(0,3).map(v=>Math.abs((.5-v[1])*span-1.2))).sort((a,b)=>a-b);
 assert(face.length>=100);
 assert(error[Math.floor(.9*error.length)]<.16);
 console.log('SIDE',JSON.stringify({renderFaces:s.scene.faces.length,sloped:s.scene.coverage.steepFaces,actualFixtureWall:face.length,texture:face.filter(f=>f.length===4).length,wallErrorP90:error[Math.floor(.9*error.length)],observations:s.scene.observations}));
 const bad=d.groundAnchors.map(([u,v,h])=>[u,v,h+5]);
 await writeFile(resolve(geo,fname),JSON.stringify({...d,views:d.views.slice(0,2),groundAnchors:bad}));
 const reject=await photogrammetry(area,p);
 assert(!reject.scene,'wrong ground datum must not introduce buildings');
 // Repurpose the two real synthetic low-ray pose families only for a
 // 48-position scheduler regression; no claim of 48 decoded photographs.
 const wide={...d,views:Array.from({length:48},(_,i)=>({...d.views[i%4],sha256:(i+1).toString(16).padStart(64,'0'),
   centerECEF:d.views[i%4].centerECEF.map((v,k)=>v+(k===1?Math.floor(i/4)*.32:0))}))};
 const tasks=positions(wide).slice(0,32);
 assert.equal(new Set(tasks.flatMap(o=>[o.i,o.j])).size,48);
 assert(tasks.some(o=>o.local>0));
 console.log('PASS calibrated local wall through world-composite, datum rejection and independent 48-pose schedule');
}finally{await rm(area,{recursive:true,force:true});}
