import {allocateStreetViews} from './street-view-allocation.mjs';
import {mkdir,writeFile,readFile} from 'node:fs/promises';
import {resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {spawn} from 'node:child_process';
import {createHash} from 'node:crypto';
import {bounds} from './overture.mjs';
import {tileCenter} from './window.mjs';
import {decodeTerrain} from './terrain.mjs';
const UUID=/^[a-f0-9]{8}(?:-[a-f0-9]{4}){3}-[a-f0-9]{12}$/;
const photoHost=new Set(['panoramax-storage-public-fast.s3.gra.perf.cloud.ovh.net','panoramax.openstreetmap.fr']);
const cacheTTL=10*86400000;
const sha=b=>createHash('sha256').update(b).digest('hex');
const valid=n=>typeof n==='number'&&Number.isFinite(n);
const creditText=s=>typeof s==='string'&&!/[\r\n<>]/.test(s)&&s.length>1&&s.length<=100;
const urlOK=u=>{try{const v=new URL(u);return v.protocol==='https:'&&photoHost.has(v.hostname)&&!v.username&&!v.password&&!v.port&&!v.search&&!v.hash&&/^\/derivates\/[a-f0-9/\-]+\/sd\.jpg$/.test(v.pathname);}catch{return false;}};
export function panoramaCandidate(f){
 const q=f?.properties??{},g=f?.geometry?.coordinates,o=q['pers:interior_orientation'],ex=q.exif??{};
 const license=f?.links?.find(x=>x.rel==='license')?.href;
 const etalab=q.license==='etalab-2.0'&&/^https:\/\/(?:alliance\.numerique\.gouv\.fr|www\.etalab\.gouv\.fr)\/licence-ouverte-open-licence\/?$/.test(license??'');
 const legal=typeof license==='string'?license.replace(/\/$/,''):'';
 const rights=etalab?'Licence Ouverte 2.0':
   q.license==='cc-by-4.0'&&legal==='https://creativecommons.org/licenses/by/4.0'?'CC BY 4.0':
   ['cc0-1.0','cc0'].includes(q.license)&&legal==='https://creativecommons.org/publicdomain/zero/1.0'?'CC0 1.0':null;
 const transport=(q.collection?.semantics??[]).find(s=>s.key==='transport')?.value;
 const eyeHeight=transport==='car'?2.20:['walk','walking','pedestrian','foot'].includes(transport)?1.65:
    ['bike','bicycle','cycling'].includes(transport)?1.75:1.90;
 const producer=ex['Exif.Image.Artist']??q['geovisio:producer'],t=q.datetime;
 if(!rights||!UUID.test(f.id??'')||!UUID.test(f.collection??'')||!g||g.length<2||!g.slice(0,2).every(valid)||!creditText(producer)||
    !Number.isFinite(Date.parse(t))||q['geovisio:visibility']!=='anyone'||q['geovisio:status']!=='ready'||
    o?.field_of_view!==360||ex['Xmp.GPano.ProjectionType']!=='equirectangular'||!valid(q['view:azimuth'])||
    !['T','True north'].includes(ex['Exif.GPSInfo.GPSImgDirectionRef'])||
    !valid(q['quality:horizontal_accuracy'])||q['quality:horizontal_accuracy']>3.5||q['quality:horizontal_accuracy']<0||
    !urlOK(f.assets?.sd?.href))return null;
 const rawAz=String(ex['Exif.GPSInfo.GPSImgDirection']??'').match(/^(\d+)\/(\d+)$/);
 const az=rawAz?+rawAz[1]/+rawAz[2]:NaN;
 if(!valid(az)||az<0||az>=360||Math.abs(az-q['view:azimuth'])>1.1)return null;
 const pitch=q['pers:pitch']??0,roll=q['pers:roll']??0;
 if(!valid(pitch)||!valid(roll)||Math.abs(pitch)>18||Math.abs(roll)>18)return null;
 return {id:f.id,col:f.collection,lon:g[0],lat:g[1],az,pitch,roll,date:t,producer,license,rights,eyeHeight,url:f.assets.sd.href};
}
function jsonProcess(py,req){
 return new Promise((done,fail)=>{
  const p=spawn(py,[fileURLToPath(new URL('./street-facade.py',import.meta.url)),req],{windowsHide:true,stdio:['ignore','pipe','ignore']});
  let txt='';const timeout=setTimeout(()=>{p.kill();fail(Error('wall worker timeout'));},20000);
  p.stdout.on('data',d=>{txt+=d;if(txt.length>720000){p.kill();fail(Error('wall result too large'));}});
  p.on('error',e=>{clearTimeout(timeout);fail(e);});
  p.on('close',c=>{clearTimeout(timeout);try{c?fail(Error('wall worker failed')):done(JSON.parse(txt));}catch(e){fail(e);}});
 });
}
async function limited(url,max){
 const r=await fetch(url,{redirect:'error',signal:AbortSignal.timeout(5500)});
 if(!r.ok||+r.headers.get('content-length')>max)throw Error('source read refused');
 const parts=[];let n=0;
 for await (const b of r.body){n+=b.length;if(n>max)throw Error('source too large');parts.push(Buffer.from(b));}
 return Buffer.concat(parts);
}
export async function streetTerrain(dir,t){
 const file=resolve(dir,'auto-terrain',t.z+'-'+t.x+'-'+t.y,'dem.png');
 try{
  const b=await readFile(file);
  if(!b.length||b.length>4*1024*1024||sha(b)!==(await readFile(file+'.sha256','utf8')).trim())return null;
  const terrain=decodeTerrain(b,65,'terrarium',[0,0,1,1]);
  return {datum:'mean-sea-level',n:65,heights:terrain.heights};
 }catch{return null;}
}

export async function registeredStreetWalls(dir,p,out,buildings,terrain,opts={}){
 if(!terrain||!buildings.length||!process.env.NIGHTRELAY_GEO_PYTHON)return null;
 const cen=tileCenter(p),p0=bounds(p);
 const m=40075016.68557849*Math.cos(cen.lat*Math.PI/180)/131072; if(!valid(m)||m<30||m>400)return null;
 const box=[p0[0]-(p0[2]-p0[0])*.12,p0[1]-(p0[3]-p0[1])*.12,p0[2]+(p0[2]-p0[0])*.12,p0[3]+(p0[3]-p0[1])*.12];
 const dirCache=resolve(dir,'public-street-facades-v1',String(p.x)+'-'+p.y);
 await mkdir(dirCache,{recursive:true});const cat=resolve(dirCache,'metadata.json');
 let catalog=await readFile(cat,'utf8').then(JSON.parse).catch(()=>null);
 if((!catalog||Date.now()-catalog.when>cacheTTL)&&process.env.NIGHTRELAY_OFFLINE!=='1'){
  const f=await limited('https://api.panoramax.xyz/api/search?'+new URLSearchParams({bbox:box.join(','),limit:'90'}),2*1024*1024).then(b=>JSON.parse(b)).catch(()=>null);
  if(f){catalog={when:Date.now(),features:f.features??[]};await writeFile(cat,JSON.stringify(catalog));}
 }
 const rows=(catalog?.features??[]).slice(0,90).map(panoramaCandidate).filter(Boolean);
 if(rows.length<2)return {candidates:rows.length,frames:0,walls:0,reason:catalog?'no-eligible-licensed-view-pair':'catalog-unavailable'};
 const toLocal=f=>[(f.lon-p0[0])/(p0[2]-p0[0]),(p0[3]-f.lat)/(p0[3]-p0[1])];
 const pool=rows.map(f=>({...f,uv:toLocal(f)}));
 const keyDate=f=>f.date.slice(0,10)+'|'+f.producer;
 const density=pool.reduce((a,f)=>(a[keyDate(f)]=(a[keyDate(f)]??0)+1,a),{});
 const selected=[];
 for(const f of pool.sort((a,b)=>density[keyDate(b)]-density[keyDate(a)]||
     Math.hypot(a.uv[0]-.5,a.uv[1]-.5)-Math.hypot(b.uv[0]-.5,b.uv[1]-.5))){
  if(selected.some(q=>Math.hypot(q.uv[0]-f.uv[0],q.uv[1]-f.uv[1])*m<3.4))continue;
  selected.push(f);if(selected.length>=24)break;
 }
 const plan=allocateStreetViews(pool,buildings,m,selected,24);
 const frames=[];let fetchedBytes=0,downloadFailures=0,cacheHits=0;
 // Conservative total transfer and fan-out per tile.
 // Slots reserve capacity before the network fetch; unresolved slots never count as observations.
 const maxPhoto=4*1024*1024,budget=48*1024*1024;
 for(let start=0;start<plan.frames.length;start+=4){
  const wave=await Promise.all(plan.frames.slice(start,start+4).map(async (f,i)=>{
   const catalogRank=start+i,cache=resolve(dirCache,f.id+'.jpg');let b=await readFile(cache).catch(()=>null);
   if(b)cacheHits++;
   if(!b&&process.env.NIGHTRELAY_OFFLINE!=='1'){
    if(fetchedBytes+maxPhoto>budget)return null;
    fetchedBytes+=maxPhoto;
    b=await limited(f.url,maxPhoto).catch(()=>null);
    fetchedBytes+=b?b.length-maxPhoto:-maxPhoto;
    if(!b)downloadFailures++;
   }
   if(!b||b.length<4||b.length>5*1024*1024||b[0]!==255||b[1]!==216)return null;
   if(await readFile(cache).then(()=>false,()=>true))await writeFile(cache,b);
   return {...f,catalogRank,image:cache,sha:sha(b)};
  }));
  frames.push(...wave.filter(Boolean));
 }
 const allocation={testedWalls:plan.tested,pairableWalls:plan.pairable,previousRanked:plan.baseline,protected:plan.protected,allocated:plan.planned,selectedForUncovered:plan.assigned,downloadBudget:24,scheduled:plan.frames.length,downloadFailures,cacheHits,fetchedBytes,byteBudget:budget};
 if(frames.length<2)return {candidates:rows.length,frames:frames.length,walls:0,allocation,reason:'licensed-photos-unreadable-or-insufficient'};
 const room={frames,span:m,terrain:{n:terrain.n,heights:terrain.heights},tile:[p.x%8,p.y%8],buildings:buildings.map(b=>({ring:b.ring,height:b.height}))};
 await mkdir(out,{recursive:true});const input=resolve(out,'street-input.json');
 await writeFile(input,JSON.stringify(room));
 const res=await jsonProcess(process.env.NIGHTRELAY_GEO_PYTHON,input).catch(()=>null);
 const cols=new Map(frames.map(f=>[f.id,f]));
 let walls=0,upperWalls=0;const used=new Map();
 const accepted=res?.matches??[], first=new Set();
 const fair=[...accepted.filter(f=>{if(first.has(f.row))return false;first.add(f.row);return true;}),...accepted.filter((f,i)=>accepted.findIndex(g=>g.row===f.row)<i)];
 for(const f of fair.slice(0,28)){
  const b=buildings[f.row],whole=f.wholeWall===true;
  if(!b?.recoveredBuilding||!b?.ring||!Number.isInteger(f.edge)||f.edge<0||f.edge>=b.ring.length||
     !Array.isArray(f.frames)||f.frames.length<2||f.frames.length>6||new Set(f.frames).size!==f.frames.length||!f.frames.every(k=>cols.has(k))||
     f.boundary!=="dual-view-fold-edges-v1"||f.binding!=="same-wall-masked-v1"||!/^[01]{2709}$/.test(f.mask??"")||!/1/.test(f.mask)||!Array.isArray(f.interval)||f.interval.length!==4||!f.interval.every(valid)||f.interval[0]<(whole?0:.005)||f.interval[1]>(whole?1:.995)||
     f.interval[1]-f.interval[0]<.18||f.interval[2]<(whole?0:.30)||f.interval[3]>Math.min(b.height-(whole?0:.25),f.upper===true?b.height-(whole?0:.25):3.3)||
     f.interval[3]-f.interval[2]<(whole?.55:.7)||typeof f.upper!=='boolean'||(f.upper&&(f.interval[2]<2.74||f.interval[3]-f.interval[2]<(whole?.55:1.19)))||f.score<.79||f.columns!==64||f.rows!==44||!Number.isInteger(f.patches)||f.patches<1||f.patches>3||!/^[0-9a-f]{16896}$/.test(f.rgb??''))continue;
  if(!b.streetFacade)b.streetFacade=[];
  if(b.streetFacade.length>=8||b.streetFacade.some(q=>q.edge===f.edge&&q.interval[2]<f.interval[3]&&q.interval[3]>f.interval[2]&&q.interval[0]<f.interval[1]&&q.interval[1]>f.interval[0]))continue;
  b.streetFacade.push({edge:f.edge,interval:f.interval,boundary:f.boundary,binding:f.binding,mask:f.mask,wholeWall:whole,rgb:f.rgb,score:f.score,frames:f.frames,columns:f.columns,rows:f.rows,patches:f.patches,upper:f.upper});walls++;if(f.upper)upperWalls++;
  for(const id of f.frames)used.set(id,cols.get(id));
 }
 let surveyed=0,observedFaces=0,sameWallToneFaces=0;
 for(const b of buildings){
   if(b?.ring?.length<3)continue;surveyed++;
   if(!b.streetFacade?.length)continue;
   const byEdge=new Map();
   for(const f of b.streetFacade){const group=byEdge.get(f.edge)??[];group.push(f);byEdge.set(f.edge,group);}
   observedFaces+=byEdge.size;
   }
 return {surveyed,observedFaces,allocation,method:'registered-wall-face-atlas-v13',candidates:rows.length,frames:frames.length,walls,upperWalls,
  checked:res?.checked??0,quality:res?.quality??{},
  sources:[...used.values()].map(f=>({id:f.id,producer:f.producer,date:f.date,license:f.license,rights:f.rights,url:'https://api.panoramax.xyz/api/collections/'+f.col+'/items/'+f.id}))};
}
