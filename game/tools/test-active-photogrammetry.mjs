// Runs the production composite entry point, including its detached child.
import assert from 'node:assert/strict';
import {mkdtemp,mkdir,writeFile,readFile,stat,rm} from 'node:fs/promises';
import {resolve,join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {execFileSync} from 'node:child_process';
import {tmpdir} from 'node:os';
import {activePhotogrammetry,clippedTriangles,photogrammetry,processPhotoQueue,validatePhotogrammetry} from './photogrammetry.mjs';
import {composite} from './world-composite.mjs';
const root=await mkdtemp(join(tmpdir(),'nr-photogrammetry-product-'));
const folder=resolve(root,'composite-capture');
const check=(p,n)=>resolve(root,'photogrammetry-v2','17-'+p.x+'-'+p.y,n);
const pause=ms=>new Promise(r=>setTimeout(r,ms));
const no=async()=>null;
const opt={photoFirst:true,load:no,loadNC:no,photo:no,base:no,capture:no,loadSurvey:no,loadWater:no,loadOutlines:no};
process.env.NIGHTRELAY_GEO_PYTHON=resolve(process.env.NR_TEST_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON||'/usr/bin/python3');
process.env.NIGHTRELAY_ESTIMATED_DETAIL='0';process.env.NIGHTRELAY_OFFLINE='1';
try{
 await mkdir(folder);
 const py=process.env.NIGHTRELAY_GEO_PYTHON;
 const f=fileURLToPath(new URL('./test-capture-mesh.py',import.meta.url));
 execFileSync(py,['-B','-c',`import sys, pathlib, json, hashlib, cv2
p=pathlib.Path(sys.argv[1])
sys.path.insert(0,str(p.parent))
import importlib.util
spec=importlib.util.spec_from_file_location('physical_fixture',p)
f=importlib.util.module_from_spec(spec)
spec.loader.exec_module(f)
dest=pathlib.Path(sys.argv[2])
d, images, _=f.fixture(location=(.997,.5))
d.pop('mesh')
d.update({'views':[d.pop('left'),d.pop('right')], 'datum':'WGS84-ellipsoid',
    'rightsConfirmed':True,'derivativesAllowed':True,'noncommercial':False,
    'source':'Independent synthetic scene','license':'Free test scene generated here'})
for i,image in enumerate(images):
 name=f'frame-{i}.png'
 path=dest/name
 cv2.imwrite(str(path),image[:,:,::-1])
 d['views'][i].update(file=name,sha256=hashlib.sha256(path.read_bytes()).hexdigest())
for n in (0,1):
 patch={**d['patch'],'x':d['patch']['x']+n}
 (dest/f"17-{patch['x']}-{patch['y']}.json").write_text(json.dumps({**d,'patch':patch}))
`,f,folder],{timeout:10000});
 const a={z:17,x:65536,y:65536},b={...a,x:a.x+1};
 const memo=JSON.parse(await readFile(resolve(folder,'17-65536-65536.json')));
 assert(validatePhotogrammetry(memo,a));
 assert(!validatePhotogrammetry({...memo,benchmarkOnly:true},a));
 assert(validatePhotogrammetry({...memo,benchmarkOnly:true},a,{benchmark:true}));
 assert(!validatePhotogrammetry({...memo,rightsConfirmed:false},a));
 assert(!validatePhotogrammetry({...memo,views:[memo.views[0],memo.views[0]]},a));
 assert(!validatePhotogrammetry({...memo,views:[{...memo.views[0],file:'../capture.png'},memo.views[1]]},a));
 // Seam construction is reversible: independently clipped adjacent tiles have
 // exactly the same oriented boundary point height and RGB; no face spans them.
 const tri=[[.97,.35,41,20,130,230],[1.014,.34,42,22,133,230],[.99,.40,41.6,27,127,220]];
 const left=clippedTriangles(tri,a),right=clippedTriangles(tri.map(v=>[v[0]-1,...v.slice(1)]),b);
 const border=(faces,u)=>[...new Set(faces.flatMap(f=>f.slice(0,3)).filter(v=>v[0]===u).map(v=>JSON.stringify(v.slice(1,6))))].sort();
 assert.deepEqual(border(left,1),border(right,0));assert.equal(border(left,1).length,2);
 assert.equal(clippedTriangles([[1,.4,42,0,0,0],[1,.4,43,0,0,0],[1,.45,43,0,0,0]],a).length,0);
 const first=await composite(root,a,resolve(root,'before-a'),opt);
 const other=await composite(root,b,resolve(root,'before-b'),opt);
 assert(!first.photogrammetry&&first.scenePolicy==='photo-first-v1');
 assert(first.buildings.length===0&&first.volumeFallback==='ground-with-unrendered-outlines');
 assert.match(first.photogrammetryStatus,/pending/);
 assert(!other.photogrammetry||other.photogrammetry.faces.length>50);
 let qa,qb;
 for(let n=0;n<170;n++){
   [qa,qb]=await Promise.all([a,b].map(p=>stat(check(p,'receipt.json')).catch(()=>null)));
   if(qa&&qb)break;
   await pause(90);
 }
 assert(qa&&qb,'detached reconstructor did not commit both tile receipts');
 const A=await composite(root,a,resolve(root,'after-a'),opt);
 const B=await composite(root,b,resolve(root,'after-b'),opt);
 assert(A.ready&&B.ready&&A.photogrammetry?.faces.length>120&&B.photogrammetry?.faces.length>60);
 assert.equal(A.photogrammetry.credit,memo.source+' | '+memo.license);
 assert.equal(A.photogrammetryStatus,'mesh cached');
 assert.equal(A.volumeFallback,'observed-surface-first');
 assert(A.photogrammetry.faces.flatMap(f=>f.slice(0,3)).every(v=>v[0]>=0&&v[0]<=1&&v[1]>=0&&v[1]<=1));
 const as=border(A.photogrammetry.faces,1),bs=border(B.photogrammetry.faces,0);
 assert(as.length>1&&bs.length>1);
 // Independently clipped images use the same physical samples at the seam.
 const seam=as.filter(p=>bs.includes(p));assert(seam.length>=2,JSON.stringify([as.slice(0,3),bs.slice(0,3)]));
 const warm=await photogrammetry(root,a,{run:()=>{throw Error('warm path re-ran stereo')}});
 assert(warm.cache&&warm.scene.id===A.photogrammetry.id);
 assert.deepEqual(warm.scene.faces,A.photogrammetry.faces);
 assert(A.photogrammetry.textures.length>0&&B.photogrammetry.textures.length>0);
 assert(A.photogrammetry.faces.some(f=>f.length===4)&&B.photogrammetry.faces.some(f=>f.length===4));
 for(const [slot,texture] of A.photogrammetry.textures.entries()){
  const png=await readFile(resolve(root,'after-a','photogrammetry-'+slot+'.png'));
  assert.equal((await import('./import-map.mjs')).sha(png),texture.sha256);
  assert.equal(png.readUInt32BE(16),texture.width);
  assert.equal(png.readUInt32BE(20),texture.height);
 }
 assert(warm.atlases.every(t=>t.m.format==='png'&&t.b.length>0));
 await writeFile(check(a,'photo-0.png'),'corrupt image');
 const fallback=await photogrammetry(root,a,{run:()=>{throw Error('geometry required reprocessing')}});
 assert(fallback.cache&&fallback.scene.faces.length===A.photogrammetry.faces.length);
 assert.match(fallback.status,/image fallback/);
 assert(fallback.scene.textures.length<A.photogrammetry.textures.length);
 assert(fallback.scene.faces.every(f=>f.length===3||f[3]<fallback.scene.textures.length));
 const noData=await activePhotogrammetry(root,{z:17,x:38912,y:53000},{launch:()=>{throw Error('absent source launched a job')}});
 assert.equal(noData.status,'no calibrated coverage');
 const target=resolve(folder,'17-65536-65536.json');
 await writeFile(target,JSON.stringify({...memo,benchmarkOnly:true}));
 assert.equal((await photogrammetry(root,a)).status,'capture manifest rejected');
 await writeFile(target,JSON.stringify(memo));
 const asset=resolve(folder,memo.views[0].file);await writeFile(asset,'altered image, same manifest');
 assert(!((await photogrammetry(root,a)).scene),'tampered input kept old warm result');
 console.log('PASS production worker returns fallback immediately, resumes when independently built meshes are ready, preserves '+seam.length+' identical shared seam vertices, reuses warm results, rejects fake datum and tamper; live faces '+A.photogrammetry.faces.length+'/'+B.photogrammetry.faces.length);
}finally{await rm(root,{recursive:true,force:true});}
