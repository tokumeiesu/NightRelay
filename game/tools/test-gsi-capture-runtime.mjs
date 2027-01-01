import assert from 'node:assert/strict';
import {readFile,writeFile,mkdtemp,rm} from 'node:fs/promises';
import {resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {gsiPrepared,verifiedGround,officialSource} from './gsi-capture-runtime.mjs';
import {activePhotogrammetry,validatePhotogrammetry,photogrammetry} from './photogrammetry.mjs';
import {sha} from './import-map.mjs';
import {tileCenter} from './window.mjs';
const root=await mkdtemp(resolve(tmpdir(),'nr-gsi-synthetic-'));
const p={z:17,x:112808,y:52864}, date='2025-04-27', {lat,lon}=tileCenter(p);
const old=process.env.NIGHTRELAY_OFFLINE; delete process.env.NIGHTRELAY_OFFLINE;
const items=[{id:6100,date},{id:6101,date}];
const shapes=Object.fromEntries(['left_top','left_bottom','right_top','right_bottom'].map(k=>['geom_image_'+k+'_pos',[lon,lat]]));
const meta=id=>Buffer.from(JSON.stringify({results:{specification_id:id,search_date:date,planning_organization:'国土地理院',is_image_standard:true,picture_type_id:2,color_type_id:2,photo_altitude:3100,focus_distance:'80',ground_pixel:20,
url_image_standard:'aerialphotograph/空中写真/CKU90001/standard/C31/CKU90001-C31-'+id+'.jpg',...shapes}}));
assert.match(officialSource(items[0],meta(6100)),/6100.jpg\?download$/);
assert.equal(officialSource(items[0],meta(6101)),null);
assert.equal(officialSource(items[0],Buffer.from(meta(6100).toString().replace('standard/C31','thumb/C31'))),null);
const historic=JSON.parse(meta(6100));historic.results.focus_distance=null;historic.results.ground_pixel=null;
assert(officialSource(items[0],Buffer.from(JSON.stringify(historic))));
historic.results.geom_image_right_top_pos=null;
assert.equal(officialSource(items[0],Buffer.from(JSON.stringify(historic))),null);
const g={ids:[6100,6101],points:18,cells:6,medianM:.23,p90M:1.25,xyP90M:.63,reprojectionP90Px:.29,accepted:true};
assert(!verifiedGround({ready:true,admittedViews:2,heldoutPairs:[{...g,p90M:4}]}));
const bytes=Buffer.alloc(60000);Buffer.from([255,216,255,192,0,11,8,5,0,5,0,1,1,0,0]).copy(bytes);bytes[bytes.length-2]=255;bytes[bytes.length-1]=217;
const fetch=async url=>{
 if(url.includes('/app/api/photo/'))return meta(Number(url.split('/').at(-1)));
 if(url.includes('?download'))return bytes;
 assert(!url.includes('geoidcalc'),'this route never needs the GSI geoid API');
 throw Error('Fixture uses synthetic preparation, not a downloaded tile');
};
const setup={fetch,validate:validatePhotogrammetry,catalogue:async()=>({records:items,candidateCentres:2}),
 outlines:async()=>({buildings:[{ring:[[0,1],[3,2],[2,4]]}]})};
const synthetic=async (file,out)=>{
 const q=JSON.parse(await readFile(file,'utf8'));assert.equal(q.frames.length,2);assert(q.outlineRings.length>0);
 const a=lon*Math.PI/180,b=lat*Math.PI/180,o=[6374000*Math.cos(a)*Math.cos(b),6374000*Math.sin(a)*Math.cos(b),6374000*Math.sin(b)];
 const views=[];
 for(let i=0;i<2;i++){const file='view-'+i+'.png',payload=Buffer.from('test only '+i);await writeFile(resolve(out,file),payload);views.push({file,sha256:sha(payload),centerECEF:o.map((v,j)=>v+((j===0)?i*300:0)),poseFrame:'WGS84-xy-JGD-height-lift',cameraToECEF:[[1,0,0],[0,1,0],[0,0,1]],K:[[900,0,512],[0,900,512],[0,0,1]],captureDate:date});}
 await writeFile(resolve(out,'descriptor.json'),JSON.stringify({schema:2,patch:p,datum:'JGD-orthometric-local-v1',localGroundProof:{...g,method:'gsi-dem-heldout-v1',source:'GSI DEM1A'},imageSize:[1024,1024],framing:'image-crop-v1',rightsConfirmed:true,derivativesAllowed:true,noncommercial:false,source:'Synthetic test fixture only',license:'fixture',poseErrorM:3,anchorAuthority:'independent-survey',groundAnchors:[[.13,.15,38],[.24,.83,35],[.55,.53,43],[.83,.12,42],[.76,.85,46]],views}));
 return {ready:true,admittedViews:2,heldoutPairs:[g]};
};
try{
 let launch=0;
 const a=await activePhotogrammetry(root,p,{launch:()=>launch++,builtInProvider:(d,c,o)=>gsiPrepared(d,c,{...o,...setup})});
 assert.equal(a.status,'GSI original photographs pending');assert.equal(launch,1);
 const rejected=await gsiPrepared(resolve(root,'reject'),p,{...setup,prepare:async()=>({ready:false,reason:'GSI position not independently verified',heldoutPairs:[{...g,p90M:3.8}]})});
 assert.equal(rejected.status,'GSI position not independently verified');assert(!rejected.raw);assert.equal(rejected.groundAudit.imageDownloads,2);
 const yes=await gsiPrepared(root,p,{...setup,prepare:synthetic});
 assert(yes.raw);assert.equal(yes.groundAudit.imageDownloads,2);
 process.env.NIGHTRELAY_OFFLINE='1';
 assert((await gsiPrepared(root,p,{...setup,readOnly:true})).raw);
 await writeFile(resolve(yes.folder,'view-0.png'),'different content');
 assert(!(await gsiPrepared(root,p,{...setup,readOnly:true})).raw);
 console.log('PASS: original URL provenance, scheduler, failed depth quarantine, authorization into normal cache, cache hash rejection');
}finally{if(old===undefined)delete process.env.NIGHTRELAY_OFFLINE;else process.env.NIGHTRELAY_OFFLINE=old;await rm(root,{recursive:true,force:true});}
