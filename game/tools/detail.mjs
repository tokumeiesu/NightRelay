// Independent local-data interface. No MSFS proxy, credentials, or restricted map endpoints.
import {readFile,stat} from 'node:fs/promises';
import {resolve} from 'node:path';
import {swiss,swissUrl,SWISS} from './regional-photo.mjs';
import {sha,atomic} from './import-map.mjs';
const gsi='GSI Japan / Axelspace GRUS | maps.gsi.go.jp/development/ichiran.html';
const name=(x,y)=>`photo-hd-${x}-${y}.jpg`;
const detailName=(grid,x,y)=>grid===4?name(x,y):`photo-hd${14+Math.log2(grid)}-${x}-${y}.jpg`;
const validGrid=grid=>[4,8,16].includes(grid);
async function bytes(p,max=4*1024*1024){const s=await stat(p);if(!s.isFile()||s.size<1||s.size>max)throw Error('Invalid local file size');return readFile(p);}
function validate(b,jpegSize){let {w,h}=jpegSize(b);if(w!==256||h!==256)throw Error('Expected 256x256 JPEG');}
// A verified source is still read and validated on each request. Reuse only a
// complete published image/hash pair containing exactly the same bytes.
async function reusableDetail(file,buffer,digest){
 try{
  return (await readFile(file+'.sha256','utf8')).trim()===digest&&buffer.equals(await bytes(file));
 }catch{return false;}
}
async function writeDetail(file,buffer,digest){
 await atomic(file,buffer);await atomic(file+'.sha256',digest);
}
async function publishDetail(file,buffer){
 const digest=sha(buffer);
 if(!await reusableDetail(file,buffer,digest))await writeDetail(file,buffer,digest);
}
const localAtlasBatch=4;
async function checkLocalDetail(job,jpegSize){
 const [b,sidecar]=await Promise.all([bytes(job.cache),readFile(job.cache+'.sha256','utf8')]);
 const digest=sha(b);
 if(digest!==sidecar.trim())throw Error('Hash');
 validate(b,jpegSize);return {b,digest};
}
export async function loadDetail(folder,t,{offline=false,refresh=false,getBytes,jpegSize,grid=4,timeBudgetMs=90000}){
 if(!validGrid(grid)||t.z!==14)throw Error('Invalid detail grid');const z=14+Math.log2(grid),useSwiss=swiss(t),source=useSwiss?'swiss':'gsi';const deadline=Date.now()+Math.max(1000,Math.min(90000,timeBudgetMs));
 const jobs=Array.from({length:grid*grid},(_,i)=>{const x=i%grid,y=Math.floor(i/grid),n=detailName(grid,x,y);return {x,y,f:resolve(folder,n),cache:resolve(folder,source+'-'+n)};});
 let totalBytes=0;const missing=[];
 if(offline&&!refresh){
  // Only local caches. Validate the entire source before publishing any
  // output, preserve the aggregate budget and each digest/dimension check.
  for(let i=0;i<jobs.length;i+=localAtlasBatch){
   const batch=jobs.slice(i,i+localAtlasBatch);
   const checked=await Promise.allSettled(batch.map(j=>checkLocalDetail(j,jpegSize)));
   for(let k=0;k<checked.length;k++){
    const r=checked[k];if(r.status==='rejected')throw r.reason;
    Object.assign(batch[k],r.value);totalBytes+=r.value.b.length;
    if(totalBytes>64*1024*1024)throw Error('Detail cache byte budget');
   }
  }
  for(let i=0;i<jobs.length;i+=localAtlasBatch){
   const batch=jobs.slice(i,i+localAtlasBatch);
   const reusable=await Promise.all(batch.map(j=>reusableDetail(j.f,j.b,j.digest)));
   // Only disagreements are written, in the same order as before.
   for(let k=0;k<batch.length;k++)if(!reusable[k]){
    const j=batch[k];await writeDetail(j.f,j.b,j.digest);
   }
  }
  return useSwiss?SWISS:gsi;
 }
 for(const j of jobs){try{if(refresh)throw Error('Refresh');const b=await bytes(j.cache);if(sha(b)!==(await readFile(j.cache+'.sha256','utf8')).trim())throw Error('Hash');validate(b,jpegSize);j.b=b;totalBytes+=b.length;}catch(e){if(offline)throw e;missing.push(j);}if(totalBytes>64*1024*1024)throw Error('Detail cache byte budget');}
 // At most four parallel requests, 64 new tiles / 32 MiB reserved per pass. Each source cache is independently verified.
 let networkBytes=0;for(let i=0;i<Math.min(missing.length,64);i+=4){if(Date.now()>deadline||networkBytes>=32*1024*1024)break;const batch=missing.slice(i,Math.min(i+4,64));const max=Math.min(4*1024*1024,Math.floor((32*1024*1024-networkBytes)/batch.length));if(max<1)break;
 const done=await Promise.allSettled(batch.map(async j=>{const child={z,x:t.x*grid+j.x,y:t.y*grid+j.y};const b=await getBytes(useSwiss?swissUrl(child):`https://cyberjapandata.gsi.go.jp/xyz/seamlessphoto/${z}/${child.x}/${child.y}.jpg`,useSwiss?'wmts.geo.admin.ch':'cyberjapandata.gsi.go.jp',max);if(b.length>max)throw Error('Detail byte budget');validate(b,jpegSize);await atomic(j.cache,b);await atomic(j.cache+'.sha256',sha(b));j.b=b;return b.length;}));
 for(const d of done)if(d.status==='fulfilled'){networkBytes+=d.value;totalBytes+=d.value;}if(done.some(d=>d.status==='rejected'))throw Error('Detail source unavailable');if(totalBytes>64*1024*1024)throw Error('Detail cache byte budget');}
 if(jobs.some(j=>!j.b))throw Error('Detail budget / staged cache');
 for(const j of jobs)await publishDetail(j.f,j.b);return useSwiss?SWISS:gsi;
}
// Explicit XYZ exchange folder from an independent downloader. No vendor DB format assumed.
// manifest.json: {schema:1, attribution, license, allowGameUse:true, tiles:{"16/x/y.jpg":"sha256"}}
// Independently exported cache packs; each region is resolved from ONE manifest.
async function externalManifest(dir){let m=JSON.parse(await bytes(resolve(dir,'manifest.json'),256*1024));if(m.schema!==1||m.allowGameUse!==true||typeof m.attribution!=='string'||!m.attribution.trim()||m.attribution.length>180||/[\r\n]/.test(m.attribution)||typeof m.license!=='string'||!m.license.trim()||m.license.length>500||!m.tiles)throw Error('Missing explicit game-use permission and provenance');return m;}
async function externalRoots(dir,t){const {readdir}=await import('node:fs/promises');let roots=[dir];const prefix=`msfs-${Math.floor(t.x/2**(t.z-14))}-${Math.floor(t.y/2**(t.z-14))}-`;try{const entries=(await readdir(dir,{withFileTypes:true})).sort((a,b)=>a.name.localeCompare(b.name));for(const e of [...entries.filter(e=>process.env.NIGHTRELAY_NONCOMMERCIAL!=='0'&&e.name.startsWith(prefix)),...entries.filter(e=>!/^msfs-[0-9]+-[0-9]+-[a-f0-9]{16}$/.test(e.name))].slice(0,128))if(e.isDirectory()&&/^[a-zA-Z0-9_-]+$/.test(e.name)&&e.name!=='16')roots.push(resolve(dir,e.name));}catch{}return roots;}
async function externalTile(dir,m,t,jpegSize){const n=`${t.z}/${t.x}/${t.y}.jpg`;if(![16,17,18].includes(t.z)||!Object.hasOwn(m.tiles,n))throw Error('Missing external tile');let b=await bytes(resolve(dir,n));if(m.tiles[n]!==sha(b))throw Error('External tile SHA mismatch: '+n);validate(b,jpegSize);return b;}
export async function readExternalPhoto(dir,t,jpegSize){for(const root of await externalRoots(dir,t)){try{const m=await externalManifest(root);if(process.env.NIGHTRELAY_NONCOMMERCIAL==='0'&&m.commercialUse!==true)continue;return {bytes:await externalTile(root,m,t,jpegSize),attribution:m.attribution,license:m.license};}catch{}}throw Error('No approved external image');}
// Four siblings must come from the same approved manifest (no cross-provider mixing).
export async function readExternalPatch(dir,parent,jpegSize){
 if(parent.z!==17||![parent.x,parent.y].every(v=>Number.isInteger(v)&&v>=0&&v<2**17))throw Error('Invalid patch');
 const children=Array.from({length:4},(_,i)=>({z:18,x:parent.x*2+i%2,y:parent.y*2+Math.floor(i/2)}));
 for(const root of await externalRoots(dir,children[0]))try{const m=await externalManifest(root);if(process.env.NIGHTRELAY_NONCOMMERCIAL==='0'&&m.commercialUse!==true)continue;const images=await Promise.all(children.map(t=>externalTile(root,m,t,jpegSize)));return {images,attribution:m.attribution};}catch{}
 throw Error('No complete approved external patch');
}
export async function importExternalDetail(dir,folder,t,jpegSize,{grid=4}={}){
 if(t.z!==14||!validGrid(grid))throw Error('Invalid external detail grid');const z=14+Math.log2(grid);
 for(const root of await externalRoots(dir,t)){try{let m=await externalManifest(root),tiles=[],total=0;if(process.env.NIGHTRELAY_NONCOMMERCIAL==='0'&&m.commercialUse!==true)continue;for(let y=0;y<grid;y++)for(let x=0;x<grid;x++){let b=await externalTile(root,m,{z,x:t.x*grid+x,y:t.y*grid+y},jpegSize);total+=b.length;if(total>64*1024*1024)throw Error('External atlas budget');tiles.push([resolve(folder,detailName(grid,x,y)),b]);}for(let [f,b] of tiles)await publishDetail(f,b);await atomic(resolve(folder,`photo-hd-provenance-${z}.json`),JSON.stringify({attribution:m.attribution,license:m.license,grid}));return m.attribution;}catch{}}
 throw Error('No complete approved external region');
}
function inside(p,ring){let ok=false;for(let i=0,j=ring.length-1;i<ring.length;j=i++){let a=ring[i],b=ring[j];if((a[1]>p[1])!==(b[1]>p[1])&&p[0]<(b[0]-a[0])*(p[1]-a[1])/(b[1]-a[1])+a[0])ok=!ok;}return ok;}
function distance(p,a,b){let dx=b[0]-a[0],dy=b[1]-a[1],u=Math.max(0,Math.min(1,((p[0]-a[0])*dx+(p[1]-a[1])*dy)/(dx*dx+dy*dy||1)));return Math.hypot(p[0]-a[0]-dx*u,p[1]-a[1]-dy*u);}
function bounds(r){return r.reduce((b,p)=>[Math.min(b[0],p[0]),Math.min(b[1],p[1]),Math.max(b[2],p[0]),Math.max(b[3],p[1])],[Infinity,Infinity,-Infinity,-Infinity]);}
export function samplePlants(d){
 if(!Array.isArray(d.land)||!Number.isFinite(d.size)||d.size<10||d.size>10000)return [];let half=d.size/2,out=[],seen=new Set(),seed=(d.tile.x*73856093^d.tile.y*19349663)>>>0,attempts=0;
 const rnd=()=>((seed=(Math.imul(seed,1664525)+1013904223)>>>0)/4294967296),cells=new Map(),step=64;
 function index(box,obj){for(let x=Math.floor(Math.max(-half,box[0])/step);x<=Math.floor(Math.min(half,box[2])/step);x++)for(let y=Math.floor(Math.max(-half,box[1])/step);y<=Math.floor(Math.min(half,box[3])/step);y++){let k=x+','+y;if(!cells.has(k))cells.set(k,[]);cells.get(k).push(obj);}}
 for(let road of d.roads.slice(0,20000)){if(road.tunnel)continue;let r=road.width/2+4,b=bounds([road.a,road.b]);index([b[0]-r,b[1]-r,b[2]+r,b[3]+r],{road,r});}
 for(let b of d.buildings.slice(0,10000)){if(b.ring.length>=3)index(bounds(b.ring),{ring:b.ring});}
 // Negative rings represent holes in MVT. Conservative global exclusion prevents trees in water/courtyards.
 const rings=d.land.filter(l=>Array.isArray(l.ring)&&l.ring.length>=3&&l.ring.length<=2000&&l.ring.every(p=>Array.isArray(p)&&p.length===2&&p.every(Number.isFinite))).map(l=>({...l,area:l.ring.reduce((s,p,i)=>{let q=l.ring[(i+1)%l.ring.length];return s+p[0]*q[1]-p[1]*q[0]},0)}));
 for(let l of rings){if(l.area<=0)index(bounds(l.ring),{ring:l.ring});}
 for(let l of rings){if(l.area<=0)continue;let b=bounds(l.ring),spacing=l.tree?24:16;for(let x=Math.max(-half,b[0]);x<Math.min(half,b[2]);x+=spacing)for(let y=Math.max(-half,b[1]);y<Math.min(half,b[3]);y+=spacing){if(++attempts>60000||out.length>=1600)return out;let p=[x+rnd()*spacing,y+rnd()*spacing];if(p.some(v=>v< -half||v>=half)||!inside(p,l.ring))continue;let k=Math.floor(p[0]/10)+','+Math.floor(p[1]/10);if(seen.has(k))continue;let near=cells.get(Math.floor(p[0]/step)+','+Math.floor(p[1]/step))??[];if(near.some(o=>o.road?distance(p,o.road.a,o.road.b)<o.r:inside(p,o.ring)))continue;seen.add(k);out.push({p,tree:l.tree});}}
 return out;
}
