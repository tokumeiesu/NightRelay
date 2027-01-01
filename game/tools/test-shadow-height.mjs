import assert from 'node:assert/strict';
import {mkdtemp,mkdir,readFile,writeFile,rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {spawnSync} from 'node:child_process';
import {shadowBuildingHeights,sunPosition,metadataSun} from './shadow-height.mjs';
import {sha} from './import-map.mjs';
const python=process.env.NIGHTRELAY_CAPTURE_PYTHON;
assert.ok(python,'Set NIGHTRELAY_CAPTURE_PYTHON to the managed Python absolute path');
assert.equal(sunPosition('2025-04-27',{lat:33,lon:130}),null);
assert.equal(metadataSun({kind:'satellite',singleAcquisition:false,sunAzimuth:270,sunElevation:45},{}),null);
const noon=sunPosition('2025-04-08T02:18:43.951Z',{lat:32.84,lon:129.83});
assert.ok(Math.abs(noon[0]-146.13)<8&&Math.abs(noon[1]-60.24)<4);
const disk=await mkdtemp(resolve(tmpdir(),'nr-shadow-')),d=resolve(disk,'shadow-observations-v1'),file=resolve(d,'a.jpg');
const ring=[[.10,.20],[.30,.20],[.30,.40],[.10,.40]],p={z:17,x:112808,y:52864},t={z:14,x:14101,y:6608};
try{
 await mkdir(d);
 const f=spawnSync(python,['-c',`from PIL import Image, ImageDraw
import sys
i=Image.new('RGB',(400,400),(170,167,150)); dr=ImageDraw.Draw(i);dr.rectangle((120,80,168,160), fill=(49,46,43))
dr.rectangle((120,220,200,260),fill=(179,18,25));dr.rectangle((120,260,200,300),fill=(17,151,33));i.save(sys.argv[1],quality=97)`,file]);assert.equal(f.status,0,String(f.stderr));
 const row=()=>({id:'example',ring,height:8,heightEvidence:'photo-footprint-estimate',recoveredBuilding:true,visualOnly:true,roofImageEvidence:true});
 const frame={kind:'aerial',singleAcquisition:true,sunAzimuth:270,sunElevation:45,name:'a.jpg',id:'fixture',sha256:sha(await readFile(file)),gsd:.25,
  credit:'Synthetic shadow only',rightsConfirmed:true,derivativesAllowed:true,registration:'single-exposure-ground-registered-v1',transform:[0,0,1],
  registeredWalls:[{edge:1,method:'visibility-verified-facade-quad-v1',ringSha256:sha(Buffer.from(JSON.stringify(ring))),quad:[[.31,.74],[.49,.74],[.49,.56],[.31,.56]]}]};
 const key=resolve(d,'17-112808-52864');
 await writeFile(key+'.json',JSON.stringify([frame]));
 await writeFile(key+'-ground.json',JSON.stringify({transform:[0,0,1],meters:[[1,6,11],[1,6,11],[1,6,11]]}));
 const r=row(),x=await shadowBuildingHeights(disk,p,t,100,[r]);
 assert.equal(x.stats.aerialHeights,1,JSON.stringify(x));assert.ok(Math.abs(r.height-13.2)<.5,r.height);
 assert.equal(x.stats.photoWallFaces,1);assert.equal(r.shadowWallBands[0].colors.length,20);
 assert.equal(r.heightEvidence,'cast-shadow-estimate');
 const obstructed=row(),o=await shadowBuildingHeights(disk,p,t,100,[obstructed],[{id:'next',ring:[[.34,.18],[.36,.18],[.36,.42],[.34,.42]]}]);
 assert.equal(o.stats.accepted,0);assert.equal(obstructed.height,8);
 const proof=row();proof.heightEvidence='relative-lidar-envelope';
 assert.equal((await shadowBuildingHeights(disk,p,t,100,[proof])).stats.accepted,0);assert.equal(proof.height,8);
 await writeFile(key+'.json',JSON.stringify([{...frame,kind:'satellite',gsd:10}]));
 assert.equal((await shadowBuildingHeights(disk,p,t,100,[row()])).stats.accepted,0,'resampled satellite pixels cannot resolve this roof');
 await writeFile(key+'.json',JSON.stringify([{...frame,sha256:'0'.repeat(64)}]));
 assert.equal((await shadowBuildingHeights(disk,p,t,100,[row()])).stats.aerialFrames,0,'invalid image identity');
 console.log('PASS shadow solar metadata, terrain-corrected single-frame height, registered facade, blocking structures, measured-height protection and native satellite resolution');
}finally{await rm(disk,{recursive:true,force:true});}
