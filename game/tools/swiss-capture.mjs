// The swisstopo analogue RGB OGD catalogue offers original scans and, for
// some frames, exterior orientation. Digital 2026 originals are ordered
// separately and are intentionally NOT an automatic provider.
import {mkdir,readFile,lstat,readdir,unlink} from 'node:fs/promises';
import {resolve} from 'node:path';
import {atomic,get,sha} from './import-map.mjs';

export const SWISS_CAPTURE_HOST='data.geo.admin.ch';
export const SWISS_CAPTURE_COLLECTION='ch.swisstopo.lubis-luftbilder_farbe';
export const SWISS_CAPTURE_SOURCE='Federal Office of Topography swisstopo / LUBIS analogue RGB';
export const SWISS_CAPTURE_LICENSE='swisstopo Open Government Data (attribution required)';
export const SWISS_CAPTURE_URL='https://www.swisstopo.admin.ch/en/analogue-aerial-photographs';
const base='https://'+SWISS_CAPTURE_HOST,api=base+'/api/stac/v0.9/collections/'+SWISS_CAPTURE_COLLECTION+'/items';
const N=131072, MAX_STAC=320*1024, MAX_CSV=8*1024, MAX_CACHE=80*1024, HOUR=3600000;
const CACHE='swiss-capture-v1';
const frameCode=/^lubis-luftbilder_farbe_[0-9]{3}-[0-9]{3}-[0-9]{3}$/;
const dayRe=/^(?:19|20)\d\d-\d\d-\d\d$/;
const hashRe=/^[0-9a-f]{64}$/;

function cell(p){return p?.z===17&&[p.x,p.y].every(n=>Number.isInteger(n)&&n>=0&&n<N);}
const lon=x=>x/N*360-180;
const lat=y=>Math.atan(Math.sinh(Math.PI*(1-2*y/N)))*180/Math.PI;
export function swissCaptureEligible(p){
 return cell(p)&&lon(p.x+.5)>=5.88&&lon(p.x+.5)<=10.50&&lat(p.y+.5)>=45.74&&lat(p.y+.5)<=47.83;
}
function probes(p){
 return [[.5,.5],[.15,.15],[.15,.85],[.85,.15],[.85,.85]].map(([u,v])=>[lon(p.x+u),lat(p.y+v)]);
}
function ringOK(r){
 return Array.isArray(r)&&r.length>=4&&r.length<=72&&r.every(q=>Array.isArray(q)&&q.length===2&&
   Number.isFinite(q[0])&&q[0]>=5.5&&q[0]<=11&&Number.isFinite(q[1])&&q[1]>=45.4&&q[1]<=48.3)&&
   r[0][0]===r.at(-1)[0]&&r[0][1]===r.at(-1)[1];
}
function contains(r,[x,y]){
 let yes=false;
 for(let i=0,j=r.length-1;i<r.length;j=i++){
  const [a,b]=r[i],[c,d]=r[j];
  if((b>y)!==(d>y)&&x<(c-a)*(y-b)/(d-b)+a)yes=!yes;
 }
 return yes;
}
const footprintOK=(r,p)=>{
 if(!ringOK(r))return false;
 const probesIn=probes(p).map(q=>contains(r,q));
 // A centered overlapping raw photograph may contribute an observed part
 // even at a flight edge. Preparation still demands two full calibrated
 // exposures; a partial frame cannot replace the strong depth fallback.
 return probesIn[0]&&probesIn.filter(Boolean).length>=3;
};
const href=(id,name)=>base+'/'+SWISS_CAPTURE_COLLECTION+'/'+id+'/'+name;
function asset(a,id,filename,title){
 if(!a||a.title!==title||a.href!==href(id,filename))return null;
 const h=a['checksum:multihash'];
 if(typeof h!=='string'||!/^1220[0-9a-f]{64}$/.test(h))return null;
 return {url:a.href,sha:h.slice(4)};
}
function fromSTAC(item,p){
 const id=item?.id,day=item?.properties?.datetime?.slice(0,10),r=item?.geometry?.coordinates?.[0];
 if(item?.type!=='Feature'||item.collection!==SWISS_CAPTURE_COLLECTION||!frameCode.test(id)||!dayRe.test(day)||
    day<'1999-01-01'||day>'2010-12-31'||item.geometry?.type!=='Polygon'||item.geometry.coordinates.length!==1||!footprintOK(r,p))return null;
 const a=item.assets;if(!a||typeof a!=='object'||Array.isArray(a))return null;
 const photo=asset(a[id+'_2056.tif'],id,id+'_2056.tif','Aerial Image');
 const metadata=asset(a[id+'.csv'],id,id+'.csv','Metadata');
 const ortho=asset(a[id+'_op_2056.tif'],id,id+'_op_2056.tif','Orthophoto');
 const name=Object.keys(a).find(s=>/^lubis-luftbilder_farbe-calibration_[0-9]{3,5}\.pdf$/.test(s));
 const calibration=name?asset(a[name],id,name,'Calibration'):null;
 if(!photo||!metadata||!calibration)return null;
 return {id,date:day,footprint:r,
   photoURL:photo.url,photoSHA:photo.sha,metadataURL:metadata.url,metadataSHA:metadata.sha,
   ...(ortho?{orthoURL:ortho.url,orthoSHA:ortho.sha}:{}),
   ...(calibration?{calibrationURL:calibration.url,calibrationSHA:calibration.sha}:{} )};
}

// STAC has orientation asset links for frames whose OMEGA/PHI/KAPPA cells
// are N/A. Read the real, checksummed CSV instead of assuming a pose.
function csvLine(l){
 const out=[];let s='',quoted=false;
 for(let i=0;i<l.length;i++){
  const c=l[i];if(c==='"'){if(quoted&&l[i+1]==='"'){s+='"';i++;}else quoted=!quoted;}
  else if(c===';'&&!quoted){out.push(s.trim());s='';}else s+=c;
 }
 if(quoted)throw Error('incomplete CSV');out.push(s.trim());return out;
}
const finite=(v,lo,hi)=>Number.isFinite(v)&&v>=lo&&v<=hi;
function validPose(p){
 return p&&finite(p.e,2460000,2850000)&&finite(p.n,1060000,1320000)&&finite(p.z,250,9000)&&
  [p.omega,p.phi,p.kappa].every(a=>finite(a,-400,400))&&finite(p.focalMM,45,600)&&
  // The first crop worker only implements unrotated 23 cm / 14 µm scans.
  p.rotation===0&&typeof p.dimension==='string'&&p.dimension.replace(/\s/g,'').toLowerCase()==='23x23'&&
  typeof p.camera==='string'&&p.camera.length>=2&&p.camera.length<=100&&p.camera!=='N/A'&&
  typeof p.campaign==='string'&&/^(?:\d{7})?$/.test(p.campaign);
}
export function swissMetadata(bytes,frame){
 if(!Buffer.isBuffer(bytes)||bytes.length<24||bytes.length>MAX_CSV||sha(bytes)!==frame.metadataSHA)return null;
 try{
  const rows=bytes.toString('utf8').replace(/^\uFEFF/,'').trim().split(/\r?\n/);
  if(rows.length!==2)return null;
  const [k,v]=rows.map(csvLine);
  if(k.length!==v.length||new Set(k).size!==k.length||k.length<19||k.length>45)return null;
  const d=Object.fromEntries(k.map((c,i)=>[c,v[i]]));
  const stated=(d.ACQUIRED??d.DATE??'').slice(0,10);
  const acquired=/^\d{2}\.\d{2}\.\d{4}$/.test(stated)?stated.split('.').reverse().join('-'):stated;
  if(d.COLLECTION_ID!==SWISS_CAPTURE_COLLECTION||![frame.id,frame.id.split('_').at(-1)].includes(d.FEATURE_ID)||
      d.FILENAME!==frame.id+'_2056.tif'||acquired!==frame.date)return null;
  if(frame.orthoURL&&d.ORTHOFILENAME!==frame.id+'_op_2056.tif')return null;
  if(frame.calibrationURL&&d.CALIBRATION!==frame.calibrationURL.split('/').at(-1))return null;
  const num=c=>/^[-+]?\d+(?:[.,]\d+)?$/.test(d[c]??'')?Number(d[c].replace(',','.')):NaN;
  const p={e:num('E'),n:num('N'),z:num('Z'),omega:num('OMEGA'),phi:num('PHI'),kappa:num('KAPPA'),
   focalMM:num('FOCAL_LENGTH'),rotation:num('ROTATION'),dimension:d.DIMENSION,camera:d.CAMERA,
   campaign:/^\d{14}$/.test(d.OLD_EBKEY??'')?d.OLD_EBKEY.slice(0,7):''};
  return validPose(p)?p:null;
 }catch{return null;}
}
const separation=(a,b)=>Math.hypot(a.pose.e-b.pose.e,a.pose.n-b.pose.n,a.pose.z-b.pose.z);
const canPair=(a,b)=>a.id!==b.id&&a.photoSHA!==b.photoSHA&&a.date===b.date&&
  a.pose.camera===b.pose.camera&&a.pose.campaign===b.pose.campaign&&finite(separation(a,b),40,1000);
export function swissCompatibleGroups(rows){
 const scored=[];
 for(let i=0;i<rows.length;i++)for(let j=i+1;j<rows.length;j++){
  const a=rows[i],b=rows[j];if(!canPair(a,b))continue;
  const frames=[a,b];
  const more=rows.filter(v=>frames.every(q=>canPair(q,v)));
  // Prefer independent orientations within the same capture. No more than
  // eight latest originals are read and every addition must be compatible
  // with the already selected profiles, not just the first camera.
  while(frames.length<8){
   const compatible=more.filter(v=>frames.every(q=>canPair(q,v)));
   if(!compatible.length)break;
   const span=v=>Math.min(...frames.map(q=>separation(v,q)));
   compatible.sort((c,d)=>span(d)-span(c)||c.id.localeCompare(d.id));
   frames.push(compatible[0]);
  }
  const campaign=a.pose.campaign,
    score=Number(a.date.replace(/-/g,''))*100+Math.min(separation(a,b),700)*.1+frames.length*5+frames.filter(f=>f.orthoURL).length*3;
  scored.push({score,collection:SWISS_CAPTURE_COLLECTION,date:a.date,campaign,frames});
 }
 scored.sort((a,b)=>b.score-a.score||a.frames[0].id.localeCompare(b.frames[0].id));
 const found=new Set(),out=[];
 for(const {score,...g} of scored){
  const key=g.frames.map(f=>f.id).sort().join(' ');
  if(found.has(key))continue;
  found.add(key);out.push(g);
  if(out.length>=3)break;
 }
 return out;
}
export function swissTemporalCandidate(rows,ordinary=swissCompatibleGroups(rows)){
 // Do not hide the established newest stereo group because a singleton
 // from a separate flight is newer. When no same-day stereo exists,
 // the newest independently orientable frame anchors the dated search.
 const date=ordinary[0]?.date??rows.map(x=>x.date).sort().at(-1);
 if(!date)return null;
 const front=(ordinary[0]?.frames??rows.filter(x=>x.date===date)).slice(0,6);
 const older=rows.filter(x=>x.date<date).sort((a,b)=>b.date.localeCompare(a.date)||a.id.localeCompare(b.id));
 const frames=[...front];
 if(!frames.length||!older.length)return null;
 for(const candidate of older){
  if(frames.length>=8)break;
  if(frames.some(v=>v.id===candidate.id||v.photoSHA===candidate.photoSHA||
      separation(v,candidate)<.25)||!frames.some(v=>v.date===date&&separation(v,candidate)<=2600))continue;
  if(new Set([...frames.map(v=>v.date),candidate.date]).size>4)continue;
  frames.push(candidate);
 }
 return frames.length>=3&&frames.some(x=>x.date<date)?{date,frames}:null;
}
async function readLimited(f,n){
 const s=await lstat(f);if(!s.isFile()||s.size>n)throw Error('cache size');
 const b=await readFile(f);if(b.length>n)throw Error('cache update');return b;
}
function checkedFrame(f,p){
 if(!frameCode.test(f?.id)||!dayRe.test(f.date)||!footprintOK(f.footprint,p)||!validPose(f.pose)||
    f.photoURL!==href(f.id,f.id+'_2056.tif')||!hashRe.test(f.photoSHA)||
    f.metadataURL!==href(f.id,f.id+'.csv')||!hashRe.test(f.metadataSHA))return false;
 if(f.orthoURL!==undefined&&(f.orthoURL!==href(f.id,f.id+'_op_2056.tif')||!hashRe.test(f.orthoSHA)))return false;
 if(typeof f.calibrationURL!=='string')return false;
 {
  const name=f.calibrationURL?.split('/').at(-1);
  if(!/^lubis-luftbilder_farbe-calibration_[0-9]{3,5}\.pdf$/.test(name)||f.calibrationURL!==href(f.id,name)||!hashRe.test(f.calibrationSHA))return false;
 }
 return true;
}
const key=p=>'17-'+p.x+'-'+p.y;
export async function swissFrameMetadata(world,frame,{fetch=get}={}){
 if(!frameCode.test(frame?.id)||!hashRe.test(frame?.metadataSHA)||
    frame.metadataURL!==href(frame.id,frame.id+'.csv'))throw Error('unsafe Swiss metadata source');
 const dir=resolve(world,CACHE),file=resolve(dir,frame.metadataSHA+'.csv');
 try{const b=await readLimited(file,MAX_CSV);if(sha(b)===frame.metadataSHA)return b;}catch{}
 let b;
 for(let i=0;i<2;i++){
  try{b=await fetch(frame.metadataURL,SWISS_CAPTURE_HOST,MAX_CSV,5700);break;}catch(e){if(i===1)throw e;}
 }
 if(!Buffer.isBuffer(b)||b.length>MAX_CSV||sha(b)!==frame.metadataSHA)throw Error('Swiss metadata digest');
 await mkdir(dir,{recursive:true});await atomic(file,b);return b;
}
async function trimCatalogue(dir){
 try{
  const f=(await readdir(dir)).filter(n=>/^17-\d+-\d+\.json$/.test(n)||/^[0-9a-f]{64}\.csv$/.test(n));if(f.length<=240)return;
  const a=(await Promise.all(f.slice(0,640).map(async n=>{
   const path=resolve(dir,n),v=await lstat(path).catch(()=>null);return v?.isFile()?{path,t:v.mtimeMs}:null;
  }))).filter(Boolean).sort((a,b)=>b.t-a.t);
  await Promise.all(a.slice(200).map(r=>unlink(r.path).catch(()=>{})));
 }catch{}
}
export async function discoverSwissCapture(world,p,{readOnly=false,fetch=get,now=Date.now,offline=process.env.NIGHTRELAY_OFFLINE==='1'}={}){
 const empty=state=>({state,groups:[]});
 if(process.env.NIGHTRELAY_SWISS_CAPTURE==='0'||!swissCaptureEligible(p))return empty('not eligible');
 const dir=resolve(world,CACHE),file=resolve(dir,key(p)+'.json');
 try{
  const q=JSON.parse(await readLimited(file,MAX_CACHE));
  if(q.schema===1&&q.key===key(p)&&finite(q.until,now(),now()+7*24*HOUR)&&
     Array.isArray(q.rows)&&q.rows.length<=24&&q.rows.every(v=>checkedFrame(v,p))&&
     typeof q.state==='string'&&['no calibrated coverage','source unavailable','captures ready'].includes(q.state)){
   const groups=swissCompatibleGroups(q.rows);
   const temporal=swissTemporalCandidate(q.rows,groups);
   if(groups.length||temporal)return {state:'captures ready',groups,temporal,cached:true};
   if(q.state!=='captures ready')return empty(q.state);
  }
 }catch{}
 if(offline)return empty('no calibrated coverage');
 if(readOnly)return empty('Swiss capture discovery pending');
 const rows=[];let replied=false;
 const filtered=new Set();
 const bounds=[lon(p.x),lat(p.y+1),lon(p.x+1),lat(p.y)].map(x=>x.toFixed(7)).join(',');
 // Give early archived original photos their own bounded search window.
 // At most 3 catalogue and 24 metadata requests; no unbounded cursor.
 for(const [since,until] of [['2006','2011'],['2002','2006'],['1998','2002']]){
  let data;
  try{
   const params=new URLSearchParams({bbox:bounds,limit:'36',datetime:since+'-01-01T00:00:00Z/'+until+'-01-01T00:00:00Z'});
   const raw=await fetch(api+'?'+params,SWISS_CAPTURE_HOST,MAX_STAC,6600);
   if(!Buffer.isBuffer(raw)||raw.length>MAX_STAC)throw Error('catalog size');
   data=JSON.parse(raw);
   if(data.type!=='FeatureCollection'||!Array.isArray(data.features)||data.features.length>36)throw Error('catalog structure');
   replied=true;
  }catch{continue;}
  const candidates=[];
  for(const v of data.features){
   const a=fromSTAC(v,p);if(!a||filtered.has(a.id))continue;filtered.add(a.id);candidates.push(a);
  }
  // Paired orthos signal possible camera orientation; they are NOT the input
  // photos. Prioritize days that really have at least two usable footprints.
  const byDate=new Map();for(const f of candidates){if(!byDate.has(f.date))byDate.set(f.date,[]);byDate.get(f.date).push(f);}
  const days=[...byDate.entries()].filter(([,a])=>a.length>=2).sort(([a,u],[b,v])=>
    v.filter(f=>f.orthoURL&&f.calibrationURL).length-u.filter(f=>f.orthoURL&&f.calibrationURL).length||Number(v.some(f=>f.orthoURL))-Number(u.some(f=>f.orthoURL))||b.localeCompare(a)).slice(0,2);
  const picked=days.flatMap(([,a],i)=>a.sort((u,v)=>Number(Boolean(v.orthoURL&&v.calibrationURL))-Number(Boolean(u.orthoURL&&u.calibrationURL))||Number(Boolean(v.orthoURL))-Number(Boolean(u.orthoURL))||u.id.localeCompare(v.id)).slice(0,i===0?8:4));
  // Individually calibrated flights remain useful even without a mate that
  // same day. Keep bounded distinct-date candidates alongside normal pairs.
  const daySeen=new Set(picked.map(x=>x.date));
  for(const [day,a] of [...byDate.entries()].sort(([a],[b])=>b.localeCompare(a))){
   if(daySeen.has(day)||picked.length>=12||daySeen.size>=4)continue;
   picked.push(...a.slice(0,Math.min(2,12-picked.length)));daySeen.add(day);
  }
  const bounded=picked.slice(0,8);
  for(let i=0;i<bounded.length;i+=3){
   await Promise.all(bounded.slice(i,i+3).map(async f=>{
    try{
     const p=swissMetadata(await swissFrameMetadata(world,f,{fetch}),f);
     if(p)rows.push({...f,pose:p});
    }catch{}
   }));
  }
 }
 const groups=swissCompatibleGroups(rows),temporal=swissTemporalCandidate(rows,groups),state=groups.length||temporal?'captures ready':replied?'no calibrated coverage':'source unavailable';
 const result={schema:1,key:key(p),until:now()+(groups.length?7*24*HOUR:replied?HOUR:5*60*1000),rows,state};
 try{await mkdir(dir,{recursive:true});await atomic(file,JSON.stringify(result));await trimCatalogue(dir);}catch{}
 return groups.length||temporal?{state,groups,temporal,cached:false}:empty(state);
}

