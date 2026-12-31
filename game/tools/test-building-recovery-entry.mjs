import assert from 'node:assert/strict';
import {mkdtemp,rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {execFileSync} from 'node:child_process';
import {composite} from './world-composite.mjs';
const root=await mkdtemp(resolve(tmpdir(),'nr-recovery-')),p={z:17,x:65536,y:65536};
const old=process.env.NIGHTRELAY_GEO_PYTHON;
const py=process.env.NIGHTRELAY_GEO_PYTHON=resolve(process.env.NR_TEST_PYTHON??old??'/usr/bin/python3');
const span=40075016.68557849/131072,no=async()=>null;
const rect=(x,y,w,h)=>[[x,y],[x+w,y],[x+w,y+h],[x,y+h]];
const a=rect(.12,.14,.12,.105),b=[[.36,.17],[.49,.17],[.49,.23],[.42,.23],[.42,.31],[.36,.31]],c=rect(.60,.64,.10,.085),
 d=rect(.80,.14,.085,.074),e=rect(.13,.63,.115,.126);
const xy=q=>q.map(v=>(v-4)*span),geo=([u,v])=>[u/131072*360,Math.atan(Math.sinh(-v*2*Math.PI/131072))*180/Math.PI];
const rec=(id,r,extra={})=>({id,ring:r.map(xy),...extra});
const src={source:'Known fixture building outlines',buildings:[
 rec('surveyed',a,{heightProvenance:'plateau:measuredHeight',observedHeight:8.7}),rec('concave',b,{floors:2}),rec('street',c),rec('water',d),rec('tree cover',e),rec('duplicate',a)
],roads:[{a:xy([.56,.676]),b:xy([.74,.676]),width:35}]};
const water={schema:1,tile:{z:14,x:8192,y:8192},polygons:[{rings:[[...d,d[0]].map(geo)]}]};
const render=async (dir,patch,out)=>{
 execFileSync(py,['-B','-c',`
from PIL import Image,ImageDraw
from pathlib import Path
from sys import argv
import json
can=Image.new('RGB',(512,512),(101,118,112));draw=ImageDraw.Draw(can)
for p,c in zip(json.loads(argv[2]),[(179,97,69),(158,155,126),(150,89,77),(150,78,65),(34,153,38)]):
    draw.polygon([(x*512,y*512) for x,y in p],fill=c)
for i in range(4):
    x=i%2*256;y=i//2*256
    can.crop((x,y,x+256,y+256)).save(Path(argv[1])/f'{i}.jpg',quality=95)
`,out,JSON.stringify([a,b,c,d,e])],{timeout:10000});
 return {ready:true,attribution:'Generated fixture with known colors',photoId:'a'.repeat(64)};
};
const v=(q,h)=>[...q,h,150,140,130],tri=(q,h)=>q.map(x=>v(x,h));
const roof=[];
for(const y of [.162,.186,.21])for(const x of [.14,.17,.20]){
 const r=rect(x,y,.019,.018);roof.push(tri([r[0],r[1],r[2]],29.),tri([r[0],r[2],r[3]],29.));
}
const scene={method:'aist-prefecture-lidar-surface-v1',groundAnchors:[
 [.07,.09,20],[.16,.09,20],[.27,.10,20],[.09,.26,20],[.19,.32,20],[.25,.31,20]
 ],faces:[...roof,[v([.12,.16],22),v([.12,.18],28),v([.12,.21],29)]],evidence:{roofFaces:roof.length},textures:[]};
try{
 const opts={photoFirst:true,load:async()=>src,loadNC:no,loadOutlines:no,base:no,loadSurvey:no,capture:no,photoMesh:no,
  laser:no,loadWater:async()=>water,photo:render};
 const a=await composite(root,p,resolve(root,'normal'),opts);
 assert.equal(a.buildingRecovery.eligible,5);
 assert.equal(a.buildingRecovery.recovered,2,JSON.stringify(a.buildingRecovery));
 const primary=a.buildings.find(x=>x.height===8.7),secondary=a.buildings.find(x=>x.height===6);
 assert(primary?.recoveredBuilding&&primary.roofImageEvidence&&primary.visualOnly&&primary.heightEvidence==='mapped-height-attribute');
 assert.equal(primary.groundedWallEvidence,'terrain-outline-height-roof-photo-v1');
 assert.equal(primary.roofColor,primary.facadeColor);
 assert.equal(secondary?.groundedWallEvidence,'terrain-outline-height-roof-photo-v1');
 assert(secondary?.visualOnly&&secondary.ring.length===6&&secondary.triangles.length===12&&secondary.heightEvidence==='mapped-floor-estimate');
 assert.equal(a.buildingRecovery.unresolvedReasons.roadConflict,1);assert.equal(a.buildingRecovery.unresolvedReasons.waterConflict,1);
 const measured=await composite(root,p,resolve(root,'measured'),{...opts,laser:async()=>({status:'verified fixture',scene})});
 const observed=measured.buildings.find(b=>b.observedRoofOnSite);
 assert(observed?.height===9&&observed.heightEvidence==='relative-lidar-envelope',JSON.stringify(measured.buildingRecovery));
 assert(observed.observedWallEdges.length>0&&observed.observedWallEdges.length<observed.ring.length);
 assert.equal(measured.buildingRecovery.estimatedRoofs,1);
 assert.equal(measured.photogrammetry.faces.length,roof.length+1);
 const calibrated={...scene,method:'calibrated-multiview',appearance:{method:'depth-aligned-original-rgb-v1',faces:scene.faces.length}};
 const rgb=await composite(root,p,resolve(root,'direct-rgb'),{...opts,photo:no,photoMesh:async()=>({scene:calibrated})});
 assert.equal(rgb.buildings.find(x=>x.observedRoofOnSite)?.roofEvidence,'calibrated-roof-fit');
 assert.equal(rgb.buildings.find(x=>x.observedRoofOnSite)?.groundedWallEvidence,'terrain-outline-height-surface-rgb-v1');
 const noProof=await composite(root,p,resolve(root,'no-rgb-proof'),{...opts,photo:no,photoMesh:async()=>({scene:{...calibrated,appearance:undefined}})});
 assert(!noProof.buildings.some(x=>x.recoveredBuilding),'missing photos and missing observed RGB cannot create plain roofs or walls');
 const skip=await composite(root,p,resolve(root,'no-photo'),{...opts,photo:no});
 assert.equal(skip.buildingRecovery.recovered,0,'an outline alone is not geometry evidence');
 console.log('PASS real scene entry: relative roof and wall precedence, concave measured footprint, water, road, vegetation, and missing imagery gates');
}finally{
 if(old===undefined)delete process.env.NIGHTRELAY_GEO_PYTHON;else process.env.NIGHTRELAY_GEO_PYTHON=old;
 await rm(root,{recursive:true,force:true});
}
