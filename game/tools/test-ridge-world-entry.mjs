
import assert from 'node:assert/strict';
import {mkdtemp,rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {execFileSync} from 'node:child_process';
import {composite} from './world-composite.mjs';
const p={z:17,x:65536,y:65536},span=40075016.68557849/131072;
const root=await mkdtemp(resolve(tmpdir(),'nr-ridge-')),py=process.env.NR_TEST_PYTHON??'/usr/bin/python3';
process.env.NIGHTRELAY_GEO_PYTHON=py;
const no=async()=>null,ring=[[220/512,200/512],[278/512,200/512],[278/512,246/512],[220/512,246/512]];
const validData={source:'Known outline and independent height',buildings:[{id:'profile-0',ring:ring.map(v=>v.map(x=>(x-4)*span)),heightProvenance:'plateau:measuredHeight',observedHeight:7.8}],roads:[]};
const photo=async (dir,patch,out)=>{
 execFileSync(py,['-B','-c',[
 'from PIL import Image, ImageDraw',
 'from pathlib import Path',
 'from sys import argv',
 'im=Image.new("RGB",(512,512),(100,129,103));d=ImageDraw.Draw(im)',
 'd.rectangle((220,200,277,228),fill=(169,119,101))',
 'd.rectangle((220,229,277,245),fill=(103,74,68))',
 'for i in range(4):',
 '  x=i%2*256;y=i//2*256;im.crop((x,y,x+256,y+256)).save(Path(argv[1])/f"{i}.jpg",quality=98)'
 ].join('\n'),out]);
 return {ready:true,photoId:'b'.repeat(64),attribution:'Exactly known synthetic orthophoto'};
};
try{
 const scene=await composite(root,p,resolve(root,'visible'),{photoFirst:true,load:async()=>validData,loadNC:no,loadOutlines:no,loadWater:no,base:no,loadSurvey:no,capture:no,photoMesh:no,laser:no,photo});
 const a=scene.buildings.find(x=>x.recoveredBuilding);
 assert.equal(a.height,7.8);
 assert.equal(a.roofEvidence,'orthophoto-roof-ridge');
 assert.equal(a.roofMesh.kind,'gabled');
 const peak=a.roofMesh.faces.flat().filter(v=>Math.abs(v[2]-a.roofMesh.rise)<1.e-6);
 assert(peak.length>=2);
 assert(peak.every(v=>Math.abs(v[1]*512-229)<1.8),JSON.stringify(peak));
 assert(a.roofMesh.profiles.filter(row=>row.length>2).length===2);
 assert.equal(a.facades,undefined,'a roof image does not author windows or balconies');
 console.log('RIDGE',JSON.stringify({reference:229,formerCentre:223,coordinates:[...new Set(peak.map(v=>v[1]*512))],faces:a.roofMesh.faces.length,height:a.height}));
}finally{await rm(root,{recursive:true,force:true});}
