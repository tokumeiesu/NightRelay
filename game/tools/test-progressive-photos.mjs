import assert from 'node:assert/strict';
import {mkdtemp,mkdir,readFile,writeFile,rm} from 'node:fs/promises';
import {resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {execFileSync} from 'node:child_process';
import {sha} from './import-map.mjs';
import {photogrammetry,positions,validatePhotogrammetry} from './photogrammetry.mjs';
import {composite} from './world-composite.mjs';
const root=await mkdtemp(resolve(tmpdir(),'nr-progress-')),p={z:17,x:65536,y:65536};
const source=resolve(root,'composite-capture'),f=resolve(source,'17-65536-65536.json');
const py=resolve(process.env.NR_TEST_PYTHON??process.env.NIGHTRELAY_GEO_PYTHON??'/usr/bin/python3'),old=process.env.NIGHTRELAY_GEO_PYTHON;
const no=async()=>null;
process.env.NIGHTRELAY_GEO_PYTHON=py;
try{
 await mkdir(source,{recursive:true});
 const h=fileURLToPath(new URL('./test-weak-airborne-stereo.py',import.meta.url));
 execFileSync(py,['-B','-c',`
import sys, pathlib, json, hashlib, cv2, importlib.util
f=pathlib.Path(sys.argv[1])
sys.path.insert(0,str(f.parent))
s=importlib.util.spec_from_file_location('photo',f);m=importlib.util.module_from_spec(s);s.loader.exec_module(m)
d,left,right=m.scene(); p=pathlib.Path(sys.argv[2]);d['views']=[d.pop('left'),d.pop('right')]
d.update(datum='WGS84-ellipsoid',noncommercial=False,license='Synthetic test rights')
for i,img in enumerate([left,right]):
 name=f'capture-{i}.png';fn=p/name;cv2.imwrite(str(fn),img[:,:,::-1]);d['views'][i].update(file=name,sha256=hashlib.sha256(fn.read_bytes()).hexdigest())
(p/'17-65536-65536.json').write_text(json.dumps(d))
`,h,source],{windowsHide:true,timeout:25000});
 const measured=await photogrammetry(root,p);
 assert(measured.scene?.faces.length>80,measured.status);
 assert.deepEqual(measured.scene.appearance,{method:'depth-aligned-original-rgb-v1',faces:measured.scene.faces.length});
 assert.equal(measured.stats.angleProof[0].tier,'reciprocal-subpixel');
 assert(measured.stats.angleProof[0].separationDeg<1);
 assert.equal(measured.scene.coverage.smallAnglePairs,1);assert.equal(measured.scene.coverage.views,2);
 const raw=JSON.parse(await readFile(f,'utf8')),cam=raw.views[0];
 const a=raw.views.at(-1);
 for(let i=2;i<8;i++){
  const name='planned-'+i+'.png',b=Buffer.from(String(i));
  await writeFile(resolve(source,name),b);
  const o=[...a.centerECEF];o[1]+=(i-1)*2.2;o[2]-=(i-1)*1.6;
  raw.views.push({...a,centerECEF:o,file:name,sha256:sha(b)});
 }
 assert(validatePhotogrammetry(raw,p));assert(!validatePhotogrammetry({...raw,views:[...raw.views,cam]},p));
 const plan=positions(raw);
 assert.equal(new Set(plan.flatMap(o=>[o.i,o.j])).size,8);
 assert(new Set(plan.map(o=>[o.i,o.j].sort().join(':'))).size>=6);
 await writeFile(f,JSON.stringify(raw));
 const ll=.2,rr=.24;
 const v=(x,y,z)=>[x,y,z,120,140,160];
 const example=[v(ll,ll,53),v(rr,ll,53),v(ll,rr,53),v(rr,rr,53),v(.22,.222,53)];
 const pairs=[];let verifiedMid=false;
 const final=await photogrammetry(root,p,{run:async args=>{
  const d=JSON.parse(await readFile(args[0],'utf8'));
  pairs.push([d.left.sha256,d.right.sha256]);
  if(pairs.length===2){
   const partial=await photogrammetry(root,p,{readOnly:true});
   assert(partial.pending&&partial.scene?.faces.length>=4);
   assert.match(partial.status,/first verified/);
   assert.equal(partial.scene.coverage.views,2);
   const opts={photoFirst:true,load:no,loadNC:no,loadOutlines:no,loadWater:no,photo:no,base:no,
    loadSurvey:no,capture:no,photoMesh:()=>photogrammetry(root,p,{readOnly:true})};
   const c=await composite(root,p,resolve(root,'first'),opts);
   assert.equal(c.photogrammetry.id,partial.scene.id);
   assert.equal(c.photogrammetry.appearance.faces,c.photogrammetry.faces.length);
   verifiedMid=true;
  }
  if(pairs.length===4){ // simulated geometry without image-match corroboration must not render
   await writeFile(args[3],JSON.stringify({stats:{reconstructionMode:'visual-photogrammetry-v2'},captureMesh:{schema:1,vertices:[]}}));
   return;
  }
  // Separate valid topology per view/pair. This is only scheduling and
  // receipt fixture coverage, not a proof of multi-view height accuracy.
  const len=example.length,shift=pairs.length*.003;
  const pts=example.map(t=>[t[0]+shift,t[1]+shift,t[2],...t.slice(3)]);
  const stats={reconstructionMode:'visual-photogrammetry-v2',features:122,epipolarMedianPx:.23,acceptedPixels:1100,
   terrainChecks:9,terrainMedianM:.23,orientationHoldout:99,orientationHoldoutPx:.21,angleSupportAnchors:9,
   raySeparationMedianDeg:6.33,reliefSignalPxPerMP25:.48};
  await writeFile(args[3],JSON.stringify({stats,captureMesh:{schema:1,maxDepthEnvelopeM:.9,sourceColourBasis:'rectified-observed-vertices-v1',sourceColourFaces:[0,1,2,3],vertices:pts,
    triangles:[[0,2,4],[2,3,4],[3,1,4],[1,0,4]]}}));
 }});
 assert(verifiedMid,'interim receipt was not accessible while the next pair was still open');
 assert.equal(final.scene.coverage.views,8);assert.equal(final.scene.coverage.available,8);
 assert(pairs.length>=6&&final.scene.faces.length>=4);
 const cache=await photogrammetry(root,p,{readOnly:true});assert(cache.cache&&!cache.pending);
 assert.equal(cache.scene.appearance.faces,cache.scene.faces.length);
 // A byte-consistent old geometry receipt is not an appearance proof.
 const current=resolve(root,'photogrammetry-v2','17-65536-65536');
 const file=resolve(current,'result.json'),receipt=resolve(current,'receipt.json');
 const oldCache=JSON.parse(await readFile(file,'utf8')),tag=JSON.parse(await readFile(receipt,'utf8'));
 delete oldCache.scene.appearance;
 const blob=Buffer.from(JSON.stringify(oldCache));await writeFile(file,blob);await writeFile(receipt,JSON.stringify({...tag,hash:sha(blob)}));
 const rejected=await photogrammetry(root,p,{readOnly:true});assert(!rejected.scene,'unproven cached RGB must not enter renderer');
 console.log('PASS real original-image worker at '+measured.stats.angleProof[0].separationDeg+' degrees (controlled input); first product mesh before remaining pairs; eight independent originals reach final receipt');
 console.log(JSON.stringify({lowAngle:measured.stats.angleProof[0],lowFaces:measured.scene.faces.length,plan:final.scene.coverage}));
}finally{
 if(old===undefined)delete process.env.NIGHTRELAY_GEO_PYTHON;else process.env.NIGHTRELAY_GEO_PYTHON=old;
 await rm(root,{recursive:true,force:true});
}
