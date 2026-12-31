import assert from 'node:assert/strict';
import {mkdtemp,mkdir,readFile,readdir,rm,writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {activeNagasakiLidar,cachedNagasakiLidar,drainLidar,produceNagasakiLidar} from './nagasaki-lidar.mjs';
import {composite} from './world-composite.mjs';
import {tileCenter} from './window.mjs';
const root=await mkdtemp(resolve(tmpdir(),'nr-survey-')),p={z:17,x:112807,y:52863};
const ring=[[.4,.4],[.7,.4],[.7,.7],[.4,.7]],footprints=[ring];
const v=(u,w,z)=>[u,w,z,130,140,150];
const tri=[v(.43,.43,52),v(.435,.43,52),v(.43,.435,52)];
const q={state:'ready',roofFaces:3,wallFaces:1,buildings:1,measuredPoints:3000,providerIds:[107944],
 bytes:260000,requests:4,checks:4,validatedVerticalDeltaM:32.4,color:'provider RGB',
 anchors:[[.1,.1,40],[.8,.1,40],[.8,.8,40],[.1,.8,40]],faces:[tri,tri,tri,[v(.4,.4,41),v(.406,.4,41.3),v(.402,.4,43)]]};
const original=process.env.NIGHTRELAY_OFFLINE;
const no=async()=>null,oldGeo=process.env.NIGHTRELAY_GEO_PYTHON;
try{
 let starts=0;process.env.NIGHTRELAY_OFFLINE='0';process.env.NIGHTRELAY_GEO_PYTHON=process.execPath;
 const start=()=>{++starts;};
 assert.equal((await activeNagasakiLidar(root,{...p,y:35000},{footprints,launch:start})).status,'');
 assert.equal((await activeNagasakiLidar(root,p,{footprints:[],launch:start})).status,'no mapped roof footprints');
 assert.equal((await activeNagasakiLidar(root,p,{footprints,launch:start})).status,'laser ground/surface processing');
 assert.equal(starts,1);
 let produced,work=0;
 const options={ground:async()=>Buffer.alloc(75),discover:async()=>[{id:107944}],processor:async f=>{
   ++work;const d=JSON.parse(await readFile(f,'utf8'));assert.deepEqual(d.footprints,footprints);
   assert.deepEqual(d.patch,p);return q;
 }};
 await drainLidar(root,{prepare:async(dir,k,r)=>{produced=await produceNagasakiLidar(dir,k,r,options);}});
 assert(!('detail' in produced),produced.detail);
 assert.equal(produced.scene.method,'aist-prefecture-lidar-surface-v1');
 assert.equal(produced.scene.groundAnchors.length,4);
 assert.match(produced.scene.credit,/CC BY 4.0/);
 assert.equal((await readdir(resolve(root,'measured-lidar-v1'))).join(),'17-112807-52863');
 process.env.NIGHTRELAY_OFFLINE='1';assert.equal((await activeNagasakiLidar(root,p,{footprints,launch:start})).scene.id,produced.scene.id);
 assert.equal(starts,1);assert.equal(work,1);
 // Product composite runs the optional worker only when no calibrated input
 // owns the patch. The surveyed mesh and footprint diagnostics are separate;
 // absolute fake building volumes never appear.
 const tp={z:14,x:p.x>>3,y:p.y>>3};
 const span=40075016.68557849*Math.cos(tileCenter(tp).lat*Math.PI/180)/2**17;
 const ringM=ring.map(([u,w])=>[(u-4+p.x%8)*span,(w-4+p.y%8)*span]);
 const feed={source:'GSI test authority',roads:[],buildings:[{id:'height',observedHeight:20,heightProvenance:'overture:height',ring:ringM}]};
 const opts={photoFirst:true,load:no,loadNC:no,loadOutlines:async()=>feed,loadWater:no,photo:no,base:no,loadSurvey:no,capture:no,photoMesh:no};
 const c=await composite(root,p,resolve(root,'product'),opts);
 assert.deepEqual(c.buildings,[]);assert.equal(c.photogrammetry.id,produced.scene.id);
 assert.equal(c.photogrammetry.evidence.roofFaces,3);assert(c.lidarStatus.includes('ready'));
 const d=await composite(root,p,resolve(root,'calibrated'),{...opts,photoMesh:async()=>({scene:{id:'registered',method:'calibrated-multiview'}}),laser:async()=>{throw Error('should not run');}});
 assert.equal(d.photogrammetry.id,'registered');assert.equal(d.lidarStatus,undefined);
 // Receipt must never act as successful render evidence after damage.
 await writeFile(resolve(root,'measured-lidar-v1','17-112807-52863','surface.json'),'[]');
 assert.equal(await cachedNagasakiLidar(root,p),null);
 const invalid=await produceNagasakiLidar(root,p,footprints,{...options,processor:async()=>({...q,providerIds:[999999]})});
 assert.equal(invalid.status,'laser loading deferred');
 const cpp=await readFile(new URL('../Source/NightRelay/NRGameMode.cpp',import.meta.url),'utf8');
 assert(!cpp.includes('AddObservationHint'));assert(!cpp.includes('Hints.Section'));
 assert(cpp.includes('TEXT("measured-lidar-v1")')); assert(cpp.includes('NRPhotogrammetry::AlignLaser'));
 console.log('PASS isolated world intake/worker/receipt/renderer contract: surveyed triangles win over outlines, not over calibrated photos');
}finally{
 if(original===undefined)delete process.env.NIGHTRELAY_OFFLINE;else process.env.NIGHTRELAY_OFFLINE=original;
 if(oldGeo===undefined)delete process.env.NIGHTRELAY_GEO_PYTHON;else process.env.NIGHTRELAY_GEO_PYTHON=oldGeo;
 await rm(root,{recursive:true,force:true});
}
