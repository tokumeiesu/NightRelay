import {historicalFoldFaces} from './crease-epoch.mjs';
// Bounded, incremental multiview photogrammetry. Runtime only, no bundled city scenes.
import {readFile,stat,lstat,mkdir,mkdtemp,realpath,readdir,rm,unlink,open} from 'node:fs/promises';
import {resolve,relative,isAbsolute,join,sep} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {execFile,spawn} from 'node:child_process';
import {promisify} from 'node:util';
import {atomic,get,sha} from './import-map.mjs';
import {captureDescriptor,captureSources} from './auto-capture.mjs';
import {builtInAerialPrepared} from './gsi-capture-runtime.mjs';
import {mergeEpochEvidence} from './datetime-photomesh.mjs';
import {refinedMesh} from './photogrammetry-consensus.mjs';
export const captureLimits=Object.freeze({originals:48,dates:48,pairs:32,tasks:96,candidates:480});
const {originals:MAX_ORIGINALS,dates:MAX_DATES,pairs:MAX_PAIRS,tasks:MAX_TASKS,candidates:MAX_CANDIDATES}=captureLimits;
const MAX_TEXTURES=3,LEGACY_WIDE_PAIRS=18,EXTENDED_AT=25;
const WIDE_INPUT_BYTES=192*1024*1024, WIDE_ATLAS_BYTES=48*1024*1024;
const WIDE_AT=9, WITNESS_BATCH=8;
const dirName='composite-capture',cacheName='photogrammetry-v2';
const source=fileURLToPath(new URL('./capture-reconstruct.py',import.meta.url));
const worker=promisify(execFile);
const placementSource=fileURLToPath(new URL('./capture-three-view-align.py',import.meta.url));
const jointSource=fileURLToPath(new URL('./capture-multi-refine.py',import.meta.url));
const temporalSource=fileURLToPath(new URL('./capture-temporal-refine.py',import.meta.url));
const stackFile=fileURLToPath(import.meta.url);
const valid=n=>Number.isFinite(n),within=(x,l,h)=>valid(x)&&x>=l&&x<=h;
const parts=(v,n)=>Array.isArray(v)&&v.length===n&&v.every(valid);
const boundInt=(n,l,h)=>Number.isInteger(n)&&n>=l&&n<=h;
const chipSize=s=>parts(s,2)&&s.every(n=>boundInt(n,256,1600))&&s[0]*s[1]<=1600000;
const hex=v=>typeof v==='string'&&/^[a-f0-9]{64}$/.test(v);
const epoch=v=>typeof v==='string'&&/^\d{4}-\d{2}-\d{2}$/.test(v)&&!Number.isNaN(Date.parse(v))&&new Date(v).toISOString().slice(0,10)===v;
const renderedMap=/(?:ortho(?:photo|rectif)[a-z]*|mosaic|blue[ _-]?marble|s2cloudless|eoxcloudless|sentinel[- _]?2[^\n]*(?:\bl[12][ca]\b|msil[12][ca])|swissimage)/i;
const label=s=>typeof s==='string'&&s.trim()===s&&s.length>=1&&s.length<=200&&!/[\u0000-\u001f\u007f]|google|cesium\s*ion|bing|virtualearth/i.test(s);
const EXT=2**17,H=.035,MAX_FACES=3072,MAX_ASSET=8*1024*1024,MAX_IMAGE=8*1024*1024,MAX_DOC=128*1024,MAX_RESULT=2*1024*1024;
const cell=p=>p?.z===17&&boundInt(p.x,0,EXT-1)&&boundInt(p.y,0,EXT-1);
const key=p=>'17-'+p.x+'-'+p.y;
const dot=(a,b)=>a.reduce((s,x,i)=>s+x*b[i],0);
const diff=(a,b)=>a.map((x,i)=>x-b[i]);
const norm=a=>Math.hypot(...a);
const origin=(a,b)=>{
 try{
  const u=new URL(a);
  return u.protocol==='https:'&&u.hostname===b&&!u.username&&!u.password&&!u.port&&!u.search&&!u.hash&&
   !/%(?:2f|5c|2e)|\\/i.test(u.pathname)&&u.hostname.includes('.')&&
   !/^\d|^localhost|\.local$|\.internal$/.test(u.hostname)&&label(u.hostname);
 }catch{return false}
};
function credit(d){
 const sources=d.sourceAttribution??[[d.source,d.license,d.sourceURL]];
 return sources.map(([s,l,u])=>s+' | '+l+(u?' | '+u:'')).join(' ; ');
}
function sourceLink(s){
 if(s===undefined)return true;
 if(typeof s!=='string'||s.length>240||/[\u0000-\u0020]|google|cesium|apple\.com\/maps|bing\.com/i.test(s))return false;
 try{const u=new URL(s);return u.protocol==='https:'&&!u.username&&!u.password&&!u.port&&u.hostname.includes('.');}
 catch{return false}
}
const localFile=a=>typeof a==='string'&&a.length<=200&&/^[a-zA-Z0-9_./ -]+\.(?:jpeg|jpg|png)$/i.test(a)&&
  !a.split('/').some(s=>!s||s==='.'||s==='..')&&!isAbsolute(a);
function view(v,w,h,cropped=false){
 if(v?.chipSize!==undefined){if(!cropped||!chipSize(v.chipSize))return false;[w,h]=v.chipSize;}
 if(!v||Boolean(v.url)===Boolean(v.file)||!hex(v.sha256)||!(v.file?localFile(v.file):origin(v.url,v.approvedHost)))return false;
 const r=v.cameraToECEF,k=v.K,o=v.centerECEF,d=v.distortion??[0,0,0,0,0];
 if(!parts(o,3)||!within(norm(o),6300000,6500000)||![r,k].every(m=>Array.isArray(m)&&m.length===3&&m.every(b=>parts(b,3)))||
    !Array.isArray(d)||![4,5,8].includes(d.length)||!d.every(x=>within(x,-10,10)))return false;
 const det=r[0][0]*(r[1][1]*r[2][2]-r[1][2]*r[2][1])-r[0][1]*(r[1][0]*r[2][2]-r[1][2]*r[2][0])+r[0][2]*(r[1][0]*r[2][1]-r[1][1]*r[2][0]);
 return Math.abs(det-1)<1e-5&&r.every((u,i)=>r.every((s,j)=>Math.abs(dot(u,s)-(i===j?1:0))<1e-5))&&
  within(k[0][0],w*.15,w*(cropped?40:10))&&within(k[1][1],h*.15,h*(cropped?40:10))&&
  (cropped?within(k[0][2],-24*w,25*w)&&within(k[1][2],-24*h,25*h):within(k[0][2],0,w-1)&&within(k[1][2],0,h-1))&&
  Math.abs(k[0][1])<1e-8&&Math.abs(k[1][0])<1e-8&&k[2][0]===0&&k[2][1]===0&&k[2][2]===1;
}
export const LOCAL_GROUND_DATUM='JGD-orthometric-local-v1';
export function localGroundProof(g){
 return g?.method==='gsi-dem-heldout-v1'&&g.source==='GSI DEM1A'&&g.accepted===true&&
  boundInt(g.points,12,300)&&boundInt(g.cells,4,g.points)&&within(g.medianM,-.75,.75)&&within(g.p90M,0,2)&&
  within(g.xyP90M,0,2)&&within(g.reprojectionP90Px,0,.67);
}
export function validVisualPlacement(q){
 return q?.method==='coherent-visual-placement-v1'&&boundInt(q.count,5,12)&&within(q.rawMedianM,-45,45)&&
  within(q.dispersionP90M,0,10)&&within(q.rawP90M,0,120)&&within(q.offsetM,-45,45)&&Math.abs(q.offsetM+q.rawMedianM)<.002;
}
export function visualGroundProof(g){
 return g?.method==='gsi-photo-visual-v1'&&g.source==='GSI DEM1A'&&g.accepted===false&&
  boundInt(g.points,4,300)&&boundInt(g.cells,3,g.points)&&within(g.medianM,-80,80)&&within(g.p90M,0,120)&&
  within(g.xyP90M,0,8)&&within(g.reprojectionP90Px,0,1.4);
}
export function validatePhotogrammetry(d,p,{benchmark=false,allowSingle=false}={}){
 const cropped=d?.framing==='image-crop-v1',local=d?.datum===LOCAL_GROUND_DATUM;
 if(d?.visualOnly!==undefined&&(d.visualOnly!==true||!local))return false;
 if(local&&(!cropped||!(d.visualOnly?visualGroundProof(d.localGroundProof):localGroundProof(d.localGroundProof))||!(d.visualOnly?boundInt(d.views?.length,2,30):d.views?.length===2)||!d.views.every(v=>v?.poseFrame==='WGS84-xy-JGD-height-lift')||!d.visualOnly&&d.views[0].captureDate!==d.views[1].captureDate)||
    !local&&(d?.localGroundProof!==undefined||d?.views?.some?.(v=>v?.poseFrame!==undefined)))return false;
 // Approved original-image suppliers do not need to duplicate the reference
 // ground survey. This input-only state must never run standalone: joining
 // supplies an actual independent control set and every pair still verifies it.
 const supplement=allowSingle&&cropped&&d.groundAnchors===undefined&&d.anchorAuthority===undefined&&
  Array.isArray(d.views)&&d.views.length>0&&d.views.every(v=>epoch(v?.captureDate));
 const single=allowSingle&&d?.views?.length===1&&cropped&&
  (supplement||d.anchorAuthority==='independent-survey'&&d.groundAnchors?.length>=5)&&epoch(d.views[0]?.captureDate);
 if(d?.framing!==undefined&&!cropped||cropped&&!supplement&&!Array.isArray(d?.groundAnchors))return false;
 if(!cell(p)||d?.schema!==2||Boolean(d.benchmarkOnly)!==benchmark||d.patch?.z!==17||d.patch.x!==p.x||d.patch.y!==p.y||!local&&d.datum!=='WGS84-ellipsoid'||
    d.rightsConfirmed!==true||d.derivativesAllowed!==true||typeof d.noncommercial!=='boolean'||!label(d.source)||!label(d.license)||!sourceLink(d.sourceURL)||
    d.sourceAttribution!==undefined&&(!Array.isArray(d.sourceAttribution)||!boundInt(d.sourceAttribution.length,1,6)||
      !d.sourceAttribution.every(a=>Array.isArray(a)&&boundInt(a.length,2,3)&&label(a[0])&&label(a[1])&&sourceLink(a[2])&&!renderedMap.test(a.join(' '))))||credit(d).length>500||
    renderedMap.test([d.source,d.sourceURL,d.productType,d.geometryType].join(' '))||!within(d.poseErrorM,0,3)||!chipSize(d.imageSize)||
    !Array.isArray(d.views)||d.views.length<(single?1:2)||d.views.length>MAX_ORIGINALS||!d.views.every(v=>view(v,...d.imageSize,cropped))||
    new Set(d.views.map(v=>v.sha256)).size!==d.views.length)return false;
 if(d.views.some(v=>v.captureDate!==undefined)){
  // Mixed dates require independently positioned, calibrated original
  // crops and ground control. Ordinary/legacy pairs keep their old contract.
  const counts=new Map();
  for(const v of d.views){if(!epoch(v.captureDate))return false;counts.set(v.captureDate,(counts.get(v.captureDate)??0)+1);}
  if(counts.size>MAX_DATES||!supplement&&(counts.size>1&&d.groundAnchors===undefined||
     (!single&&[...counts.values()].some(n=>n<2)||counts.size>2)&&!mixedEligible(d)))return false;
 }
 if(process.env.NIGHTRELAY_NONCOMMERCIAL==='0'&&(d.noncommercial||[d.license,...(d.sourceAttribution??[]).map(a=>a[1])].some(l=>/non.?commercial|(?:^|[- ])NC(?:$|[- ])/i.test(l))))return false;
 if(d.depthRangeM!==undefined&&(!parts(d.depthRangeM,2)||!d.depthRangeM.every(x=>within(x,.2,cropped?10000:2500))||d.depthRangeM[0]>=d.depthRangeM[1]))return false;
 // Controls are supplied by an independent bare-ground survey, never mined
 // from the very mesh whose absolute datum would otherwise be in doubt.
 if(d.groundAnchors!==undefined&&(!Array.isArray(d.groundAnchors)||d.groundAnchors.length<4||d.groundAnchors.length>12||
    d.anchorAuthority!=='independent-survey'||
    !d.groundAnchors.every(a=>parts(a,3)&&within(a[0],0,1)&&within(a[1],0,1)&&within(a[2],-500,10000))))return false;
 return true;
}
function targetCenter(d){
 const p=d.patch,n=2**17,lon=((p.x+.5)/n*2-1)*Math.PI,lat=Math.atan(Math.sinh(Math.PI*(1-2*(p.y+.5)/n)));
 const z=d.groundAnchors?.map(x=>x[2]).sort((a,b)=>a-b)??[0],h=z[z.length>>1]??0;
 const a=6378137/Math.sqrt(1-.0066943799901413165*Math.sin(lat)**2);
 return [(a+h)*Math.cos(lat)*Math.cos(lon),(a+h)*Math.cos(lat)*Math.sin(lon),(a*(1-.0066943799901413165)+h)*Math.sin(lat)];
}
function mixedEligible(d){
 if(d?.framing!=='image-crop-v1'||d.anchorAuthority!=='independent-survey'||!Array.isArray(d.groundAnchors)||d.groundAnchors.length<5||
   !Array.isArray(d.views)||d.views.length<3||d.views.length>MAX_ORIGINALS||!d.views.every(v=>epoch(v?.captureDate)&&parts(v.centerECEF,3)))return false;
 const dates=new Set(d.views.map(v=>v.captureDate));if(dates.size<2||dates.size>MAX_DATES)return false;
 const origins=[];
 for(const v of d.views)if(!origins.some(q=>norm(diff(q,v.centerECEF))<.25))origins.push(v.centerECEF);
 return origins.length>=3;
}
function localPairCoverage(d,i,j){
 if(d.framing!=='image-crop-v1'||!cell(d.patch)||d.groundAnchors?.length<4)return 0;
 const n=2**17,a=d.views[i],b=d.views[j];
 const local=(c,o,up)=>{
   const v=diff(o,c.centerECEF),r=c.cameraToECEF,k=c.K;
   const along=[0,1,2].map(axis=>dot(v,r.map(row=>row[axis])));
   const [w,h]=c.chipSize??d.imageSize??[];
   if(!w||!h||!Number.isFinite(along[2])||along[2]<.25)return null;
   const q=[k[0][0]*along[0]/along[2]+k[0][2],k[1][1]*along[1]/along[2]+k[1][2]];
   if(q[0]<10||q[0]>w-10||q[1]<10||q[1]>h-10)return null;
   return {scale:Math.min(k[0][0],k[1][1])/along[2],height:-dot(v,up)/norm(v)};
 };
 let support=0;
 for(const [u,v,h] of d.groundAnchors??[]){
   const lon=((d.patch.x+u)/n*2-1)*Math.PI,lat=Math.atan(Math.sinh(Math.PI*(1-2*(d.patch.y+v)/n)));
   const up=[Math.cos(lat)*Math.cos(lon),Math.cos(lat)*Math.sin(lon),Math.sin(lat)];
   const f=6378137/Math.sqrt(1-.0066943799901413165*Math.sin(lat)**2);
   const p=[(f+h)*up[0],(f+h)*up[1],(f*(1-.0066943799901413165)+h)*up[2]];
   const l=local(a,p,up),r=local(b,p,up);
   if(!l||!r)continue;
   if(Math.min(l.height,r.height)>=-.05&&Math.min(l.height,r.height)<.36&&
      Math.min(l.scale,r.scale)>=1.5&&Math.max(l.scale,r.scale)<=4*Math.min(l.scale,r.scale))support++;
 }
 return support>=4?Math.min(1,support/8):0;
}
export function positions(d){
 const options=[],cross=[],olderCross=[];const eligible=mixedEligible(d);
 const latest=d.views.map(v=>v.captureDate??'').sort().at(-1);
 for(let i=0;i<d.views.length;i++)for(let j=i+1;j<d.views.length;j++){
   const a=d.views[i],b=d.views[j],distance=norm(diff(a.centerECEF,b.centerECEF));
   const date=a.captureDate??'';
   const look=dot(a.cameraToECEF.map(r=>r[2]),b.cameraToECEF.map(r=>r[2]));
   if(distance<.15||distance>(d.framing==='image-crop-v1'?3500:1000))continue;
   const local=localPairCoverage(d,i,j);
   if(look<(local>0?.24:.45))continue;
   const side=dot(diff(b.centerECEF,a.centerECEF),a.cameraToECEF.map(r=>r[0]));
   const score=look+Math.min(distance,200)*.001;
   if(a.captureDate!==b.captureDate){
    if(eligible&&distance>=.25){
     const [front,back]=date>b.captureDate?[i,j]:[j,i];
     const newer=d.views[front].captureDate,older=d.views[back].captureDate;
     (newer===latest?cross:olderCross).push({i:front,j:back,date:newer,otherDate:older,score,local,temporal:true,witnessOnly:newer!==latest});
    }
    continue;
   }
   options.push(d.framing==='image-crop-v1'?{i,j,score,date,local}:{i:side>=0?i:j,j:side>=0?j:i,score,date});
 }
 const dates=[...new Set(options.map(x=>x.date))].sort().reverse(),tasks=[],reverse=d.framing==='image-crop-v1';
 // The score is for scheduling only. A candidate, including a small
 // baseline, still needs separately measured pixel parallax and terrain.
 const target=reverse&&cell(d.patch)?targetCenter(d):null;
 const angle=o=>{
   if(!target)return 90;
   const a=diff(d.views[o.i].centerECEF,target),b=diff(d.views[o.j].centerECEF,target);
   const c=[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
   return Math.atan2(norm(c),dot(a,b))*180/Math.PI;
 };
 if(d.views.length>=WIDE_AT){
  const budget=d.views.length>=EXTENDED_AT||d.visualOnly&&d.views.length>=12?MAX_PAIRS:LEGACY_WIDE_PAIRS;
  const usefulCross=x=>({...x,angle:angle(x)});
  const remaining=[...options.map(usefulCross),...[...cross,...olderCross].map(usefulCross).filter(o=>o.angle>=.24&&o.angle<=80)];
  // Breadth before depth: every frame gets a chance as a ray in an unseen
  // pair, and an unseen date gets a chance before redundant coverage. No
  // provider, catalogue registration order, or capture year gets a score.
  const seen=new Set(),dateSeen=new Set(),refs=new Set(),plan=[];
  const score=o=>8*(Number(!seen.has(o.i))+Number(!seen.has(o.j)))+
    2*new Set([o.date,o.otherDate].filter(v=>v&&!dateSeen.has(v))).size+Number(!refs.has(o.i));
  const order=(a,b)=>score(b)-score(a)||b.score-a.score||
    d.views[a.i].sha256.localeCompare(d.views[b.i].sha256)||d.views[a.j].sha256.localeCompare(d.views[b.j].sha256);
  let localPlanned=0;
  while(remaining.length&&plan.length<MAX_TASKS){
   remaining.sort(order);
   // A prompt current preview must not block the cross-year search; seed
   // once with a current same-date pair when one actually exists.
   let seed=!plan.length?remaining.findIndex(o=>o.date===latest&&!o.temporal):-1;
   if(d.views.length>=EXTENDED_AT&&seed<0&&plan.length<4){
    // A wide graph of disjoint older pairs cannot corroborate any visible
    // current face by itself. Reserve a few different origins joined to a
    // visible reference before the remaining slots fan out by diversity.
    seed=remaining.findIndex(o=>o.temporal&&o.date===latest&&!seen.has(o.j));
   }
   // Reserve one in four attempts for resolvable side coverage. Other
   // attempts retain independent-view breadth and the aerial preview.
   if(seed<0&&plan.length%4===1&&localPlanned<Math.ceil(budget/4))
     seed=remaining.findIndex(o=>o.local>0&&(o.date===latest||!remaining.some(k=>k.date===latest&&k.local>0)));
   let [o]=remaining.splice(seed<0?0:seed,1);
   if(o.local>0)localPlanned++;
   if(reverse&&!o.temporal&&refs.has(o.i)&&!refs.has(o.j))o={...o,i:o.j,j:o.i};
   plan.push(o);seen.add(o.i);seen.add(o.j);refs.add(o.i);
   if(o.date)dateSeen.add(o.date);if(o.otherDate)dateSeen.add(o.otherDate);
   if(plan.length>=budget&&seen.size===d.views.length)break;
  }
  const retries=reverse?plan.filter(o=>!o.temporal).map(o=>({...o,i:o.j,j:o.i})):[];
  return [...plan,...retries].slice(0,MAX_TASKS);
 }
 for(const [ord,date] of dates.entries()){
  const remaining=options.filter(o=>o.date===date).map(o=>({...o,angle:angle(o)})), seen=new Set(), refs=new Set();
  const range=Math.min(remaining.length,ord>0?1:date?(cross.length?4:8-(dates.length>1?1:0)):2);
  let triedFine=false;
  for(let n=0;n<range;n++){
   const usefulFine=o=>target&&o.angle>=.24&&o.angle<1.8;
   remaining.sort((a,b)=>
    ((n===2&&!triedFine?Number(usefulFine(b))-Number(usefulFine(a)):0))||
    ((!seen.has(b.i))+(!seen.has(b.j)))-((!seen.has(a.i))+(!seen.has(a.j)))||
    ((n===1)?b.local-a.local:0)||b.score-a.score||a.i-b.i||a.j-b.j);
   let o=remaining.shift();
   if(reverse&&refs.has(o.i)&&!refs.has(o.j))o={...o,i:o.j,j:o.i};
   refs.add(o.i);seen.add(o.i);seen.add(o.j);triedFine||=Boolean(usefulFine(o));
   tasks.push(o);
   // Try opposite reference only if the first ordering failed. A reversed
   // processing of the same exposures must never count as a new observation.
   if(reverse)tasks.push({...o,i:o.j,j:o.i,score:o.score-1e-8});
  }
 }
 // Give each independent pose a chance before repeating a pair.
 const done=[],seen=new Set(),usedDates=new Set(),refs=new Set();
 const possible=cross.map(o=>({...o,angle:angle(o)})).filter(o=>o.angle>=.24&&o.angle<=80.);
 const historicalWitnesses=olderCross.map(o=>({...o,angle:angle(o)})).filter(o=>o.angle>=.24&&o.angle<=80.);
 let triedNarrow=false;
 const narrow=o=>o.angle>=.24&&o.angle<1.8;
 while(possible.length&&done.length<6){
  const score=o=>(!seen.has(o.i))+(!seen.has(o.j))+(!usedDates.has(o.otherDate)?1:0)+(!refs.has(o.i)?1:0);
  possible.sort((a,b)=>(done.length===2&&!triedNarrow?Number(narrow(b))-Number(narrow(a)):0)||
    score(b)-score(a)||b.score-a.score||b.otherDate.localeCompare(a.otherDate)||a.i-b.i||a.j-b.j);
  const a=possible.shift();done.push(a);seen.add(a.i);seen.add(a.j);usedDates.add(a.otherDate);refs.add(a.i);triedNarrow||=narrow(a);
 }
 const literal=tasks.filter(t=>t.date===latest),historical=tasks.filter(t=>t.date!==latest);
 if(!done.length)return [...literal,...historical].slice(0,16);
 // Existing latest-date primary observations start the scene. Schedule
 // mixed-date angular diversity before repeating failed orientations;
 // purely old pairs may corroborate but are never display candidates.
 const front=[],retries=[],directions=new Set();
 for(const pair of literal){
  const id=[pair.i,pair.j].sort().join(':');
  (directions.has(id)?retries:front).push(pair);directions.add(id);
 }
 historicalWitnesses.sort((a,b)=>
   ((!seen.has(b.i))+(!seen.has(b.j)))-((!seen.has(a.i))+(!seen.has(a.j)))||b.score-a.score||a.i-b.i||a.j-b.j);
 const old=done.length>=2?historicalWitnesses.slice(0,2):[];
 return [...front.slice(0,2),...done.slice(0,3),...old.slice(0,1),...front.slice(2),...done.slice(3),...old.slice(1),...retries,...historical].slice(0,18);
}
async function bytes(path,max){
 const i=await lstat(path);if(!i.isFile()||i.size<1||i.size>max)throw Error('photo input length');
 const b=await readFile(path);if(!b.length||b.length>max)throw Error('photo file changed size');return b;
}
function credibleBase(root,path){
 const r=relative(root,path);return !!r&&!isAbsolute(r)&&r!=='..'&&!r.startsWith('..'+sep);
}
async function identity(folder,v){
 if(v.url)return v.sha256;
 const root=await realpath(folder),path=await realpath(resolve(folder,v.file));
 if(!credibleBase(root,path))throw Error('photo outside source folder');
 const s=await lstat(path);
 if(!s.isFile()||s.size<=0||s.size>MAX_ASSET)throw Error('photo input length');
 return [v.sha256,s.size,s.mtimeMs,s.ctimeMs];
}
async function acquire(folder,v,cache,fetch){
 if(v.file){
  const path=await realpath(resolve(folder,v.file)),root=await realpath(folder);
  if(!credibleBase(root,path))throw Error('photo outside source folder');
  const b=await bytes(path,MAX_ASSET);if(sha(b)!==v.sha256)throw Error('local image SHA-256 mismatch');return b;
 }
 const file=resolve(cache,v.sha256+'.image');
 try{const b=await bytes(file,MAX_ASSET);if(sha(b)===v.sha256)return b;}catch{}
 if(process.env.NIGHTRELAY_OFFLINE==='1')throw Error('photo not cached offline');
 const b=await fetch(v.url,v.approvedHost,MAX_ASSET,4500);
 if(!Buffer.isBuffer(b)||b.length<1||b.length>MAX_ASSET||sha(b)!==v.sha256)throw Error('source image SHA-256 mismatch');
 await mkdir(cache,{recursive:true});await atomic(file,b);return b;
}
async function trimAssets(folder){
 try{
  const all=(await readdir(folder)).filter(f=>/^[a-f0-9]{64}\.image$/.test(f));
  if(!all.length)return;
  const rows=[];
  for(const f of all.slice(0,1600)){const p=resolve(folder,f),s=await lstat(p).catch(()=>null);if(s?.isFile())rows.push({p,t:s.mtimeMs,n:s.size});}
  rows.sort((a,b)=>b.t-a.t);let total=0;
  for(let i=0;i<rows.length;i++)if((total+=rows[i].n)>220*1024*1024||i>=95)await unlink(rows[i].p).catch(()=>{});
 }catch{}
}
const spanFor=p=>40075016.68557849*Math.cos(Math.atan(Math.sinh(Math.PI*(1-2*(p.y+.5)/EXT))))/EXT;
const rgb=q=>boundInt(q,0,255);
const vertex=(v,halo)=>parts(v,6)&&within(v[0],-halo,1+halo)&&within(v[1],-halo,1+halo)&&within(v[2],-500,10000)&&v.slice(3).every(rgb);
function normal(a,b,c,span){
 const u=diff(b.slice(0,3),a.slice(0,3)),v=diff(c.slice(0,3),a.slice(0,3));
 u[0]*=span;u[1]*=span;v[0]*=span;v[1]*=span;
 const n=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]];
 const len=norm(n);
 return len>=.0013?n.map(x=>x/len):null;
}
function clipOn(poly,axis,bound,greater){
 if(poly.length<3)return [];
 const inside=v=>greater?v[axis]>=bound:v[axis]<=bound;
 const out=[];
 for(let i=0;i<poly.length;i++){
   const old=poly[(i+poly.length-1)%poly.length],q=poly[i],a=inside(old),b=inside(q);
   if(a!==b){
     // Stable endpoint order makes the same crossing produce identical UV,
     // altitude and RGB in both adjacent copies (south/east owner is half-open).
     const x=old[axis]<q[axis]?old:q,y=x===old?q:old;
     const t=(bound-x[axis])/(y[axis]-x[axis]);
     const p=x.map((v,k)=>v+(y[k]-v)*t);p[axis]=bound;out.push(p);
   }
   if(b)out.push(q);
 }
 return out;
}
export function clippedTriangles(a,p){
 let points=a;
 for(const [axis,bound,greater] of [[0,0,true],[0,1,false],[1,0,true],[1,1,false]])points=clipOn(points,axis,bound,greater);
 // East/south edge itself belongs to the next tile. Intersected edges remain
 // in both copies with identical endpoints; no invented skirts or skirts in water.
 if(points.length<3||[0,1].some(k=>points.every(v=>v[k]===1)))return [];
 const q=points.map(v=>{
  const a=v.slice(0,6).map((x,i)=>i<2?Number(x.toFixed(9)):i===2?Number(x.toFixed(4)):Math.min(255,Math.max(0,Math.round(x))));
  // Crop in the common world plane; carry homogeneous source UVs to
  // newly cut edges, not a 2D affine UV guessed from geographic position.
  if(v.length===9&&within(v[8],.1,3000)){
   const uv=[v[6]/v[8],v[7]/v[8]].map(x=>Number(x.toFixed(9)));
   if(uv.every(x=>within(x,0,1)))a.push(...uv);
  }
  return a;
 });
 const s=spanFor(p),out=[];
 for(let i=1;i+1<q.length;i++){
   const a=[q[0],q[i],q[i+1]];if(normal(...a,s))out.push(a);
 }
 return out;
}
function pngInfo(data){
 if(!Buffer.isBuffer(data)||data.length<46||data.length>MAX_IMAGE||
    data.subarray(0,8).toString('hex')!=='89504e470d0a1a0a'||data.readUInt32BE(8)!==13||
    data.subarray(12,16).toString('ascii')!=='IHDR'||data[24]!==8||data[25]!==6||
    data.subarray(data.length-12,data.length-4).toString('hex')!=='0000000049454e44')return null;
 const width=data.readUInt32BE(16),height=data.readUInt32BE(20);
 return boundInt(width,4,1600)&&boundInt(height,4,1600)&&width*height<=1600000?
   {width,height,sha256:sha(data),format:'png'}:null;
}
function textureInfo(m,bytes){
 const manifest=pngInfo(bytes);
 if(!manifest||m.textureBasis!=='rectified-verified-reference-v1'||!parts(m.textureSize,2)||
    m.textureSize[0]!==manifest.width||m.textureSize[1]!==manifest.height||
    !boundInt(m.texturePixels,8,manifest.width*manifest.height)||
    !Array.isArray(m.uv)||m.uv.length!==m.vertices.length||
    !Array.isArray(m.uvDepth)||m.uvDepth.length!==m.vertices.length||
    !Array.isArray(m.texturedFaces)||m.texturedFaces.length>m.triangles.length||
    !m.texturedFaces.every((i,j)=>boundInt(i,0,m.triangles.length-1)&&(j===0||i>m.texturedFaces[j-1])))return null;
 return {manifest,faces:new Set(m.texturedFaces),bytes};
}
const unitUV=a=>parts(a,2)&&a.every(n=>within(n,0,1));
function angleEvidence(s,preview=false){
 const fine=s?.angleTier==='reciprocal-subpixel',side=s?.angleTier==='local-side';
 if(!s||!boundInt(s.angleSupportAnchors,4,12)||!within(s.raySeparationMedianDeg,fine?.24:side?.65:1.,180)||
    !within(s.reliefSignalPxPerMP25,fine?.125:.33333,1000))return null;
 const a={anchors:s.angleSupportAnchors,separationDeg:s.raySeparationMedianDeg,pxPerMeter:s.reliefSignalPxPerMP25};
 if(side)return (preview||within(s.terrainMedianM,0,.9))&&s.orientationHoldout>=15?{...a,tier:"local-side"}:null;
 if(!fine)return a;
 if(!boundInt(s.subpixelVerifiedPixels,360,s.acceptedPixels)||!within(s.subpixelClosureMedianPx,0,.24)||
    !within(s.subpixelEnvelopeP75Px,.13,.38)||!preview&&(!boundInt(s.terrainChecks,5,12)||!within(s.terrainMedianM,0,1.25))||
    !boundInt(s.orientationHoldout,18,1500)||!within(s.orientationHoldoutPx,0,.40)||!within(s.epipolarMedianPx,0,.40))return null;
 return {...a,tier:'reciprocal-subpixel',verifiedPixels:s.subpixelVerifiedPixels,
   closurePx:s.subpixelClosureMedianPx,envelopePx:s.subpixelEnvelopeP75Px};
}
function validatedAngle(a){
 const weak=a?.tier==='reciprocal-subpixel',side=a?.tier==='local-side';
 return boundInt(a?.anchors,4,12)&&within(a?.separationDeg,weak?.24:side?.65:1,180)&&within(a?.pxPerMeter,weak?.125:.33333,1000)&&
 (!weak||boundInt(a.verifiedPixels,360,1600000)&&within(a.closurePx,0,.24)&&within(a.envelopePx,.13,.38));
}
function measuredPair(result,p,atlas,{cropped=false,support=[],admitted=null,preview=false}={}){
 const m=result?.captureMesh,s=result?.stats,angleProof=cropped?angleEvidence(s,preview):null;
 if(preview!==Boolean(s?.gfVisualOnly))return null;
 if(m?.schema!==1||!within(m.maxDepthEnvelopeM,0,preview?8:1.5)||
   s?.reconstructionMode!=='visual-photogrammetry-v2'||!boundInt(s.features,24,4000)||
   (cropped&&((!preview&&(!boundInt(s.terrainChecks,4,12)||!within(s.terrainMedianM,0,2.7)))||!boundInt(s.orientationHoldout,15,1500)||!within(s.orientationHoldoutPx,0,.67)||
      !angleProof))||
   !within(s.epipolarMedianPx,0,.65)||!boundInt(s.acceptedPixels,100,1600000)||
   !Array.isArray(m.vertices)||m.vertices.length>4096||m.vertices.length<3||m.vertices.some(v=>!vertex(v,H))||
   !Array.isArray(m.triangles)||m.triangles.length>3072||m.triangles.some(t=>
    !Array.isArray(t)||t.length!==3||new Set(t).size!==3||!t.every(i=>boundInt(i,0,m.vertices.length-1))))return null;
 if(m.sourceColourBasis!=='rectified-observed-vertices-v1'||!Array.isArray(m.sourceColourFaces)||
    m.sourceColourFaces.length>m.triangles.length||!m.sourceColourFaces.every((v,i,a)=>boundInt(v,0,m.triangles.length-1)&&(!i||a[i-1]<v)))return null;
 const originalColour=new Set(m.sourceColourFaces);
 const faces=[],faceSupport=[],faceInference=[],texture=textureInfo(m,atlas);
 const weakRows=preview&&Array.isArray(m.reviewInferredFaces)?m.reviewInferredFaces:[];
 if(weakRows.length>m.triangles.length||!weakRows.every((v,i)=>boundInt(v,0,m.triangles.length-1)&&(!i||weakRows[i-1]<v)))return null;
 const inferred=new Set(weakRows);
 const span=spanFor(p);
 for(const [n,t] of m.triangles.entries()){
  if(!originalColour.has(n)||admitted&&!admitted.has(n))continue;
  const a=t.map(i=>m.vertices[i]);
  if(a.some((q,i)=>{const o=a[(i+1)%3];return Math.hypot((q[0]-o[0])*span,(q[1]-o[1])*span,q[2]-o[2])>20.05}))continue;
  const supported=texture?.faces.has(n)&&t.every(i=>unitUV(m.uv[i])&&within(m.uvDepth[i],.1,10000));
  const uvScale=supported?Math.max(1,...t.map(i=>m.uvDepth[i]/2400)):1;
  const work=supported?t.map((i,j)=>{
   const z=m.uvDepth[i]/uvScale;return [...a[j],m.uv[i][0]*z,m.uv[i][1]*z,z];
  }):a;
  for(const row of clippedTriangles(work,p)){
   faceSupport.push(inferred.has(n)?0:support[n]??2);faceInference.push(inferred.has(n));
   faces.push(row.every(v=>v.length===8)?row:row.map(v=>v.slice(0,6)));
  }
 }
 return faces.length>=4?{faces,faceSupport,faceInference,texture,validPixels:s.acceptedPixels,relativeUncertaintyM:m.maxDepthEnvelopeM,
   ...(cropped?{angleProof}:{})}:null;
}
function merged(allPairs,p,review=false){
 const pairs=[...allPairs].sort((a,b)=>Number(Boolean(a.temporal))-Number(Boolean(b.temporal))||Number(a.angleProof?.tier==='reciprocal-subpixel')-Number(b.angleProof?.tier==='reciprocal-subpixel'));
 // Distinct walls cannot be deduplicated by an unsigned normal alone.
 const faces=[],textures=[],cells=new Map(),slots=new Map(),span=spanFor(p);
 const hasJoint=pairs.some(q=>q.faceSupport?.some(n=>n>=3));
 let chosen=[];
 // Keep the original evidence priority between classes. Within a class,
 // even two valid pairs take turns so one camera direction cannot spend
 // the entire render budget before another direction reaches its own face.
 const rank=q=>2*Number(Boolean(q.temporal))+Number(q.angleProof?.tier==='reciprocal-subpixel');
 for(let tier=0;tier<4;tier++){
  const orders=pairs.flatMap((q,i)=>{
   if(rank(q)!==tier)return [];
   const order=q.faces.map((_,j)=>[i,j]);
   if(q.angleProof?.tier!=='local-side')return [order];
   const steep=[],other=[];
   for(const u of order){const n=normal(...q.faces[u[1]],span);(n&&Math.abs(n[2])<=.42?steep:other).push(u);}
   const mixed=[];
   // Interleave actual side samples independently of absolute elevation;
   // a low vertical object is eligible as geometry, not called a building.
   for(let k=0;k<Math.max(steep.length,other.length);k++){
    if(steep[k])mixed.push(steep[k]);if(other[k])mixed.push(other[k]);
   }
   return [mixed];
  });
  if(orders.length<2)chosen.push(...orders.flat());
  else for(let i=0;i<Math.max(...orders.map(row=>row.length));i++)
   for(const row of orders)if(i<row.length)chosen.push(row[i]);
 }
 if(review){
  const separated=[[],[],[],[]];
  for(const [i,j] of chosen){
   const q=pairs[i],f=q.faces[j],n=normal(...f,span);
   const rank=q.faceInference?.[j]?2:n&&Math.abs(n[2])<=.58?0:f[0].length===8?1:3;
   separated[rank].push([i,j]);
  }
  // Confirmed steep faces are not budgeted away by background. Reserve a
  // bounded second block for detailed photo UV and a smaller one for hypotheses.
  const keep=[384,896,144];
  chosen=[...separated.slice(0,3).flatMap((list,i)=>list.slice(0,keep[i])),
   ...separated[0].slice(keep[0]),...separated[3],...separated[1].slice(keep[1])];
 }
 let confirmedFaces=0,confirmedWalls=0,maxSources=0,temporalFaces=0;const reviewInferred=[];
 const temporalInputs=new Set(),temporalDates=new Set(),contributing=new Set(),contributingPairs=new Map();
 for(const [origin,id] of chosen){
   const batch=pairs[origin],f=batch.faces[id],n=normal(...f,span);if(!n)continue;
   const center=[0,1,2].map(i=>(f[0][i]+f[1][i]+f[2][i])/3);
   const a=[center[0]*span,center[1]*span,center[2]],bin=a.map(x=>Math.floor(x/.65));
   const inferred=Boolean(batch.faceInference?.[id]);
   const support=batch.faceSupport?.[id]??2,weak=inferred||batch.temporal||batch.angleProof?.tier==='reciprocal-subpixel';
   let duplicate=false;const zRange=weak?2:1;
   for(let x=-1;x<=1&&!duplicate;x++)for(let y=-1;y<=1&&!duplicate;y++)for(let z=-zRange;z<=zRange&&!duplicate;z++){
     const from=cells.get((bin[0]+x)+','+(bin[1]+y)+','+(bin[2]+z))??[];
     duplicate=from.some(q=>{
      if(q.origin===origin||dot(n,q.n)<=.87)return false;
      const delta=diff(a,q.a),normalShift=Math.abs(dot(n,delta));
      // A weaker pair supplements uncovered sides rather than replacing a
      // stronger surface (or producing a second ghost at a nearby depth).
      if(weak&&!q.weak)return normalShift<=.86&&norm(delta.map((v,i)=>v-dot(n,delta)*n[i]))<.55;
      return norm(delta)<.62&&(!hasJoint||normalShift<.20);
     });
   }
   if(duplicate)continue;
   const key=bin.join(',');if(!cells.has(key))cells.set(key,[]);cells.get(key).push({origin,n,a,weak});
   if(f[0].length===8&&batch.texture){
    if(!slots.has(origin)&&textures.length<MAX_TEXTURES){slots.set(origin,textures.length);textures.push(batch.texture);}
   }
   if(inferred)reviewInferred.push(faces.length);
   faces.push(f[0].length===8&&slots.has(origin)?[...f,slots.get(origin)]:f.map(v=>v.slice(0,6)));
   for(const v of batch.proofCameras??batch.cameras??[])contributing.add(v);
   contributingPairs.set(batch,(contributingPairs.get(batch)??0)+1);
   if(batch.temporal){
     temporalFaces++;
     for(const i of batch.proofCameras)temporalInputs.add(i);
     for(const date of batch.proofDates)temporalDates.add(date);
   }else if(support>=3){confirmedFaces++;if(Math.abs(n[2])<.42)confirmedWalls++;}
   maxSources=Math.max(maxSources,support);
   if(faces.length>=MAX_FACES)break;
 }
 return {faces,textures,reviewInferred,confirmedFaces,confirmedWalls,maxSources,temporalFaces,contributing,contributingPairs,temporalViews:temporalInputs.size,temporalDates:[...temporalDates].sort()};
}
export function combineDatedPhotogrammetry(pairs,p,{visualOnly=false}={}){
 if(visualOnly){
  const live=merged(pairs,p,true);
  return {...live,historicalTextures:0,historicalFolds:{supplementary:0,confirmed:0,conflicts:0,ridges:0,valleys:0}};
 }
 // Execution order only reflects which pairs completed first. A successful
 // older witness must not become the displayed scene over a verified
 // current surface from a different camera pair.
 const current=pairs.map(q=>q.captureDate??'').sort().at(-1)??'';
 const live=merged(pairs.filter(q=>(q.captureDate??'')===current),p);
 let historicalTextures=0;
 // These pairs passed capture geometry separately in their own epoch.
 // Prioritize newest valid side before older evidence, without overwriting a
 // contradictory current face. Only the first ring of independently measured
 // faces touching current ground-registered geometry can supplement it.
 const archives=pairs.filter(q=>q.captureDate&&q.captureDate<current&&!q.temporal&&q.historyFold===true)
   .sort((a,b)=>b.captureDate.localeCompare(a.captureDate)||a.index-b.index);
 const folds=historicalFoldFaces(live.faces,pairs.filter(q=>q.captureDate===current).every(q=>q.historyFold===true)?archives:[],spanFor(p),Math.max(0,Math.min(96,MAX_FACES-live.faces.length)));
 let supplementary=0;
 // In addition to the pair that supplied geometry, check every admitted
 // camera pair for matching real pixels, even if temporal depth already
 // verified some other face. A rejected/ambiguous match never supplies UVs.
 const candidates=pairs.filter(q=>q.texture).map(q=>{
   const snapshots=q.faces.map(f=>f[0]?.length===8?[...f,0]:f);
   const matches=mergeEpochEvidence(live.faces,snapshots,spanFor(p));
   return {q,snapshots,matches};
 }).filter(c=>c.matches.length);
 // Respect the existing GPU slot budget. A new image goes to the view
 // covering most still-untextured faces, not the first date/provider.
 while(candidates.length){
  for(const c of candidates)c.matches=c.matches.filter(m=>live.faces[m.primaryIndex].length===3);
  const slot=c=>live.textures.findIndex(t=>t.manifest.sha256===c.q.texture.manifest.sha256);
  candidates.sort((a,b)=>Number(slot(b)>=0)-Number(slot(a)>=0)||b.matches.length-a.matches.length||
    a.q.texture.manifest.sha256.localeCompare(b.q.texture.manifest.sha256));
  const {q,snapshots,matches}=candidates.shift();
  if(!matches.length)continue;
  let target=live.textures.findIndex(t=>t.manifest.sha256===q.texture.manifest.sha256);
  if(target<0){if(live.textures.length>=MAX_TEXTURES)continue;target=live.textures.push(q.texture)-1;}
  for(const {primaryIndex,olderIndex,order} of matches){
   const f=live.faces[primaryIndex];
   // Retain the exact current geometry/RGB for fallback (including white
   // and black); only replace absent UVs with a matched original photo.
   live.faces[primaryIndex]=[...f.map((v,i)=>[...v,...snapshots[olderIndex][order[i]].slice(6,8)]),target];
  }
  for(const v of q.proofCameras??q.cameras??[])live.contributing.add(v);
  if(q.captureDate&&q.captureDate!==current)historicalTextures+=matches.length;
 }
 for(const {group,index} of folds.faces){
   const f=group.faces[index];
   let slot=-1;
   if(f[0].length===8&&group.texture){
    slot=live.textures.findIndex(t=>t.manifest.sha256===group.texture.manifest.sha256);
    if(slot<0&&live.textures.length<MAX_TEXTURES)slot=live.textures.push(group.texture)-1;
   }
   live.faces.push(slot>=0?[...f,slot]:f.map(v=>v.slice(0,6)));
   for(const id of group.cameras)live.contributing.add(id);
   supplementary++;
 }
 return {...live,historicalTextures,historicalFolds:{supplementary,confirmed:folds.matched,conflicts:folds.conflicts,ridges:folds.ridges,valleys:folds.valleys},captureDate:current};
}
function validAtlas(a){
 return a?.format==='png'&&hex(a.sha256)&&boundInt(a.width,4,1600)&&boundInt(a.height,4,1600)&&a.width*a.height<=1600000;
}
function renderFace(f,allowed){
 if(!Array.isArray(f)||(f.length!==3&&f.length!==4))return false;
 if(f.length===3)return f.every(v=>vertex(v,0));
 return boundInt(f[3],0,allowed-1)&&f.slice(0,3).every(v=>Array.isArray(v)&&v.length===8&&vertex(v.slice(0,6),0)&&unitUV(v.slice(6)));
}
function validateOutput(value,d,p,id){
 const s=value?.scene;
 if(!s||s.schema!==1||s.datum!==d.datum||s.method!=='calibrated-multiview'||s.id!==id||
   s.credit!==credit(d)||!Array.isArray(s.faces)||s.faces.length<4||s.faces.length>MAX_FACES||
   s.appearance?.method!=='depth-aligned-original-rgb-v1'||s.appearance.faces!==s.faces.length||
   !Array.isArray(s.textures??[])||(s.textures??[]).length>MAX_TEXTURES||(s.textures??[]).some(a=>!validAtlas(a))||
   s.faces.some(f=>!renderFace(f,s.textures?.length??0))||
   JSON.stringify(s.groundAnchors??[])!==JSON.stringify(d.groundAnchors??[])||
   JSON.stringify(s.localGroundProof??null)!==JSON.stringify(d.localGroundProof??null)||Boolean(s.visualOnly)!==Boolean(d.visualOnly)||s.visualPlacement!==undefined&&(!d.visualOnly||!validVisualPlacement(s.visualPlacement))||
   (s.reviewSurfaceEvidence!==undefined&&(!d.visualOnly||s.reviewSurfaceEvidence?.method!=='reciprocal-local-side-hypothesis-v1'||!Array.isArray(s.reviewSurfaceEvidence?.inferred)||s.reviewSurfaceEvidence.inferred.length>144||!s.reviewSurfaceEvidence.inferred.every((n,i,a)=>boundInt(n,0,s.faces.length-1)&&(!i||a[i-1]<n))))||
   !boundInt(value.pairs,1,MAX_PAIRS)||d.framing==='image-crop-v1'&&(!Array.isArray(value.angleProof)||value.angleProof.length!==value.pairs||
      value.angleProof.some(a=>!validatedAngle(a)))||
   !boundInt(value.depthPixels,100,MAX_PAIRS*1600000)||!within(value.relativeUncertaintyM,0,d.visualOnly?8:1.5)||
   s.coverage!==undefined&&(!boundInt(s.coverage.views,2,MAX_ORIGINALS)||!boundInt(s.coverage.available,s.coverage.views,MAX_ORIGINALS)||
    !boundInt(s.coverage.sectors,1,64)||!boundInt(s.coverage.smallAnglePairs,0,value.pairs)||
    s.coverage.smallAnglePairs!==(value.angleProof??[]).filter(a=>a.tier==='reciprocal-subpixel').length||
    s.coverage.localSidePairs!==(value.angleProof??[]).filter(a=>a.tier==='local-side').length||
    !boundInt(s.coverage.steepFaces,0,s.faces.length)))return null;
 const scan=value.search;
 if(!scan||!boundInt(scan.plannedPairs,1,MAX_TASKS)||!boundInt(scan.testedPairs,value.pairs,MAX_TASKS)||
   !boundInt(scan.qualifiedPairs,value.pairs,Math.min(MAX_PAIRS,scan.testedPairs,scan.plannedPairs))||
   typeof scan.byteLimited!=='boolean'||typeof scan.timeLimited!=='boolean')return null;
 const obs=s.observations;
 if(!obs||!boundInt(obs.candidates,d.views.length,MAX_CANDIDATES)||obs.registered!==d.views.length||
   !boundInt(obs.attempted,2,obs.registered)||!boundInt(obs.contributed,2,obs.attempted))return null;
 if(s.temporal!==undefined&&(!mixedEligible(d)||s.temporal.method!=='cross-epoch-stable-depth-v1'||
   !boundInt(s.temporal.faces,1,s.faces.length)||!boundInt(s.temporal.views,3,MAX_ORIGINALS)||
   !Array.isArray(s.temporal.dates)||!boundInt(s.temporal.dates.length,2,MAX_DATES)||
   !s.temporal.dates.every((v,i)=>epoch(v)&&d.views.some(q=>q.captureDate===v)&&(i===0||v>s.temporal.dates[i-1]))||
   s.temporal.dates.at(-1)!==s.captureDate))return null;
 if(s.fusion!==undefined&&(!boundInt(s.fusion.confirmedFaces,1,s.faces.length)||
   !boundInt(s.fusion.confirmedWalls,0,s.fusion.confirmedFaces)||!boundInt(s.fusion.maxSources,3,MAX_ORIGINALS)||
   !boundInt(s.fusion.movedVertices,0,MAX_PAIRS*1536)||s.fusion.method!=='same-day-consensus-depth-v1'))return null;
 return s;
}
function matchingAtlas(manifest,b){
 const p=pngInfo(b);return p?.width===manifest.width&&p.height===manifest.height&&p.sha256===manifest.sha256;
}
async function outputResult(scene,value,store,status,cache,partial=false){
 const atlases=[];
 const slots=await Promise.all((scene.textures??[]).map(async (m,i)=>{
  try{const b=await bytes(resolve(store,(partial?'partial-photo-':'photo-')+i+'.png'),MAX_IMAGE);if(matchingAtlas(m,b))return {m,b};}catch{}
  return null;
 }));
 const remap=slots.map(r=>{if(!r)return -1;atlases.push(r);return atlases.length-1;});
 if(slots.some(r=>!r)){
  // The mesh and exact vertex RGB are still verified and usable when an
  // optional PNG is missing, damaged, or incompatible.
  scene={...scene,textures:atlases.map(t=>t.m),faces:scene.faces.map(f=>f.length===3?f:
   remap[f[3]]<0?f.slice(0,3).map(v=>v.slice(0,6)):[...f.slice(0,3),remap[f[3]]])};
  status+=' / image fallback';
 }
 return {status,scene,atlases,stats:compactStats({...value,texturedFaces:scene.faces.filter(f=>f.length===4).length}),cache};
}
async function runDefault(paths){
 const py=process.env.NIGHTRELAY_CAPTURE_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON;
 if(!py||!isAbsolute(py))throw Error('photogrammetry runtime unavailable');
 await worker(py,['-B',source,...paths],{timeout:14500,windowsHide:true,maxBuffer:128*1024});
}
function providerFor(v,p){
 const a=v?.coverage;
 return v?.photogrammetry===true&&v.rightsConfirmed===true&&v.derivativesAllowed===true&&
  typeof v.noncommercial==='boolean'&&(process.env.NIGHTRELAY_NONCOMMERCIAL!=='0'||!v.noncommercial)&&
  Array.isArray(a)&&a.length>0&&a.length<=64&&a.every(x=>parts(x,4)&&x.every(q=>boundInt(q,0,EXT-1))&&
   x[0]<=x[2]&&x[1]<=x[3])&&a.some(([w,n,e,s])=>p.x>=w&&p.x<=e&&p.y>=n&&p.y<=s);
}
// Each native crop retains its own pixel dimensions and intrinsics. A
// pair places these on integer working canvases without rescaling either
// source; the calibrated worker separately verifies common ground controls.
function chooseCapture(options,p){
 const parse=x=>{try{const d=JSON.parse(x.raw);return validatePhotogrammetry(d,p,{allowSingle:true})?{...x,d}:null;}catch{return null;}};
 const entries=options.map(parse).filter(Boolean);
 const candidatesCount=new Set(entries.flatMap(q=>q.d.views.map(v=>v.sha256))).size;
 for(const q of entries)q.candidatesCount=candidatesCount;
 const complete=entries.filter(({d})=>validatePhotogrammetry(d,p)&&positions(d).length).sort((a,b)=>Number(!!a.d.visualOnly)-Number(!!b.d.visualOnly));
 const primary=complete[0];
 const pool=entries.filter(({d})=>(d.datum==='WGS84-ellipsoid'||d.datum===LOCAL_GROUND_DATUM&&d.visualOnly)&&d.framing==='image-crop-v1'&&d.views.every(v=>epoch(v.captureDate)));
 const merged=[];
 // A conflicting descriptor's controls must not prevent other approved
 // sources from joining a separately verified reference survey.
 const bases=pool.filter(e=>e.d.groundAnchors?.length>=5).sort((a,b)=>Number(b===primary)-Number(a===primary));
 for(const base of bases){
  const span=spanFor(p);
  const compatible=[base,...pool.filter(e=>e!==base&&e.d.datum===base.d.datum&&(!e.d.groundAnchors||e.d.groundAnchors.every(([u,v,h])=>
    base.d.groundAnchors.every(([x,y,z])=>Math.hypot(x-u,y-v)*span>2.||Math.abs(z-h)<=1.5))))];
  if(compatible.length<2)continue;
  const views=[],roots=[],used=[],dateSet=new Set(),credits=new Map();
  const candidates=compatible.flatMap((e,g)=>e.d.views.map((v,i)=>({e,g,i,v})));
  // Distinct catalogues and epochs take turns only for breadth. Use
  // angular separation before a stable identity tie-break, not source rank
  // or date recency. Camera recency is not evidence of a new position.
  const seenProviders=new Set(),seenDates=new Set(),physical=[];
  const latest=candidates.map(x=>x.v.captureDate).sort().at(-1);
  while(candidates.length&&views.length<MAX_ORIGINALS){
   const priority=o=>(!seenProviders.has(o.g)?2:0)+(!seenDates.has(o.v.captureDate)?1:0);
   const diversity=o=>physical.length?Math.min(...physical.map(q=>norm(diff(q,o.v.centerECEF)))):0;
   candidates.sort((a,b)=>priority(b)-priority(a)||diversity(b)-diversity(a)||a.v.sha256.localeCompare(b.v.sha256));
   const t=candidates.shift(),v=t.v;
   if(views.some(x=>x.sha256===v.sha256))continue;
   const rows=t.e.d.sourceAttribution??[[t.e.d.source,t.e.d.license,...(t.e.d.sourceURL?[t.e.d.sourceURL]:[])]];
   const nextCredits=new Map([...credits,...rows.map(r=>[JSON.stringify(r),r])]);
   if(nextCredits.size>6||credit({sourceAttribution:[...nextCredits.values()]}).length>500)continue;
   // At effectively the same physical origin, two rotations/crops are not
   // independent 3D rays. Do not count the same physical pose twice.
   if(physical.some(q=>norm(diff(q,v.centerECEF))<.25))continue;
   const n=v.chipSize??t.e.d.imageSize;
   views.push({...v,chipSize:n});roots.push(t.e.folder);physical.push(v.centerECEF);used.push(t.e);
   seenProviders.add(t.g);seenDates.add(v.captureDate);dateSet.add(v.captureDate);for(const [id,row] of nextCredits)credits.set(id,row);
  }
  const contributing=[...new Set(used)];
  const attribution=[...new Map(contributing.flatMap(e=>e.d.sourceAttribution??[[e.d.source,e.d.license,...(e.d.sourceURL?[e.d.sourceURL]:[])]])
    .map(row=>[JSON.stringify(row),row])).values()];
  // Credit identity is not camera identity. A curated local flight and
  // the automatic catalog can cite the same survey but add distinct rays.
  if(contributing.length<2||attribution.length<1)continue;
  const d={...base.d,source:'Independent original exposures',license:'Source-specific rights',sourceAttribution:attribution,
   noncommercial:contributing.some(e=>e.d.noncommercial),poseErrorM:Math.max(...contributing.map(e=>e.d.poseErrorM)),views};
  delete d.sourceURL;
  if(!contributing.every(e=>JSON.stringify(e.d.depthRangeM)===JSON.stringify(base.d.depthRangeM)))delete d.depthRangeM;
  if(!validatePhotogrammetry(d,p))continue;
  const task=positions(d);
  if(!task.length||dateSet.size>1&&!task.some(t=>t.temporal)&&!task.some(t=>t.date===latest))continue;
  merged.push({d,raw:Buffer.from(JSON.stringify(d)),roots,candidatesCount,catalogs:attribution.length,dates:dateSet.size,
    score:4*task.filter(t=>t.temporal).length+views.length+(base===primary ? .01 : 0)});
 }
 merged.sort((a,b)=>b.score-a.score||b.catalogs-a.catalogs||b.dates-a.dates);
 // Never remove an independently usable capture if a collecting source
 // fails or does not add observations. It remains a fallback processing
 // pass if the joined input misses independent geometric proof.
 return {preferred:merged[0]??primary,primary:merged[0]?primary:null,inputs:entries.length};
}
const compactStats=({pairs,depthPixels,relativeUncertaintyM,texturedFaces,historicalTextures,historicalFolds,angleProof,roofCreases,scene,search,contribution,placementCorrection})=>({pairs,placementCorrection,depthPixels,relativeUncertaintyM,contribution,reviewInferredFaces:scene?.reviewSurfaceEvidence?.inferred?.length??0,texturedFaces:texturedFaces??0,historicalTextures:historicalTextures??0,historicalFolds:historicalFolds??null,angleProof:angleProof??[],roofCreases:roofCreases??[],fusion:scene?.fusion,coverage:scene?.coverage,temporal:scene?.temporal,observations:scene?.observations,search});
async function runRefinement(path){
 const py=process.env.NIGHTRELAY_CAPTURE_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON;
 if(!py||!isAbsolute(py))throw Error('photogrammetry runtime unavailable');
 const done=await worker(py,['-B',jointSource,path],{timeout:8500,windowsHide:true,maxBuffer:600*1024});
 return JSON.parse(done.stdout);
}
async function runTemporalRefinement(path){
 const py=process.env.NIGHTRELAY_CAPTURE_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON;
 if(!py||!isAbsolute(py))throw Error('photogrammetry runtime unavailable');
 const done=await worker(py,['-B',temporalSource,path],{timeout:12000,windowsHide:true,maxBuffer:224*1024});
 return JSON.parse(done.stdout);
}
export async function photogrammetry(dir,p,{fetch=get,run=runDefault,refine=runRefinement,refineTemporal=runTemporalRefinement,now=Date.now,readOnly=false,benchmark=false,builtInProvider=builtInAerialPrepared}={}){
 if(!cell(p))throw Error('photogrammetry patch');
 if(process.env.NIGHTRELAY_PHOTOGRAMMETRY==='0')return {status:'disabled'};
 const folder=resolve(dir,dirName);
 let selection,alternate,baseline,pending=false,builtinPending=false,entries=0;
 try{
  if(benchmark){
   const raw=await captureDescriptor(folder,p,fetch,{validate:(m,c)=>validatePhotogrammetry(m,c,{benchmark}),cacheOnly:true,providerTest:()=>false});
   if(!raw)return {status:'no calibrated coverage'};
   const d=JSON.parse(raw);
   if(d.schema!==2)return {status:'legacy capture only'};
   if(!validatePhotogrammetry(d,p,{benchmark}))return {status:'capture manifest rejected'};
   selection={raw,d,folder};
  }else{
   const probe=resolve(dir,cacheName,key(p),'provider-miss.json');
   const skipRemote=async registry=>{try{const r=JSON.parse(await bytes(probe,512));return r.provider===registry&&r.until>now()&&r.until<=now()+3600001;}catch{return false;}};
   const source=await captureSources(folder,p,fetch,{validate:(m,c)=>validatePhotogrammetry(m,c,{allowSingle:true}),
     providerTest:a=>providerFor(a,p),cacheOnly:readOnly,skipRemote});
   const options=[source.local,...source.descriptors].filter(Boolean).map(raw=>({raw,folder}));
   pending=source.expected>source.descriptors.length&&!(await skipRemote(source.registry))&&process.env.NIGHTRELAY_OFFLINE!=='1';
   if(!readOnly&&pending){
    await mkdir(resolve(dir,cacheName,key(p)),{recursive:true});
    await atomic(probe,JSON.stringify({provider:source.registry,until:now()+3600000}));
    pending=false;
   }
   const already=chooseCapture(options,p);
   const builtInOptions={now,fetch,validate:(m,c)=>validatePhotogrammetry(m,c)};
   const readBuiltin=async cacheOnly=>{
    try{return await builtInProvider(dir,p,{...builtInOptions,readOnly:cacheOnly});}
    catch{return {status:'original aerial catalog unavailable'};}
   };
   let builtIn=await readBuiltin(readOnly||Boolean(already.preferred));
   if(builtIn.pending&&process.env.NIGHTRELAY_OFFLINE!=='1'){
    if(readOnly)builtinPending=true;
    else if(already.preferred){
     // Make the ordinary verified scene available before a slow optional
     // supplement; this code is already in the bounded background worker.
     baseline=await buildPhotoCapture(dir,p,already.preferred,{fetch,run,refine,refineTemporal,now,readOnly,benchmark});
     if(!baseline.scene&&already.primary)
      baseline=await buildPhotoCapture(dir,p,already.primary,{fetch,run,refine,refineTemporal,now,readOnly,benchmark});
     builtIn=await readBuiltin(false);
     if(!builtIn.raw)return {...baseline,pending:baseline.pending||undefined};
    }
   }
   if(builtIn.raw)options.push({raw:builtIn.raw,folder:builtIn.folder});
   const chosen=chooseCapture(options,p);
   selection=chosen.preferred;alternate=chosen.primary;entries=chosen.inputs;
   if(!selection){
    if(pending)return {status:'provider pending',pending:true};
    if(builtIn.pending||builtIn.status!=='no calibrated coverage')return builtIn;
    if(options.length&&!entries)return {status:'capture manifest rejected'};
    return {status:entries?'not enough independent calibrated views':'no calibrated coverage'};
   }
  }
 }catch{return {status:'capture manifest rejected'}}
 if(alternate&&readOnly){
  const first=await buildPhotoCapture(dir,p,selection,{fetch,run,refine,refineTemporal,now,readOnly,benchmark});
  if(first.scene)return {...first,pending:first.pending||pending||builtinPending};
  const previous=await buildPhotoCapture(dir,p,alternate,{fetch,run,refine,refineTemporal,now,readOnly,benchmark});
  if(previous.scene)return {...previous,pending:first.pending||pending||builtinPending};
  return {...first,pending:first.pending||pending||builtinPending};
 }
 const result=await buildPhotoCapture(dir,p,selection,{fetch,run,refine,refineTemporal,now,readOnly,benchmark,keepVisible:Boolean(baseline?.scene)});
 if(!result.scene&&baseline?.scene)return baseline;
 if(!result.scene&&alternate&&!readOnly)
  return await buildPhotoCapture(dir,p,alternate,{fetch,run,refine,refineTemporal,now,readOnly,benchmark});
 return {...result,pending:result.pending||pending||builtinPending||undefined};
}
async function buildPhotoCapture(dir,p,selected,{fetch,run,refine,refineTemporal,now,readOnly,benchmark,keepVisible=false}){
 const {raw,d,folder,roots}=selected;
 const tasks=positions(d),attempted=new Set(),registered=d.views.length,wide=registered>=WIDE_AT,extended=registered>=EXTENDED_AT;
 let testedPairs=0, qualifiedPairs=0, byteLimited=false, timeLimited=false, bufferBytes=0;
 const search=()=>({plannedPairs:new Set(tasks.map(({i,j})=>i<j?i+':'+j:j+':'+i)).size,testedPairs,qualifiedPairs,byteLimited,timeLimited});
 const observations=(contributing=new Set())=>({candidates:selected.candidatesCount??registered,registered,attempted:attempted.size,contributed:contributing.size});
 if(!tasks.length)return {status:'no calibrated overlap',stats:{observations:observations(),search:search()}};
 let temp;
 try{
  const inputs=await Promise.all(d.views.map((v,i)=>identity(roots?.[i]??folder,v).catch(()=>null)));
  const fingerprint=await Promise.all([source,fileURLToPath(new URL('./capture_mesh.py',import.meta.url)),fileURLToPath(new URL('./capture_angle_admission.py',import.meta.url)),jointSource,temporalSource,placementSource,
   ...['capture_microdisparity.py','capture_crease.py','crease-epoch.mjs','capture_mv_io.py','multiview_surface.py','photogrammetry-consensus.mjs'].map(x=>fileURLToPath(new URL('./'+x,import.meta.url))),fileURLToPath(new URL('./capture_photo.py',import.meta.url)),fileURLToPath(new URL('./datetime-photomesh.mjs',import.meta.url)),fileURLToPath(import.meta.url)]
    .map(async f=>sha(await readFile(f))));
  const id=sha(JSON.stringify([sha(raw),inputs,fingerprint,process.env.NIGHTRELAY_NONCOMMERCIAL!=='0']));
  const namespace=benchmark?'photogrammetry-benchmark-v2':cacheName;
  const store=resolve(dir,namespace,key(p)),assetDir=resolve(dir,namespace,'assets');
  const resultFile=resolve(store,'result.json'),receipt=resolve(store,'receipt.json'),retry=resolve(store,'retry.json');
  try{
   const rec=JSON.parse(await bytes(receipt,4096)),b=await bytes(rec.partial===true?resolve(store,'partial-result.json'):resultFile,MAX_RESULT);
   if(rec.id===id&&sha(b)===rec.hash){
    const value=JSON.parse(b),scene=validateOutput(value,d,p,id);
    if(scene){
     if(rec.partial!==true)return outputResult(scene,value,store,'mesh cached',true);
     if(readOnly)return {...await outputResult(scene,value,store,'first verified photo surfaces; improving coverage',true,true),pending:true};
    }
   }
  }catch{}
  try{
   const r=JSON.parse(await bytes(retry,4096));if(r.id===id&&r.until>now())return {status:'stereo retry deferred',stats:{observations:r.observations??observations(),search:r.search??search()}};
  }catch{}
  if(readOnly)return {status:'calibrated reconstruction pending',pending:true,stats:{observations:observations(),search:search()}};
  await mkdir(store,{recursive:true});
  temp=await mkdtemp(join(tmpdir(),'nr-photo-mesh-'));
  const start=now(),used=new Map(),good=[],crossCandidates=[],acceptedPairs=new Set();
  let inputBytes=0,early=false;
  const photo=async i=>{
   if(!used.has(i))used.set(i,(async()=>{
     const b=await acquire(roots?.[i]??folder,d.views[i],assetDir,fetch),path=resolve(temp,'view-'+i+'.image');
     const cap=wide?WIDE_INPUT_BYTES:48*1024*1024;
     if(inputBytes+b.length>cap){byteLimited=true;throw Error('visible original byte budget');}
     inputBytes+=b.length;
     await atomic(path,b);return path;
   })());
   return await used.get(i);
  };
    const mostRecent=d.views.map(v=>v.captureDate??'').sort().at(-1);
  let corrected=null,placementProof=null,correctedPairs=0;
  // Optional bounded relative alignment. Only same-epoch registered crops
  // with separately surveyed ground controls enter; no benchmark/review
  // surface or datum is promoted. The normal stereo worker still validates
  // depth, ground, source pixels and masks before accepting any face.
  if(run===runDefault&&process.env.NIGHTRELAY_THREE_VIEW_ALIGN!=='0'&&!d.visualOnly&&
     d.framing==='image-crop-v1'&&d.datum==='WGS84-ellipsoid'&&d.anchorAuthority==='independent-survey'&&d.groundAnchors?.length>=5&&
     d.views.length===3&&mostRecent&&d.views.every(v=>v.captureDate===mostRecent)){
   try{
    const py=process.env.NIGHTRELAY_CAPTURE_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON;
    const request=resolve(temp,'three-view-request.json'),report=resolve(temp,'three-view-output.json');
    const images=await Promise.all([photo(0),photo(1),photo(2)]);
    await atomic(request,JSON.stringify({views:d.views,images}));
    await worker(py,['-B',placementSource,request,report],{timeout:8500,windowsHide:true,maxBuffer:32000});
    const reply=JSON.parse(await bytes(report,16000));
    const proof=reply.proof;
    if(reply.status==='verified'&&proof?.method==='three-view-withheld-rotation-v1'&&boundInt(proof.heldOut,12,2800)&&
       boundInt(proof.fit,24,2800)&&Array.isArray(proof.rotations)&&proof.rotations.length===3&&
       parts(proof.correctionMrad,2)&&proof.correctionMrad.every(q=>within(q,0,1.9))&&
       parts(proof.thirdAfterPx,2)&&within(proof.thirdAfterPx[0],0,1.25)&&within(proof.thirdAfterPx[1],0,2.2)&&
       parts(proof.thirdBeforePx,2)&&proof.thirdAfterPx[0]<proof.thirdBeforePx[0]*.85){
     const poses=d.views.map((v,i)=>({...v,cameraToECEF:proof.rotations[i]}));
     if(poses.every(v=>view(v,...d.imageSize,true))){
      corrected=poses;
      const {rotations,...verified}=proof;placementProof=verified;
     }
    }
   }catch{} // Original calibrated poses remain the fallback.
  }
  const useJoint=Boolean(mostRecent&&d.views.filter(v=>v.captureDate===mostRecent).length>=3);
  const useTemporal=tasks.some(q=>q.temporal);
  const cap=(d.visualOnly&&d.views.length>=12)||extended?MAX_PAIRS:wide?LEGACY_WIDE_PAIRS:(useJoint||useTemporal||d.visualOnly?12:2);
  const coverage=(src,faces)=>({views:new Set(src.flatMap(v=>v.cameras)).size,available:d.views.length,
   sectors:new Set(faces.map(f=>{const u=f.slice(0,3).reduce((z,v)=>z+v[0]/3,0),w=f.slice(0,3).reduce((z,v)=>z+v[1]/3,0);
      return Math.min(7,Math.floor(u*8))+8*Math.min(7,Math.floor(w*8));})).size,
   smallAnglePairs:src.filter(q=>q.angleProof?.tier==='reciprocal-subpixel').length,
   localSidePairs:src.filter(q=>q.angleProof?.tier==='local-side').length,
   steepFaces:faces.filter(f=>{const n=normal(...f.slice(0,3),spanFor(p));return n&&Math.abs(n[2])<=.42;}).length});
  const immediate=async q=>{
   // Commit immediately after the first independently verified current
   // pair rather than waiting for all other cameras. A separate atlas namespace
   // keeps its verified original pixels independent of the final publish.
   if(keepVisible||early||!wide&&!useJoint&&!useTemporal||!d.groundAnchors||q.captureDate!==mostRecent||q.faces.length<4)return;
   const first=merged([q],p),{faces,textures,contributing}=first;
   const scene={schema:1,datum:d.datum,...(d.visualOnly?{visualOnly:true}:{}),method:'calibrated-multiview',id,credit:credit(d),faces,appearance:{method:'depth-aligned-original-rgb-v1',faces:faces.length},textures:textures.map(t=>t.manifest),
    groundAnchors:d.groundAnchors,...(d.localGroundProof?{localGroundProof:d.localGroundProof}:{}),poseUncertaintyM:d.poseErrorM,coverage:coverage([q],faces),observations:observations(contributing),captureDate:mostRecent};
   const value={scene,search:search(),pairs:1,texturedFaces:faces.filter(f=>f.length===4).length,angleProof:q.angleProof?[q.angleProof]:[],depthPixels:q.validPixels,relativeUncertaintyM:q.relativeUncertaintyM};
   if(!validateOutput(value,d,p,id))return;
   const raw=Buffer.from(JSON.stringify(value));if(raw.length>MAX_RESULT)return;
   await Promise.all(textures.map((t,i)=>atomic(resolve(store,'partial-photo-'+i+'.png'),t.bytes)));
   await atomic(resolve(store,'partial-result.json'),raw);await atomic(receipt,JSON.stringify({id,hash:sha(raw),partial:true}));early=true;
  };
  for(const [index,{i,j,date,temporal}] of tasks.entries()){
   if(good.length+crossCandidates.length>=cap)break;
   if(now()-start>(wide&&d.visualOnly?190000:wide?125000:useJoint||useTemporal?65000:32000)){timeLimited=true;break;}
   const pairKey=i<j?i+':'+j:j+':'+i;if(acceptedPairs.has(pairKey))continue;
   try{
    const [l,r]=await Promise.all([photo(i),photo(j)]);
    const paths=[resolve(temp,'request.json'),l,r,resolve(temp,'pair-'+index+'.json'),resolve(temp,'unused.jpg'),resolve(temp,'atlas-'+index+'.png')];
    const witness=(useTemporal||useJoint&&date===mostRecent)?resolve(temp,'pair-'+index+'.npz'):null;
    const req={...d,mesh:true,left:corrected?.[i]??d.views[i],right:corrected?.[j]??d.views[j],grids:[],facades:[],fusionInput:Boolean(witness),temporalCandidate:temporal===true,temporalFusionInput:useTemporal};
    delete req.views;
        await atomic(paths[0],JSON.stringify(req));attempted.add(i);attempted.add(j);testedPairs++;
    let usedCorrection=Boolean(corrected);
    try{await run(witness?[...paths,witness]:paths);}catch(e){
     if(!usedCorrection)throw e;
     usedCorrection=false;req.left=d.views[i];req.right=d.views[j];
     await atomic(paths[0],JSON.stringify(req));await run(witness?[...paths,witness]:paths);
    }
    const body=JSON.parse(await bytes(paths[3],MAX_RESULT));
    let atlas=await bytes(paths[5],MAX_IMAGE).catch(()=>null);
    // Growing the photo candidate count must not scale held texture bytes
    // without a bound. The worker still provides observed vertex RGB when
    // no further full photo atlas fits this job's buffer.
    if(extended&&atlas&&bufferBytes+atlas.length>WIDE_ATLAS_BYTES)atlas=null;
    const pair=measuredPair(body,p,atlas,{cropped:d.framing==='image-crop-v1',preview:d.visualOnly===true});
    if(pair){
     if(usedCorrection)++correctedPairs;const dates=[d.views[i].captureDate,d.views[j].captureDate];
     const historyFold=d.framing==='image-crop-v1'&&d.groundAnchors?.length>=5&&
        body.stats.terrainChecks>=5&&within(body.stats.terrainMedianM,0,1.25)&&within(pair.relativeUncertaintyM,0,.45);
     const q={...pair,captureDate:date,index,cameras:[i,j],dates,body,atlas,witness,historyFold,temporal:temporal===true};
     if(temporal){
      const t=body.stats.temporalPair;
      if(t?.method!=='temporal-candidate-verified-v1'||JSON.stringify(t.dates)!==JSON.stringify(dates)||
       !boundInt(t.pixels,360,1600000)||!within(t.closurePx,0,.24))continue;
      if(d.visualOnly)good.push({...q,temporal:false});
      else crossCandidates.push(q);
      acceptedPairs.add(pairKey);qualifiedPairs++;bufferBytes+=atlas?.length??0;
     }else{
      good.push(q);acceptedPairs.add(pairKey);qualifiedPairs++;bufferBytes+=atlas?.length??0;await immediate(q).catch(()=>{});
     }
    }
   }catch{}
  }
  let movedVertices=0;
  const witnessRows=async rows=>{
   const out=[];
   for(const q of rows){
    const z=await stat(q.witness).catch(()=>null);
    if(z?.isFile()&&z.size>=16&&z.size<=7*1024*1024)out.push(q);
   }
   return out;
  };
  const hasGeometry=rows=>rows.length>=2&&new Set(rows.flatMap(q=>q.cameras)).size>=3;
  // Keep existing Python memory ceilings: successively evaluate <=8 pair
  // witnesses. Overlap brackets the common camera frame; a different
  // batch never lowers the pixel/projection/occlusion threshold.
  if(useJoint){
   const ready=await witnessRows(good.filter(g=>g.witness&&g.captureDate===mostRecent));
   const batches=ready.length<=WITNESS_BATCH?[ready]:[];
   if(!batches.length)for(let i=0;i<ready.length;i+=WITNESS_BATCH-2){
    const chunk=ready.slice(i,i+WITNESS_BATCH-2);
    batches.push([...chunk,...ready.filter(q=>!chunk.includes(q)).slice(0,2)]);
   }
   for(const b of batches.filter(hasGeometry))try{
    const path=resolve(temp,'joint.json');
    await atomic(path,JSON.stringify({patch:p,rows:b.map(q=>({index:q.index,date:q.captureDate,pair:q.cameras}))}));
    const fused=await refine(path);
    if(fused?.method!=='same-day-consensus-depth-v1'||!Array.isArray(fused.outputs)||fused.outputs.length>b.length)throw Error('joint fusion results');
    for(const r of fused.outputs){
     const q=b.find(g=>g.index===r?.index);if(!q||q.fused)continue;
     const r0=refinedMesh(q.body,r.corrections,spanFor(p));
     const pair=measuredPair(r0.raw,p,q.atlas,{cropped:d.framing==='image-crop-v1',support:r0.support});
     if(pair){Object.assign(q,pair,{fused:true});movedVertices+=r0.moved;}
    }
   }catch{}
  }
  if(useTemporal&&crossCandidates.length){
   const available=await witnessRows([...crossCandidates,...good].filter(q=>q.witness&&q.dates.every(epoch)));
   const focus=available.filter(q=>q.temporal&&q.captureDate===mostRecent);
   const batches=available.length<=WITNESS_BATCH?[available]:[];
   if(!batches.length)for(let i=0;i<focus.length;i+=4){
    const chosen=focus.slice(i,i+4),left=available.filter(q=>!chosen.includes(q));
    const camera=new Set(chosen.flatMap(q=>q.cameras)),dates=new Set(chosen.flatMap(q=>q.dates));
    while(chosen.length<WITNESS_BATCH&&left.length){
     const priority=q=>2*Number(q.dates.includes(mostRecent))+q.cameras.filter(c=>!camera.has(c)).length+q.dates.filter(d=>!dates.has(d)).length;
     left.sort((a,b)=>priority(b)-priority(a)||a.index-b.index);
     const q=left.shift();chosen.push(q);q.cameras.forEach(c=>camera.add(c));q.dates.forEach(d=>dates.add(d));
    }
    batches.push(chosen);
   }
   if(focus.length&&available.length>WITNESS_BATCH){
    const used=new Set(batches.flat());
    const leftover=available.filter(q=>!used.has(q));
    for(let i=0;i<leftover.length;i+=WITNESS_BATCH-2){
     const slice=leftover.slice(i,i+WITNESS_BATCH-2);
     const first=focus[(i/(WITNESS_BATCH-2))%focus.length];
     // An older-only batch may corroborate a real, already measured
     // current candidate, but can never create a new current position.
     batches.push([first,...slice,...available.filter(q=>q!==first&&!slice.includes(q)).slice(0,1)]);
    }
   }
   const byPair=new Map();
   for(const b of batches.filter(hasGeometry))try{
    const job=resolve(temp,'temporal.json');
    await atomic(job,JSON.stringify({patch:p,latest:mostRecent,rows:b.map(q=>({index:q.index,dates:q.dates,pair:q.cameras,hashes:q.cameras.map(i=>d.views[i].sha256)}))}));
    const checked=await refineTemporal(job);
    if(checked?.method!=='cross-epoch-stable-depth-v1'||!Array.isArray(checked.outputs)||checked.outputs.length>b.length)throw Error('invalid temporal proof');
    const seen=new Set();
    for(const event of checked.outputs){
     const q=b.find(c=>c.index===event?.index&&c.temporal&&c.captureDate===mostRecent);
     if(!q||seen.has(q.index)||!Array.isArray(event.stableFaces)||event.stableFaces.length>q.body.captureMesh.triangles.length||
      !event.stableFaces.every((f,i)=>boundInt(f,0,q.body.captureMesh.triangles.length-1)&&(i===0||f>event.stableFaces[i-1]))||
      !Array.isArray(event.cameras)||!boundInt(event.cameras.length,3,MAX_ORIGINALS)||
      !event.cameras.every(id=>boundInt(id,0,d.views.length-1)&&b.some(q=>q.cameras.includes(id)))||
      new Set(event.cameras).size!==event.cameras.length||!q.cameras.every(id=>event.cameras.includes(id)))continue;
     const proofDates=[...new Set(event.cameras.map(id=>d.views[id].captureDate))].sort();
     if(proofDates.length<2||proofDates.at(-1)!==mostRecent)continue;
     const accumulated=byPair.get(q.index)??{q,faces:new Set(),cameras:new Set(),dates:new Set()};
     event.stableFaces.forEach(f=>accumulated.faces.add(f));event.cameras.forEach(c=>accumulated.cameras.add(c));
     proofDates.forEach(d=>accumulated.dates.add(d));byPair.set(q.index,accumulated);seen.add(q.index);
    }
   }catch{}
   for(const proof of byPair.values()){
    const q=proof.q,part=measuredPair(q.body,p,q.atlas,{cropped:true,admitted:proof.faces});
    if(part)good.push({...q,...part,proofCameras:[...proof.cameras],proofDates:[...proof.dates]});
   }
  }
  // A requested newer dated scene is never replaced by an older shape if
  // only the older day passed reconstruction.
  const results=!d.visualOnly&&mostRecent&&good.every(g=>g.captureDate!==mostRecent)?[]:good;
  const {faces,textures,historicalTextures,historicalFolds,captureDate,confirmedFaces,confirmedWalls,maxSources,temporalFaces,temporalViews,temporalDates,contributing,contributingPairs,reviewInferred}=combineDatedPhotogrammetry(results,p,{visualOnly:d.visualOnly===true});
  if(faces.length<4){
   await atomic(retry,JSON.stringify({id,until:now()+1800000,observations:observations(),search:search()}));
   return {status:'no reliable multiview depth',stats:{observations:observations(),search:search()}};
  }
  const placements=d.visualOnly?good.map(g=>g.body.stats.visualPlacement).filter(validVisualPlacement).sort((a,b)=>a.offsetM-b.offsetM):[];
  const placement=placements.length&&placements.at(-1).offsetM-placements[0].offsetM<=8?placements[Math.floor(placements.length/2)]:null;
  const scene={schema:1,datum:d.datum,...(d.visualOnly?{visualOnly:true,reviewSurfaceEvidence:{method:'reciprocal-local-side-hypothesis-v1',inferred:reviewInferred??[]},...(placement?{visualPlacement:placement}:{})}:{}),method:'calibrated-multiview',id,credit:credit(d),faces,appearance:{method:'depth-aligned-original-rgb-v1',faces:faces.length},textures:textures.map(x=>x.manifest),
    ...(d.groundAnchors?{groundAnchors:d.groundAnchors}:{}),...(d.localGroundProof?{localGroundProof:d.localGroundProof}:{}),
    ...(confirmedFaces?{fusion:{method:'same-day-consensus-depth-v1',confirmedFaces,confirmedWalls,maxSources,movedVertices}}:{}),...(temporalFaces?{temporal:{method:'cross-epoch-stable-depth-v1',faces:temporalFaces,views:temporalViews,dates:temporalDates}}:{}),coverage:coverage(good,faces),observations:observations(contributing),poseUncertaintyM:d.poseErrorM,...(captureDate?{captureDate}: {})};
  const contribution=[...(contributingPairs??new Map())].map(([q,faces])=>({faces,views:q.cameras.map(i=>({id:d.views[i].exposureId??d.views[i].sha256, date:d.views[i].captureDate, source:d.views[i].sourceLabel??d.source})),crossDate:q.dates[0]!==q.dates[1]}));
  const roofCreases=good.filter(q=>!q.temporal).map(q=>q.body.stats.roofCreaseEvidence)
    .filter(c=>c&&c.views===2&&boundInt(c.planes,0,2048)&&boundInt(c.edges,0,6144)&&boundInt(c.vertices,0,1536)&&within(c.maxMoveM,0,.13)).map(c=>({...c,eaves:boundInt(c.eaves,0,6144)?c.eaves:0}));
  const value={scene,contribution,...(placementProof?{placementCorrection:{...placementProof,correctedPairs}}:{}),search:search(),pairs:good.length,roofCreases,angleProof:good.filter(p=>p.angleProof).map(p=>p.angleProof),historicalTextures,historicalFolds,texturedFaces:faces.filter(f=>f.length===4).length,depthPixels:good.reduce((a,b)=>a+b.validPixels,0),relativeUncertaintyM:Math.max(...good.map(g=>g.relativeUncertaintyM))};
  const b=Buffer.from(JSON.stringify(value));
  if(b.length>MAX_RESULT||!validateOutput(value,d,p,id))throw Error('photogrammetry layer validation');
  await Promise.all(textures.map((t,i)=>atomic(resolve(store,'photo-'+i+'.png'),t.bytes)));
  await atomic(resultFile,b);await atomic(receipt,JSON.stringify({id,hash:sha(b)}));await unlink(resolve(store,'partial-result.json')).catch(()=>{});await trimAssets(assetDir);
  return outputResult(scene,value,store,d.visualOnly?'photo review geometry reconstructed':'mesh reconstructed',false);
 }catch{return {status:'calibrated assets unavailable',stats:{observations:observations(),search:search()}}}
 finally{if(temp)await rm(temp,{recursive:true,force:true}).catch(()=>{})}
}

// The scene worker first returns its ordinary map/terrain/mapped buildings.
// At most one background stereo worker per world processes only active patch
// requests. Native receives the atomically committed receipt independently.
const queueDir=dir=>resolve(dir,cacheName,'queued');
const lockFile=dir=>resolve(dir,cacheName,'worker.lock');
function launchStack(dir){
 const c=spawn(process.execPath,[stackFile,'--active-queue',dir],{
   detached:true,windowsHide:true,stdio:'ignore',env:process.env
 });
 c.on('error',()=>{});c.unref();
}
export async function activePhotogrammetry(dir,p,{launch=launchStack,now=Date.now,builtInProvider=builtInAerialPrepared}={}){
 const current=await photogrammetry(dir,p,{readOnly:true,now,builtInProvider});
 if(!current.pending||process.env.NIGHTRELAY_OFFLINE==='1'&&['provider pending','original aerial catalog pending'].includes(current.status))return current;
 const q=queueDir(dir);await mkdir(q,{recursive:true});
 const name=resolve(q,key(p)+'.json');
 try{
  const r=JSON.parse(await bytes(name,512));
  if(r.until>now()&&r.until<now()+360000){
   const lock=await stat(lockFile(dir)).catch(()=>null);
   if(!lock&&r.until-now()<177000)launch(dir);
   return current;
  }
 }catch{}
 await atomic(name,JSON.stringify({x:p.x,y:p.y,until:now()+180000}));
 const lock=await stat(lockFile(dir)).catch(()=>null);
 if(!lock||now()-lock.mtimeMs>240000)launch(dir);
 return current;
}
export async function processPhotoQueue(dir,{run=photogrammetry,now=Date.now}={}){
 const q=queueDir(dir),lf=lockFile(dir),parent=resolve(dir,cacheName);
 await mkdir(parent,{recursive:true});
 let lock;
 try{lock=await open(lf,'wx');}catch(e){
  if(e.code!=='EEXIST')throw e;
  const st=await stat(lf).catch(()=>null);
  if(!st||now()-st.mtimeMs<240000)return 0;
  try{const pid=Number((await bytes(lf,40)).toString());if(Number.isSafeInteger(pid)&&pid>0){process.kill(pid,0);return 0;}}
  catch(err){if(err.code!=='ESRCH')return 0;}
  await unlink(lf).catch(()=>{});
  try{lock=await open(lf,'wx');}catch{return 0;}
 }
 try{
  await lock.writeFile(String(process.pid));await lock.close();lock=null;
  let done=0;
  for(let batch=0;batch<4;batch++){
   const jobs=[];
   for(const f of (await readdir(q).catch(()=>[])).filter(v=>/^17-\d+-\d+\.json$/.test(v)).slice(0,64)){
    const name=resolve(q,f);
    try{
     const b=await bytes(name,512),r=JSON.parse(b),p={z:17,x:r.x,y:r.y};
     if(!cell(p)||f!==key(p)+'.json'||!valid(r.until)||r.until>now()+360000)throw Error('invalid queue request');
     if(r.until>=now())jobs.push({name,r,p});
     else await unlink(name).catch(()=>{});
    }catch{await unlink(name).catch(()=>{});}
   }
   if(!jobs.length)break;
   // Earlier foreground request first; no global precompute.
   jobs.sort((a,b)=>a.r.until-b.r.until||a.name.localeCompare(b.name));
   for(const j of jobs){
    if(j.r.until<now()){await unlink(j.name).catch(()=>{});continue}
    await run(dir,j.p).catch(()=>{});
    await unlink(j.name).catch(()=>{});++done;
   }
  }
  return done;
 }finally{if(lock)await lock.close().catch(()=>{});await unlink(lf).catch(()=>{});}
}
if(process.argv[1]&&resolve(process.argv[1])===stackFile&&process.argv[2]==='--active-queue'&&process.argv.length===4){
 await processPhotoQueue(resolve(process.argv[3])).catch(()=>{process.exitCode=1;});
}
