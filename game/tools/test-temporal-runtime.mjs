
import assert from 'node:assert/strict';
import {mkdtemp,mkdir,readFile,writeFile,rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {activeTemporalGround,cachedTemporalGround,temporalGround,processTemporalQueue} from './temporal-ground.mjs';
import {positions,combineDatedPhotogrammetry,validatePhotogrammetry} from './photogrammetry.mjs';
import {basePhoto} from './runtime-map.mjs';
import {livePhoto} from './live-photo.mjs';
import {sha} from './import-map.mjs';
// The worker preflights full JPEG bodies in production. This minimal 256
// header is only the deterministic JS routing fixture, never a scene image.
const jpeg=Buffer.from([255,216,255,192,0,11,8,1,0,1,0,1,1,0,0,255,217]);
const dir=await mkdtemp(resolve(tmpdir(),'nr-temporal-test-'));
const t={z:14,x:4500,y:6200};
const target={z:17,x:36000,y:49600};
const initial=process.env.NIGHTRELAY_OFFLINE;
const python=process.env.NIGHTRELAY_GEO_PYTHON;
const no=async()=>{throw Error('no other imagery in fixture')};
try{
 process.env.NIGHTRELAY_GEO_PYTHON=process.execPath;delete process.env.NIGHTRELAY_OFFLINE;
 let started=0,fetches=[];
 assert.equal(await activeTemporalGround(dir,t,{launch:()=>started++}),null);
 assert.equal(started,1);
 const dates=['2024-10-12','2025-10-12','2026-10-17'];
 const count=await processTemporalQueue(dir,{prepare:async (world,cell)=>{
  const r=await temporalGround(world,cell,{discover:async()=>({scenes:dates.map(date=>({date}))}),
    fetch:async (url,host)=>{assert(new URL(url).hostname===host);fetches.push(host);return jpeg;},
    render:async (req,out)=>{const doc=JSON.parse(await readFile(req,'utf8'));
     assert.equal(doc.context.eox,sha(jpeg));assert.equal(doc.context.nasa,sha(jpeg));
     await writeFile(resolve(out,'ground.jpg'),jpeg);
     return {dates,clear:62000,stable:60000,olderFilled:1100,background:2436,eoxPixels:1536,nasaPixels:900,eoxMatched:0};
    }});
  assert.equal(r.state,'ready');
  assert.match(r.credit,/EOxCloudless/);
  assert.match(r.credit,/NASA GIBS/);
  assert.equal(r.license,'CC BY-NC-SA 4.0');
 }});
 assert.equal(count,1);
 assert.deepEqual(fetches,['tiles.maps.eox.at','gibs.earthdata.nasa.gov']);
 process.env.NIGHTRELAY_OFFLINE='1';
 const current=await cachedTemporalGround(dir,t);
 assert.equal(current?.operation,'temporal-georeferenced-ground-only-v1');
 assert(!('height' in current)&&!('pose' in current));
 let image={};await basePhoto(dir,t,image,{getBytes:no});
 assert.equal(image.photoFile,'temporal-photo.jpg');
 assert.equal(image.photoTemporalHash,current.sha256);
 const live=await livePhoto(dir,t,{grid:0,getBytes:no});
 assert.equal(live.file,'temporal-photo.jpg');
 assert.equal(live.temporalHash,current.sha256);
 await writeFile(resolve(dir,'regions','14-4500-6200','temporal-photo.jpg'),Buffer.from('tampered'));
 assert.equal(await cachedTemporalGround(dir,t),null);
 const view=i=>({file:'original-'+i+'.jpg',sha256:String(i+1).repeat(64),K:[[200,0,127],[0,200,127],[0,0,1]],
  cameraToECEF:[[1,0,0],[0,1,0],[0,0,1]],centerECEF:[6378130,i*50,3],captureDate:i<2?'2025-01-02':'2023-01-02'});
 const doc={schema:2,patch:target,datum:'WGS84-ellipsoid',rightsConfirmed:true,derivativesAllowed:true,noncommercial:false,
  source:'Test original aerial exposures',license:'Test licence',imageSize:[256,256],poseErrorM:2,
  anchorAuthority:'independent-survey',groundAnchors:[[.1,.1,2],[.1,.9,2],[.9,.1,2],[.9,.9,2]],views:[0,1,2,3].map(view)};
 assert(validatePhotogrammetry(doc,target));
 assert.deepEqual(positions(doc).map(r=>r.date),['2025-01-02','2023-01-02']);
 assert(!validatePhotogrammetry({...doc,views:doc.views.slice(0,3)},target));
 const currentFace=[[.2,.2,12,80,90,90],[.21,.2,12,90,95,90],[.2,.21,12,80,85,100]];
 const oldFace=currentFace.map((v,i)=>[...v, i===1?.5:0, i===2?.5:0]);
 const older={captureDate:'2023-01-02',texture:{manifest:{id:'checked-receipt'}},faces:[oldFace,currentFace.map(v=>[v[0]+.3,...v.slice(1)])]};
 const newest={captureDate:'2025-01-02',faces:[currentFace]};
 const final=combineDatedPhotogrammetry([newest,older],target);
 assert.equal(final.faces.length,1);assert.equal(final.historicalTextures,1);
 assert.deepEqual(final.faces[0].slice(0,3).map(v=>v.slice(0,6)),currentFace);
 console.log('PASS actual queue/base/live renderer contracts, attribution, cache integrity, same-day geometry and unchanged older UV only');
}finally{
 if(initial===undefined)delete process.env.NIGHTRELAY_OFFLINE;else process.env.NIGHTRELAY_OFFLINE=initial;
 if(python===undefined)delete process.env.NIGHTRELAY_GEO_PYTHON;else process.env.NIGHTRELAY_GEO_PYTHON=python;
 await rm(dir,{recursive:true,force:true});
}
