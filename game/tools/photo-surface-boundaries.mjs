import {lstat,readFile,mkdir} from 'node:fs/promises';
import {resolve,isAbsolute} from 'node:path';
import {fileURLToPath} from 'node:url';
import {spawn} from 'node:child_process';
import {atomic,get,sha} from './import-map.mjs';
import {eoxUrl,EOX} from './nc-data.mjs';
import {jpegSize} from './window.mjs';
import {SENTINEL} from './sentinel.mjs';
const worker=fileURLToPath(new URL('./photo-surface-boundaries.py',import.meta.url));
const EPS=1.e-8;
const finite=Number.isFinite, cross=(a,b,c)=>(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);
function verifiedLine(l){return l&&['appearance','shade'].includes(l.kind)&&finite(l.score)&&Array.isArray(l.points)&&l.points.length===2&&l.points.every(p=>p.length===2&&p.every(v=>finite(v)&&v>=0&&v<=1));}
function safeFile(f,max){
 return lstat(f).then(s=>s.isFile()&&s.size>0&&s.size<=max?s:null).catch(()=>null);
}
async function checked(f,hash=null){
 if(!await safeFile(f,8*1024*1024))return false;
 return !hash||/^[a-f0-9]{64}$/.test(hash)&&sha(await readFile(f))===hash;
}
async function token(f){
 if(!await safeFile(f+'.sha256',100))return null;
 const t=(await readFile(f+'.sha256','utf8')).trim();
 return /^[a-f0-9]{64}$/.test(t)?t:null;
}
function scan(rows){
 const py=process.env.NIGHTRELAY_CAPTURE_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON;
 if(!py||!isAbsolute(py)||!rows.length)return Promise.resolve([]);
 return new Promise(ok=>{
  const p=spawn(py,['-B',worker],{windowsHide:true,stdio:['pipe','pipe','ignore']});let raw='',aborted=false;
  const tm=setTimeout(()=>{aborted=true;p.kill();ok([]);},6500);
  p.stdout.setEncoding('utf8');p.stdout.on('data',s=>{raw+=s;if(raw.length>480000){aborted=true;p.kill();}});
  p.on('error',()=>{clearTimeout(tm);ok([]);});p.stdin.on('error',()=>{});
  p.on('close',n=>{clearTimeout(tm);if(aborted||n!==0)return ok([]);try{const x=JSON.parse(raw);ok(Array.isArray(x)&&x.length===rows.length?x:[]);}catch{ok([]);}});
  p.stdin.end(JSON.stringify(rows.map(({file,minLen})=>({file,minLen}))));
 });
}
export async function loadSurfaceBoundaries(dir,p,out,image,scene,t){
 const rows=[];
 const add=async (f,role,offset,scale,options={})=>{
  if(rows.length>=12||!await checked(f,options.hash))return;
  let pixels; if(role==='aerial-ortho'&&!options.gsd)try{const q=jpegSize(await readFile(f));pixels=Math.min(q.w,q.h);}catch{}
  rows.push({file:f,role,offset,scale,minLen:options.minLen??8,slot:options.slot,pixels,gsd:options.gsd,source:options.source});
 };
 if(image?.grid===2){
  // All children must be authorized by the ordinary near-photo loader.
  for(let i=0;i<4;i++)await add(resolve(out,i+'.jpg'),'aerial-ortho',[i%2/2,(i>>1)/2],.5,{source:image.attribution});
 }
 for(const q of image?.roofOnlyParts??[])if(Number.isInteger(q.index)&&q.index>=0&&q.index<4)
  await add(resolve(out,'roof-evidence-'+q.index+'.jpg'),'aerial-ortho',[q.index%2/2,(q.index>>1)/2],.5,{hash:q.sha256,source:image.roofOnlyAttribution});
 if(image?.roofOnlySha256)await add(resolve(out,'roof-evidence.jpg'),'aerial-ortho',[0,0],1,{hash:image.roofOnlySha256,source:image.roofOnlyAttribution});
 for(const [slot,x] of (scene?.textures??[]).entries())await add(resolve(out,'photogrammetry-'+slot+'.png'),'registered-photo',[0,0],1,{slot,hash:x.sha256,source:scene.credit,minLen:7});
 const region=resolve(dir,'regions','14-'+t.x+'-'+t.y);
 const satelliteRoot=resolve(dir,'surface-boundary-satellite-v1');
 if(process.env.NIGHTRELAY_NONCOMMERCIAL!=='0'&&process.env.NIGHTRELAY_OFFLINE!=='1'&&!await token(resolve(region,'eox-photo.jpg'))){
  const file=resolve(satelliteRoot,'14-'+t.x+'-'+t.y+'.jpg');
  const retry=file+'.retry';
  const existing=await token(file);
  const last=await lstat(retry).catch(()=>null);
  if(!existing&&(!last||Date.now()-last.mtimeMs>30*60000))try{
   await mkdir(satelliteRoot,{recursive:true});
   await atomic(retry,Buffer.from('bounded independent satellite boundary acquisition'));
   const b=await get(eoxUrl(t),'tiles.maps.eox.at',2000000,3200),d=jpegSize(b);
   if(d.w===256&&d.h===256){await atomic(file,b);await atomic(file+'.sha256',sha(b));}
  }catch{}
 }

 // These genuine orthorectified satellite rasters support only map-plane
 // boundaries. Never report them as camera views or resample extra pixels.
 for(const [name,source] of [['sentinel-photo.jpg',SENTINEL],['eox-photo.jpg',EOX]]){
  if(name.startsWith('eox')&&process.env.NIGHTRELAY_NONCOMMERCIAL==='0')continue;
  const f=resolve(region,name),hash=await token(f);
  if(hash)await add(f,'satellite-ortho',[-(p.x%8),-(p.y%8)],8,{hash,source,gsd:10,minLen:7});
  else if(name==='eox-photo.jpg'){
   const cached=resolve(satelliteRoot,'14-'+t.x+'-'+t.y+'.jpg'),h=await token(cached);
   if(h)await add(cached,'satellite-ortho',[-(p.x%8),-(p.y%8)],8,{hash:h,source,gsd:10,minLen:7});
  }
 }
 const list=await scan(rows);
 return rows.map((r,i)=>({...r, file:undefined,lines:Array.isArray(list[i])?list[i].filter(verifiedLine).slice(0,160).map(l=>({...l,role:r.role,slot:r.slot,gsd:r.gsd,source:r.source,
  points:l.points.map(([x,y])=>[r.offset[0]+x*r.scale,r.offset[1]+y*r.scale])})):[]}));
}
function split(tri,l,axis){
 const xy=tri.map(axis);if(xy.some(q=>!q||!q.every(finite)))return null;
 const [a,b]=l.points,dx=b[0]-a[0],dy=b[1]-a[1],ls=dx*dx+dy*dy;
 if(ls<EPS)return null;
 const area=Math.abs(cross(xy[0],xy[1],xy[2]));
 if(area<1e-7)return null;
 const s=xy.map(q=>cross(a,b,q)/Math.sqrt(ls));if(!s.some(k=>k>.00012)||!s.some(k=>k<-.00012))return null;
 const half=[[],[]];
 for(let i=0;i<3;i++){
  const j=(i+1)%3,pi=tri[i],pj=tri[j],c=s[i],e=s[j];
  if(c>=-EPS)half[0].push(pi);
  if(c<= EPS)half[1].push(pi);
  if(c*e<0){
   const f=c/(c-e);
   const q=[xy[i][0]+f*(xy[j][0]-xy[i][0]),xy[i][1]+f*(xy[j][1]-xy[i][1])];
   const t=((q[0]-a[0])*dx+(q[1]-a[1])*dy)/ls;
   if(t<-.01||t>1.01)return null; // finite observed edge; never extend it
   const cut=pi.map((v,k)=>v+f*(pj[k]-v));
   if(cut.length>=6)for(let k=3;k<6;k++)cut[k]=Math.round(cut[k]);
   half[0].push(cut);half[1].push(cut);
  }
 }
 const triangles=half.flatMap(v=>v.slice(2).map((e,i)=>[v[0],v[i+1],e]));
 if(triangles.length<=1||triangles.some(v=>Math.abs(cross(...v.map(axis)))<Math.max(2e-8,area*.025)))return null;
 return triangles;
}
const xy=v=>v.slice(0,2),uv=v=>v.slice(6,8);
function canUse(face,l,span){
 if(l.role==='registered-photo')return face.length===4&&face[3]===l.slot&&face[0].length===8;
 if(l.role==='satellite-ortho'){
  // Four native pixels across projected support. Orthophoto cannot invent
  // wall segments; short near-vertical regions have no visible map area.
  const width=(Math.max(...face.slice(0,3).map(v=>v[0]))-Math.min(...face.slice(0,3).map(v=>v[0])))*span;
  const height=(Math.max(...face.slice(0,3).map(v=>v[1]))-Math.min(...face.slice(0,3).map(v=>v[1])))*span;
  return Math.min(width,height)>=4*l.gsd;
 }
 return true;
}
export function partitionPhotoScene(scene,sources,span,{max=3072,maxSplits=160}={}){
 const stats={method:'image-topology-boundaries-v1',registeredCuts:0,aerialCuts:0,satelliteCuts:0,shadeCuts:0,retiredFlatFaces:0,depthMoves:0};
 const rows=sources.flatMap(s=>s.lines??[]),faces=scene?.faces;
 if(!faces?.length||!rows.length)return {scene,stats};
 const used=new Set(),order=[...rows].sort((a,b)=>Number(b.role==='registered-photo')-Number(a.role==='registered-photo')||b.score-a.score);
 let tagged=[],extra=0;
 const weak=new Set(scene.reviewSurfaceEvidence?.inferred??[]);
 for(const [i,f] of faces.entries()){
  let kids=null,cut=null;
  if(extra<maxSplits*2&&!weak.has(i)&&stats.registeredCuts+stats.aerialCuts+stats.satelliteCuts<maxSplits)for(const l of order){
   if(!canUse(f,l,span))continue;
   kids=split(f.slice(0,3),l,l.role==='registered-photo'?uv:xy);if(kids){cut=l;break;}
  }
  if(kids){
   extra+=kids.length-1;stats[cut.role==='registered-photo'?'registeredCuts':cut.role==='satellite-ortho'?'satelliteCuts':'aerialCuts']++;
   if(cut.kind==='shade')stats.shadeCuts++;
   if(cut.source)used.add(cut.source);
   tagged.push(...kids.map(k=>({f:f.length===4?[...k,f[3]]:k,cut:true,weak:false})));
  }else tagged.push({f,weak:weak.has(i)});
 }
 if(!extra)return {scene,stats};
 // Reserve existing slopes/UV and new regions before flat untextured ground.
 for(let i=tagged.length-1;i>=0&&tagged.length>max;i--){
  const a=tagged[i],q=a.f.slice(0,3);
  if(!a.weak&&!a.cut&&a.f.length!==4&&Math.abs(cross(...q.map(xy)))*span>=Math.max(1e-7,...q.map((v,j)=>Math.abs(v[2]-q[(j+1)%3][2])*Math.hypot(v[0]-q[(j+1)%3][0],v[1]-q[(j+1)%3][1])))*1.5){tagged.splice(i,1);stats.retiredFlatFaces++;}
 }
 if(tagged.length>max)return {scene,stats:{...stats,registeredCuts:0,aerialCuts:0,satelliteCuts:0,shadeCuts:0,retiredFlatFaces:0,meshBudgetBlocked:true}};
 stats.usedSources=[...used];
 const out={...scene,faces:tagged.map(x=>x.f),appearance:{...scene.appearance,faces:tagged.length}};
 if(scene.reviewSurfaceEvidence)out.reviewSurfaceEvidence={...scene.reviewSurfaceEvidence,inferred:tagged.flatMap((a,i)=>a.weak?[i]:[])};
 return {scene:out,stats};
}
export function partitionRoof(row,sources,span){
 if(row?.recoveredBuilding!==true||row.visualOnly!==true||!row.roofImageEvidence||!Array.isArray(row.ring)||!Array.isArray(row.triangles))return null;
 const f=row.roofMesh?.faces??Array.from({length:row.triangles.length/3},(_,i)=>row.triangles.slice(i*3,i*3+3).map(k=>[...row.ring[k],0]));
 const out=partitionPhotoScene({faces:f},sources.filter(s=>s.role!=='registered-photo'),span,{max:256,maxSplits:24});
 if(out.scene.faces===f)return null;
 return {mesh:{rise:row.roofMesh?.rise??0,profiles:row.roofMesh?.profiles??row.ring.map(()=>[[0,0],[1,0]]),
  boundaryPartitionOnly:!row.roofMesh||row.roofMesh.boundaryPartitionOnly===true,faces:out.scene.faces},stats:out.stats};
}
