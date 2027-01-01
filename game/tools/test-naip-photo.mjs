import assert from 'node:assert/strict';
import {mkdtemp,readFile,writeFile,rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {execFileSync} from 'node:child_process';
import {naipPatch,naipUrl,NAIP,NAIP_HOST} from './naip-photo.mjs';
import {nearPhoto,cachedNearPhoto} from './near-photo.mjs';
import {sharedTile} from './shared-photo.mjs';
import {mercatorBounds} from './sentinel.mjs';

const folder=await mkdtemp(resolve(tmpdir(),'nr-naip-')),py=process.env.NR_TEST_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON||'python3';
const env=process.env.NIGHTRELAY_GEO_PYTHON,offline=process.env.NIGHTRELAY_OFFLINE;
process.env.NIGHTRELAY_GEO_PYTHON=py;
// Network is simulated by the injected fetch below; real service is never used.
process.env.NIGHTRELAY_OFFLINE='0';
const parent={z:17,x:31524,y:47131};
try{
 const make=(tag,bad=false,blank=false)=>{const f=resolve(folder,tag+'.png');execFileSync(py,['-c',`
import sys,rasterio,numpy as np,warnings
from rasterio.errors import NotGeoreferencedWarning
warnings.filterwarnings('ignore',category=NotGeoreferencedWarning)
c=np.array([(63,76,166),(90,135,88),(110,73,50),(160,128,60)],dtype=np.uint8)
y,x=np.indices((512,512))
rgb=c[(x//256)+(y//256)*2].transpose(2,0,1)
pat=0 if sys.argv[3]=='1' else (x+y)%13
rgba=np.concatenate(((rgb+pat).astype('u1'),np.where((x>=257) if sys.argv[2]=='1' else np.zeros_like(x,dtype=bool),0,255)[None].astype('u1')))
with rasterio.open(sys.argv[1],'w',driver='PNG',width=512,height=512,count=4,dtype='uint8') as ds: ds.write(rgba)`,f,bad?'1':'0',blank?'1':'0']);return readFile(f);};
 const rgba=await make('good');
 const url=new URL(naipUrl(parent));
 assert.equal(naipUrl({z:17,x:0,y:0}),null);
 assert.equal(naipUrl({z:18,x:parent.x,y:parent.y}),null);
 assert.equal(url.hostname,NAIP_HOST);
 assert.equal(url.pathname,'/geo-imagery/rest/services/naip/conus_naip/ImageServer/exportImage');
 assert.equal(url.searchParams.get('bboxSR'),'3857');assert.equal(url.searchParams.get('imageSR'),'3857');
 assert.equal(url.searchParams.get('adjustAspectRatio'),'false');assert.equal(url.searchParams.get('size'),'512,512');
 assert.deepEqual(url.searchParams.get('bbox').split(',').map(Number),mercatorBounds(parent).map(v=>Number(v.toFixed(6))));
 let calls=0;const fake=async(u,h)=>{calls++;assert.equal(u,url.href);assert.equal(h,NAIP_HOST);return rgba;};
 const w=resolve(folder,'ok');const out=resolve(folder,'output');
 const r=await nearPhoto(w,parent,out,{getBytes:fake,exportCache:async()=>false,openAerial:async()=>{throw Error('unexpected fallback');}});
 assert(r.ready);assert.equal(r.attribution,NAIP);assert.equal(calls,1);
 const color=files=>JSON.parse(execFileSync(py,['-c',`import json,sys,rasterio,warnings;warnings.filterwarnings('ignore');print(json.dumps([rasterio.open(f).read()[:,120,110].tolist() for f in sys.argv[1:]]))`,...files],{encoding:'utf8'}));
 const order=color(Array.from({length:4},(_,i)=>resolve(out,i+'.jpg')));
 for(let i=0;i<4;i++)assert(order[i].every((n,k)=>Math.abs(n-[[72,85,175],[95,140,93],[115,78,55],[161,129,61]][i][k])<=4));
 const cached=await naipPatch(w,parent,{offline:true,getBytes:fake,python:py});
 assert.equal(cached.attribution,NAIP);assert.equal(calls,1);
 assert.equal((await cachedNearPhoto(w,parent,resolve(folder,'cached'))).photoId,r.photoId);
 assert.equal((await sharedTile(w,{z:18,x:parent.x*2+1,y:parent.y*2+1})).attribution,NAIP);
 const cachePNG=resolve(w,'usda-naip-v1','17-'+parent.x+'-'+parent.y,'0.jpg');
 await writeFile(cachePNG,Buffer.from('tampered'));
 assert.equal(await naipPatch(w,parent,{offline:true,getBytes:fake,python:py}),null);
 assert.equal(calls,1);
 for(const [tag,b] of [['alpha',await make('partial',true)],['flat',await make('blank',false,true)],['html',Buffer.from('<html>Error</html>')]]){
  let p=0,q=0;const nw=resolve(folder,tag);
  for(let i=0;i<2;i++){
   const x=await nearPhoto(nw,parent,resolve(folder,'out-'+tag),{getBytes:async()=>{p++;return b;},exportCache:async()=>false,openAerial:async()=>{q++;return null;}});
   assert(!x.ready);
  }
  assert.equal(p,1);assert.equal(q,2);
 }
 let cross=0;const server=async()=>{cross++;throw Error('HTTP 429');};const rat=resolve(folder,'rate-limit');
 assert.equal(await naipPatch(rat,parent,{python:py,getBytes:server}),null);
 assert.equal(await naipPatch(rat,{...parent,x:parent.x+1},{python:py,getBytes:server}),null);
 assert.equal(cross,1);
 console.log('PASS NAIP provider, image boundary and quadrant accuracy, automatic canonical near frame, no-data/HTML, tamper and offline, per-patch timeout/HTTP 429 fallback');
}finally{
 if(env===undefined)delete process.env.NIGHTRELAY_GEO_PYTHON;else process.env.NIGHTRELAY_GEO_PYTHON=env;
 if(offline===undefined)delete process.env.NIGHTRELAY_OFFLINE;else process.env.NIGHTRELAY_OFFLINE=offline;
 await rm(folder,{recursive:true,force:true});
}
