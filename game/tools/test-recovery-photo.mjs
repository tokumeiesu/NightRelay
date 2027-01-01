import assert from 'node:assert/strict';
import {mkdir,mkdtemp,readFile,rm,writeFile,stat} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {execFileSync} from 'node:child_process';
import {recoveryPhoto,ROOF_ONLY,ROOF_PARTIAL} from './recovery-photo.mjs';
import {recoverBuildings} from './building-recovery.mjs';
import {cachedNearPhoto,nearPhoto} from './near-photo.mjs';
import {publishFrame} from './shared-photo.mjs';
import {tileAt,sha} from './import-map.mjs';
import {tileCenter} from './window.mjs';

const root=await mkdtemp(resolve(tmpdir(),'nr-z17-recovery-'));
const out=resolve(root,'composite');await mkdir(out);
const p=tileAt(35.749,139.757,17), other=tileAt(-33.86,151.2,17);
const span=40075016.68557849*Math.cos(tileCenter(p).lat*Math.PI/180)/131072;
const rect=(l,t,r,b)=>[[l,t],[r,t],[r,b],[l,b]];
const large=rect(.15,.15,.23,.23),aerialOnly=rect(.37,.16,.46,.23),veg=rect(.62,.15,.73,.26);
const ring=r=>r.map(([x,y])=>[span*(x-4+p.x%8),span*(y-4+p.y%8)]);
const otherRights=process.env.NIGHTRELAY_NONCOMMERCIAL,old=process.env.NIGHTRELAY_GEO_PYTHON,prior=process.env.NIGHTRELAY_OFFLINE;
process.env.NIGHTRELAY_GEO_PYTHON=resolve(process.env.NR_TEST_PYTHON??old??'/usr/bin/python3');
process.env.NIGHTRELAY_OFFLINE='1';
try {
 const jpeg=execFileSync(process.env.NIGHTRELAY_GEO_PYTHON,['-B','-c',
  "from PIL import Image,ImageDraw; import sys; im=Image.new('RGB',(256,256),(119,124,122)); d=ImageDraw.Draw(im); d.rectangle((38,38,58,58),fill=(121,124,122)); d.rectangle((95,41,117,58),fill=(177,91,75)); d.rectangle((159,38,187,66),fill=(25,159,32)); im.save(sys.stdout.buffer,format='JPEG',quality=100)"]);
 const cache=resolve(root,'map-atlas','17-'+p.x+'-'+p.y+'.jpg');
 await mkdir(resolve(root,'map-atlas'));
 await writeFile(cache,jpeg);await writeFile(cache+'.sha256',sha(jpeg));
 const no=async()=>{throw Error('unexpected external request');};
 const image=await recoveryPhoto(root,p,out,{getBytes:no});
 assert.equal(image.roofOnlyProvenance,ROOF_ONLY);
 assert.equal(image.roofOnlySha256,sha(jpeg));assert.equal(sha(await readFile(resolve(out,'roof-evidence.jpg'))),sha(jpeg));
 const rows=[
  {ring:ring(large),observedHeight:10.5,heightProvenance:'plateau:measuredHeight'},
  {ring:ring(aerialOnly)},
  {ring:ring(veg),observedHeight:9.8,heightProvenance:'plateau:measuredHeight'}
 ];
 const geo=process.env.NIGHTRELAY_GEO_PYTHON,back=process.env.NIGHTRELAY_CAPTURE_PYTHON,explicit=process.env.NIGHTRELAY_ROOF_PYTHON;
 delete process.env.NIGHTRELAY_ROOF_PYTHON;
 process.env.NIGHTRELAY_GEO_PYTHON=resolve(root,'absent-primary-python');
 process.env.NIGHTRELAY_CAPTURE_PYTHON=geo;
 // A file on the cache's directory path is an isolated write failure.
 const cacheLock=resolve(root,'building-recovery-v1');
 await writeFile(cacheLock,'keep');
 const result=await recoverBuildings(root,p,out,{rows,image,loadWater:async()=>null});
 assert.equal(result.stats.workerStatus,'alternate');
 assert.equal(await readFile(cacheLock,'utf8'),'keep');
 await rm(cacheLock);
 process.env.NIGHTRELAY_GEO_PYTHON=geo;
 if(back===undefined)delete process.env.NIGHTRELAY_CAPTURE_PYTHON;else process.env.NIGHTRELAY_CAPTURE_PYTHON=back;
 if(explicit!==undefined)process.env.NIGHTRELAY_ROOF_PYTHON=explicit;

 assert.equal(result.stats.eligible,3);assert.equal(result.stats.recovered,1,JSON.stringify(result.stats));
 assert.equal(result.stats.unresolvedReasons.noRoofEvidence,1);
 assert.equal(result.stats.unresolvedReasons.noGroundedHeight,1);
 assert.equal(result.stats.imageEvidence,ROOF_ONLY);
 assert.deepEqual(new Set(result.rows.map(v=>v.heightEvidence)),new Set(['mapped-height-attribute']));
 assert(result.rows.every(b=>b.roofImageEvidence&&b.visualOnly&&!b.roofTextureEligible&&!b.observedRoofOnSite));
 const noHeights=await recoverBuildings(root,p,out,{rows:rows.map((row,i)=>i===0?{ring:row.ring}:row),image,loadWater:async()=>null});
 assert.equal(noHeights.stats.recovered,0,'a previous thin roof without a grounded height is not rendered');
 // A changed receipt must invalidate geometry; the claimed bytes cannot be substituted.
 const forged=await recoverBuildings(root,p,out,{rows,image:{...image,roofOnlySha256:'0'.repeat(64)},loadWater:async()=>null});
 assert.equal(forged.stats.recovered,0);assert.equal(forged.stats.unresolvedReasons.missingImagePixels,3);
 // Unrelated global map backgrounds are deliberately not admitted.
 assert.equal(await recoveryPhoto(root,other,out,{getBytes:no}),null);
 const nasa=await recoverBuildings(root,p,out,{rows,image:{grid:1,attribution:'NASA Blue Marble'},loadWater:async()=>null});
 assert.equal(nasa.stats.recovered,0);assert.equal(nasa.stats.unresolvedReasons.noBuildingImage,3);
 await writeFile(cache+'.sha256','0'.repeat(64));
 assert.equal(await recoveryPhoto(root,p,out,{getBytes:no}),null);
 const one=resolve(root,'map-atlas','18-'+(p.x*2)+'-'+(p.y*2)+'.jpg');
 await writeFile(one,jpeg);await writeFile(one+'.sha256',sha(jpeg));
 const piece=await recoveryPhoto(root,p,out,{getBytes:no});
 assert.deepEqual(piece.roofOnlyParts,[{index:0,sha256:sha(jpeg)}]);
 assert.equal(piece.roofOnlyProvenance,ROOF_PARTIAL);
 const left=rect(.18,.078,.23,.120), missing=rect(.72,.078,.77,.120);
 const oneRows=[left,missing].map(r=>({ring:ring(r),observedHeight:7.5,heightProvenance:'plateau:measuredHeight'}));
 const only=await recoverBuildings(root,p,out,{rows:oneRows,image:piece,loadWater:async()=>null});
 assert.equal(only.stats.recovered,1,JSON.stringify(only.stats));
 assert(only.rows[0].center[0]<.5&&!only.rows[0].roofTextureEligible,'do not color outside the original footprint');
 const repeated=await recoverBuildings(root,p,out,{rows:oneRows,image:{...piece,roofOnlyParts:[...piece.roofOnlyParts,...piece.roofOnlyParts]},loadWater:async()=>null});
 assert.equal(repeated.stats.recovered,0,'duplicated tile proof invalid');
 await writeFile(resolve(out,'roof-evidence-0.jpg'),Buffer.from('changed photograph'));
 const modified=await recoverBuildings(root,p,out,{rows:oneRows,image:{...piece,roofOnlyParts:[{index:0,sha256:'1'.repeat(64)}]},loadWater:async()=>null});
 assert.equal(modified.stats.recovered,0,'uses current legitimate source receipt only');
 // A verified already downloaded playable frame survives transient provider failures.
 const frame=await publishFrame(root,p,[jpeg,jpeg,jpeg,jpeg],'Explicit authorized test data');
 const restored=await nearPhoto(root,p,resolve(root,'near'),{getBytes:no,exportCache:async()=>false,openAerial:async()=>null,naip:async()=>null});
 const offline=await cachedNearPhoto(root,p,resolve(root,'near-cache'));
 assert.equal(frame.id,restored.photoId);assert.equal(offline.photoId,restored.photoId);
 await stat(resolve(root,'near','3.jpg'));
 console.log('PASS observed source tint, strong low-contrast footprint, mismatched receipt, tree/low-confidence/no-background gates, and independent valid Z18 cache reuse');
}finally{
 for(const [k,v] of [['NIGHTRELAY_GEO_PYTHON',old],['NIGHTRELAY_OFFLINE',prior],['NIGHTRELAY_NONCOMMERCIAL',otherRights]])
  if(v===undefined)delete process.env[k];else process.env[k]=v;
 await rm(root,{recursive:true,force:true});
}
