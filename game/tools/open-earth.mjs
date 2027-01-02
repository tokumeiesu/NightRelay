// The live path reads an atomic local snapshot. All geographic decoding,
// survey downloads and high-resolution regridding stay outside the game.
import {readFile,stat,mkdir,open,unlink,rename,readdir} from 'node:fs/promises';
import {isAbsolute,resolve,dirname} from 'node:path';
import {fileURLToPath} from 'node:url';
import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {randomUUID,createHash} from 'node:crypto';
const run=promisify(execFile),script=fileURLToPath(new URL('./open_atlas.py',import.meta.url));
const table=JSON.parse(await readFile(new URL('./open-sources.json',import.meta.url),'utf8'));
export const providers=new Map(table.map(s=>[s.id,Object.freeze(s)]));
const valid=t=>t?.z===14&&[t.x,t.y].every(v=>Number.isInteger(v)&&v>=0&&v<16384);
const key=t=>'14-'+t.x+'-'+t.y;
const folder=(dir,t)=>resolve(dir,'open-earth-v1','tiles',key(t));
const digest=k=>/^[0-9a-f]{64}$/.test(k??'');
const hidden=()=>process.env.NIGHTRELAY_OPEN_EARTH==='off';
const hash=b=>createHash('sha256').update(b).digest('hex');
const finite=Number.isFinite;
const sourceOf=(b)=>b.openSource??({'plateau:measuredHeight':'plateau','overture:height':'overture','gba:height':'gba'}[b.heightProvenance]??(b.cityFootprintEvidence?'overture':'osm'));
const srcTier=b=>providers.get(sourceOf(b))?.tier??3;
const detail=b=>finite(b.openLOD)?b.openLOD:(b.observedHeight?1:0);
const priority=b=>({'overture':0,'osm':1,'gba':2,'ms-buildings':3,'open-buildings':4}[sourceOf(b)]??0);
const evidence=b=>!b.ring?0:digest(b.openShape)?0:finite(b.observedHeight)?1:2;
function prefer(q,rules,role){
 const ids=rules?.[role];
 if(!Array.isArray(ids)||!ids.length)return q;
 const i=ids.indexOf(sourceOf(q));
 return {...q,openPreference:i<0?ids.length:i};
}
const rank=(a,b)=>(a.openPreference??0)-(b.openPreference??0)||evidence(a)-evidence(b)||srcTier(a)-srcTier(b)||
  (srcTier(a)===3?priority(a)-priority(b):0)||detail(b)-detail(a)||
  Number(!!b.openShape)-Number(!!a.openShape)||Number(!!b.observedHeight)-Number(!!a.observedHeight)||Number(!!a.openAncestor)-Number(!!b.openAncestor)||
  (a.openError??0)-(b.openError??0)||(b.openYear??0)-(a.openYear??0)||
  String(a.openShape??a.id??'').localeCompare(String(b.openShape??b.id??''));
function distance(p,t,focus,span){
 if(!finite(focus?.lat)||!finite(focus?.lon)||Math.abs(focus.lat)>=86)return Math.hypot(...p);
 let x=(focus.lon+180)*16384/360-t.x-.5;x-=Math.round(x/16384)*16384;
 const y=(1-Math.asinh(Math.tan(focus.lat*Math.PI/180))/Math.PI)*8192-t.y-.5;
 return Math.hypot(p[0]-x*span,p[1]-y*span);
}
export async function readOpen(dir,t){
 if(!valid(t)||hidden())return null;
 try{
  const f=resolve(folder(dir,t),'atlas.json'),info=await stat(f);
  if(info.size>30*1024*1024||!info.isFile())return null;
  const q=JSON.parse(await readFile(f,'utf8'));
  if(q.schema!==1||!valid(q.tile)||key(q.tile)!==key(t)||!(q.size>10&&q.size<3000)||
     !['buildings','roads','assets','features','places'].every(k=>Array.isArray(q[k])))return null;
  return q;
 }catch{return null;}
}
async function importChanged(dir,ms,previous){
 const prefs=await stat(resolve(dir,'open-earth-v1','selection.json')).catch(()=>null);
 if(prefs?prefs.mtimeMs>ms:previous&&Object.keys(previous).length)return true;
 const root=resolve(dir,'open-earth-v1','imports');
 try{
  if((await stat(root)).mtimeMs>ms)return true;
  for(const name of await readdir(root)){
   if(!providers.has(name))continue;
   const p=resolve(root,name);
   if((await stat(p)).mtimeMs>ms||((await stat(resolve(p,'sources.json')).catch(()=>null))?.mtimeMs??0)>ms)return true;
  }
 }catch{}
 return false;
}
async function reserve(dir,t,ms){
 const root=resolve(dir,'open-earth-v1','jobs');await mkdir(root,{recursive:true});
 // Atomic inter-process lease; an orphan from a terminated process ages out.
 const claim=async name=>{
  const p=resolve(root,name);
  const id=randomUUID();
  try{
   const s=await stat(p);
   // The current holder, which may be doing a long manual import, chooses
   // the timeout. A short background job cannot expire that holder.
   if(Date.now()-s.mtimeMs>15000){
    let deadline=s.mtimeMs+180000;
    try{const lock=JSON.parse(await readFile(p,'utf8'));
     if(Number.isFinite(lock?.expires))deadline=Math.min(lock.expires,s.mtimeMs+21700000);
    }catch{}
    if(Date.now()>deadline)await rename(p,p+'.stale.'+id);
   }
  }catch{}
  try{
   const h=await open(p,'wx');
   try{await h.writeFile(JSON.stringify({id,pid:process.pid,expires:Date.now()+ms+30000}));}finally{await h.close();}
   return async()=>{try{if(JSON.parse(await readFile(p,'utf8')).id===id)await unlink(p);}catch{}};
  }catch{return null;}
 };
 const mine=await claim(key(t));if(!mine)return null;
 for(let i=0;i<2;i++){
  const free=await claim('reader-'+i);
  if(free)return async()=>{await free();await mine();};
 }
 await mine();return null;
}
export function refreshIn(snapshot){
 if(hidden()||!process.env.NIGHTRELAY_GEO_PYTHON)return 0;
 if(!snapshot||snapshot.queueVersion!==3)return 35;
 const seconds=Number(snapshot.nextFetch??0)-Date.now()/1000;
 return Number.isFinite(seconds)?Math.min(1800,Math.max(20,Math.ceil(seconds))):60;
}
export async function loadOpen(dir,t,{cached,lat,lon,seconds=34,megabytes=100,offline=false,force=false,local=false,manual=false,sources}={}){
 const old=cached===undefined?await readOpen(dir,t):cached;
 const python=process.env.NIGHTRELAY_GEO_PYTHON;
 if(!valid(t)||hidden()||!python||!isAbsolute(python))return old;
 const stamp=Number(old?.updated??0)*1000;
 if(!force&&!manual&&!local&&!sources?.length&&old?.queueVersion===3&&Number(old.nextFetch)*1000>Date.now()&&Date.now()-stamp<1800000&&!await importChanged(dir,stamp,old?.priorities))return old;
 seconds=Math.max(4,Math.min(21600,seconds));megabytes=Math.max(1,Math.min(4000,megabytes|0));
 const timeout=seconds*1000+13000;
 const release=await reserve(dir,t,timeout);
 if(!release)return old;
 try{
  const args=['-I','-B',script,resolve(dir),String(t.x),String(t.y),'--seconds',String(seconds),'--megabytes',String(megabytes)];
  if(finite(lat)&&finite(lon))args.push('--lat',String(lat),'--lon',String(lon));
  if(offline||process.env.NIGHTRELAY_OFFLINE==='1'||process.env.NIGHTRELAY_OPEN_EARTH==='offline')args.push('--offline');
  if(force)args.push('--force');
  if(manual)args.push('--manual');
  if(local||process.env.NIGHTRELAY_OPEN_EARTH==='local')args.push('--local');
  if(sources?.length){if(!sources.every(s=>providers.has(s)))throw Error('unknown open provider');args.push('--sources',sources.join(','));}
  await run(python,args,{cwd:dirname(script),windowsHide:true,timeout,maxBuffer:1024*256,env:{...process.env,
     PYTHONDONTWRITEBYTECODE:'1',GDAL_NUM_THREADS:'1',PROJ_NETWORK:'OFF',OPENBLAS_NUM_THREADS:'1',OMP_NUM_THREADS:'1'}});
 }catch(e){console.warn('Public survey deferred '+key(t)+' '+String(e.stderr||e.code||e.message).slice(-550));}
 finally{await release();}
 return await readOpen(dir,t)??old;
}
function bounds(ring){
 let x0=Infinity,x1=-Infinity,y0=Infinity,y1=-Infinity,a=0;
 for(let j=0,i=ring.length-1;j<ring.length;i=j++){
  const [x,y]=ring[j];x0=Math.min(x,x0);x1=Math.max(x,x1);y0=Math.min(y,y0);y1=Math.max(y,y1);
  a+=ring[i][0]*y-ring[i][1]*x;
 }
 return [x0,y0,x1,y1,Math.abs(a)/2];
}
function cells(b,visit){
 const x0=Math.floor(b[0]/38),x1=Math.floor(b[2]/38),y0=Math.floor(b[1]/38),y1=Math.floor(b[3]/38);
 for(let x=x0;x<=x1;x++)for(let y=y0;y<=y1;y++)if(visit(x*4096+y))return true;
 return false;
}
function contains(ring,x,y){
 let inside=false;
 for(let j=0,i=ring.length-1;j<ring.length;i=j++){
  const a=ring[i],b=ring[j];
  if((a[1]>y)!==(b[1]>y)&&x<a[0]+(b[0]-a[0])*(y-a[1])/(b[1]-a[1]))inside=!inside;
 }
 return inside;
}
function overlap(a,b){
 const l=Math.max(a.box[0],b.box[0]),r=Math.min(a.box[2],b.box[2]),t=Math.max(a.box[1],b.box[1]),d=Math.min(a.box[3],b.box[3]);
 const minArea=Math.min(a.box[4],b.box[4]),rect=(r-l)*(d-t);
 if(r<=l||d<=t||rect<.31*minArea)return false;
 // Sample the actual intersection, not just the bounding boxes of courtyards
 // or rotated footprints. A large parcel may contain many finer buildings.
 let hits=0;
 for(let j=0;j<7;j++)for(let i=0;i<7;i++){
  const x=l+(i+.5)*(r-l)/7,y=t+(j+.5)*(d-t)/7;
  if(contains(a.b.ring,x,y)&&contains(b.b.ring,x,y))hits++;
 }
 return hits*rect>=49*minArea*(sourceOf(a.b)===sourceOf(b.b)&&detail(a.b)===detail(b.b)?.75:.43);
}
function inherit(winner,other){
 for(const k of ['floors','buildingClass','roofShape','roofHeight','mapLabel','name','address','buildingSubtype','facade','cityUse','cityName','railStation','stationName','railGrade']){
  if(winner[k]==null&&other[k]!=null)winner[k]=other[k];
 }
 if(!winner.observedHeight&&finite(other.observedHeight)&&other.observedHeight>=1&&other.observedHeight<=1000){
  winner.height=winner.observedHeight=other.observedHeight;
  winner.heightProvenance='open:source-height';winner.heightSource=sourceOf(other);
  delete winner.cityFootprintEvidence;
 }
}
export function chooseBuildings(base,open,t,focus,size,cap=10000){
 const index=new Map(),accepted=[],byID=new Map();
 const rows=[...open,...base].filter(b=>b&&Array.isArray(b.ring)&&b.ring.length>=3&&b.ring.length<=256&&
   b.ring.every(p=>Array.isArray(p)&&p.length===2&&p.every(v=>finite(v)&&Math.abs(v)<4096))&&!(b.minHeight>0||b.minFloor>0));
 rows.sort(rank);
 for(const original of rows){
  const b={...original},box=bounds(b.ring);
  if(box[4]<.1)continue;
  const row={b,box},seen=new Set();let hit=null;
  cells(box,k=>{
   for(const q of index.get(k)??[]){
    if(seen.has(q))continue;seen.add(q);
    if(overlap(q,row)){hit=q;return true;}
   }
  });
  if(hit){
   if(Math.min(hit.box[4],box[4])>.19*Math.max(hit.box[4],box[4]))inherit(hit.b,b);
   continue;
  }
  if(b.openSource&&b.id){
   const count=byID.get(b.id)??0;byID.set(b.id,count+1);
   if(count)b.id=b.id+'@'+box[0].toFixed(2)+','+box[1].toFixed(2);
  }
  row.dist=distance(b.ring[0],t,focus,size);accepted.push(row);
  cells(box,k=>{const cell=index.get(k)??[];cell.push(row);index.set(k,cell);});
 }
 accepted.sort((a,b)=>a.dist-b.dist||rank(a.b,b.b));
 return accepted.slice(0,cap).map(r=>r.b);
}
// Keep the original ordering (location-based streaming) after choosing a
// single representation of buildings covered by two neighboring extracts.
export function uniqueFacades(list){
 const rows=list.map((b,i)=>({b,i,box:bounds(b.ring)}));
 const index=new Map(),rejected=new Set();
 rows.sort((p,q)=>rank(p.b,q.b)||p.b.tileSection-q.b.tileSection||p.i-q.i);
 for(const row of rows){
  if(row.box[4]<.1||!row.box.every(finite)||row.box[2]-row.box[0]>2600||row.box[3]-row.box[1]>2600)continue;
  const seen=new Set();
  let owner;
  cells(row.box,k=>{
   for(const prev of index.get(k)??[]){
    if(seen.has(prev))continue;seen.add(prev);
    const same=prev.b.tileSection===row.b.tileSection;
    if(same&&prev.b.id!==row.b.id&&sourceOf(prev.b)===sourceOf(row.b)&&!row.b.openShape)continue;
    const ratio=Math.min(prev.box[4],row.box[4])/Math.max(prev.box[4],row.box[4]);
    if(ratio<.28&&sourceOf(prev.b)===sourceOf(row.b))continue;
    if(overlap(prev,row)){owner=prev;return true;}
   }
  });
  if(owner){rejected.add(row.i);inherit(owner.b,row.b);continue;}
  cells(row.box,k=>{const bucket=index.get(k)??[];bucket.push(row);index.set(k,bucket);});
 }
 if(rejected.size)list.splice(0,list.length,...list.filter((b,i)=>!rejected.has(i)));
 return list;
}
const validPoint=p=>Array.isArray(p)&&p.length===2&&p.every(v=>finite(v)&&Math.abs(v)<4100);
function roadBox(q,r=0){return [Math.min(q.a[0],q.b[0])-r,Math.min(q.a[1],q.b[1])-r,Math.max(q.a[0],q.b[0])+r,Math.max(q.a[1],q.b[1])+r];}
function roadOverlap(r,q){
 if((r.bridge&&q.tunnel)||(r.tunnel&&q.bridge)||r.underConstruction||q.underConstruction)return;
 if(r.level!=null&&q.level!=null&&r.level!==q.level)return;
 const dx=r.b[0]-r.a[0],dy=r.b[1]-r.a[1],l=Math.hypot(dx,dy);
 const ux=q.b[0]-q.a[0],uy=q.b[1]-q.a[1],len=Math.hypot(ux,uy);
 if(Math.abs(dx*ux+dy*uy)<l*len*.945||Math.min(l,len)<.05)return;
 const proj=p=>((p[0]-r.a[0])*dx+(p[1]-r.a[1])*dy)/l;
 let a=proj(q.a),b=proj(q.b);if(b<a)[a,b]=[b,a];
 const lo=Math.max(0,a),hi=Math.min(l,b);
 if(hi-lo<Math.min(l,len)*.16)return;
 const x=r.a[0]+dx*(lo+hi)/2/l,y=r.a[1]+dy*(lo+hi)/2/l;
 const gap=Math.abs((x-q.a[0])*uy-(y-q.a[1])*ux)/len;
 const tol=r.openSurface?Math.min(7,r.width*.37):Math.max(1.2,Math.min(r.width,q.width)*.32);
 if(gap>tol)return;
 return {lo:lo/l,hi:hi/l,gap};
}
function matchRoad(r,q){
 if(r.openSurface){
  // Surface models and traffic segments encode different things. Preserve
  // the legal centreline and connectivity. Only transfer surveyed extent
  // to a matching single carriageway, never the full boulevard twice.
  if(!q.openWidth&&r.width>.58*q.width&&r.width<1.42*q.width&&r.measuredWidth){
   q.width=r.width;q.openWidth=true;
  }
 }
 if(!q.roadName&&r.roadName)q.roadName=r.roadName;
 if(r.bridge&&!q.tunnel){q.bridge=true;q.bridgeEvidence='mapped-bridge-flag';}
 if(r.tunnel&&!q.bridge&&!r.openSurface){q.tunnel=true;q.tunnelEvidence='mapped-tunnel-flag';}
 if(!q.lanes&&r.lanes)q.lanes=r.lanes;
 if(!q.openSource||rank(r,q)<0){
  q.openSource=r.openSource;q.openTier=r.openTier;q.openLOD=r.openLOD;
  if(r.openPreference!=null)q.openPreference=r.openPreference;
 }
}
export function chooseRoads(base,open){
 if(!open?.length)return base;
 const out=[],index=new Map();
 function add(q){
  if(!validPoint(q.a)||!validPoint(q.b)||!(q.width>0&&q.width<130))return;
  out.push(q);
  cells(roadBox(q),k=>{const s=index.get(k)??[];s.push(q);index.set(k,s);});
 }
 for(const q of base)add({...q});
 for(const r of [...open].sort(rank)){
  if(!validPoint(r.a)||!validPoint(r.b)||!(r.width>=2&&r.width<=55))continue;
  const seen=new Set(),matches=[];
  cells(roadBox(r,8),k=>{
   for(const q of index.get(k)??[]){
    if(seen.has(q))continue;seen.add(q);
    const hit=roadOverlap(r,q);
    if(hit)matches.push({q,...hit});
   }
  });
  const dist=Math.hypot(r.b[0]-r.a[0],r.b[1]-r.a[1]);
  const at=f=>r.a.map((v,i)=>v+(r.b[i]-v)*f);
  const segment=(f,g)=>{
   if((g-f)*dist<(matches.length?3.5:.15)||out.length>=24000)return;
   if(r.openSurface&&(matches.length||r.tunnel))return;
   const v={...r,a:at(f),b:at(g)};
   if(v.bridge)v.bridgeEvidence='mapped-bridge-flag';
   if(v.tunnel)v.tunnelEvidence='mapped-tunnel-flag';
   add(v);
  };
  let cursor=0;
  for(const m of matches.sort((a,b)=>a.lo-b.lo||a.gap-b.gap)){
   // Guard narrow side streets at different levels of a crossing.
   if(m.hi<=cursor+.005)continue;
   segment(cursor,m.lo);cursor=Math.max(cursor,m.hi);
   if(r.openSurface||srcTier(r)>=3){matchRoad(r,m.q);continue;}
   const q=m.q;
   if(!q.openWidth&&r.measuredWidth&&r.width>.6*q.width&&r.width<1.5*q.width){q.width=r.width;q.openWidth=true;}
   matchRoad(r,q);
  }
  segment(cursor,1);
 }
 return out;
}
function terrainAt(d,x,y){
 const r=d.n-1,a=x*r,b=y*r,i=Math.floor(a),j=Math.floor(b),u=a-i,v=b-j;
 let value=0,weight=0;
 for(const [dx,wx] of [[0,1-u],[1,u]])for(const [dy,wy] of [[0,1-v],[1,v]]){
  const z=d.heights[Math.min(r,j+dy)*d.n+Math.min(r,i+dx)];
  if(finite(z)){value+=z*wx*wy;weight+=wx*wy;}
 }
 return weight>=.75?value/weight:null;
}
export function openOnly(t,q){
 const d=q?.terrain;
 if(!d||!d.heights.every(h=>finite(h)&&h>=-8000&&h<=9500))return null;
 const lon=(t.x+.5)*360/16384-180,lat=Math.atan(Math.sinh(Math.PI*(1-2*(t.y+.5)/16384)))*180/Math.PI;
 const source=d.sources.map(s=>providers.get(s.source)?.credit).filter(Boolean).join(' | ');
 const heights=Array.from({length:65*65},(_,i)=>terrainAt(d,(i%65)/64,Math.floor(i/65)/64));
 return {schema:1,tile:t,lat,lon,size:q.size,roads:[],buildings:[],land:[],source,
    terrain:{n:65,heights,source,datum:d.datum,openBase:true}};
}
export function applyOpenGround(d,atlas){
 const ref=d.terrain,q=atlas?.terrain;
 if(!ref||q?.n!==97||q.heights?.length!==97*97||!digest(q.token)||!q.sources?.length)return;
 const heads=q.sources.map(l=>providers.get(l.source)?.credit).filter(Boolean),top=q.sources[0];
 if(!heads.length||!(top.resolution>0))return;
 const nativePitch=/DEM5A/.test(ref.source)?5:/DEM10B/.test(ref.source)?10:/FABDEM/i.test(ref.source)?30:Infinity;
 const owners=typeof q.owner==='string'?Buffer.from(q.owner,'base64'):null;
 const surveyPitch=q.sources.map(s=>s.resolution);
 if(!ref.openBase&&surveyPitch.every(v=>nativePitch<v))return;
 const diffs=[],n=ref.n;
 const sample=ref.heights.map((h,i)=>{
  const u=(i%n)/(n-1),v=Math.floor(i/n)/(n-1);
  if(!ref.openBase&&owners?.length===97*97){
   const source=owners[Math.round(u*96)+97*Math.round(v*96)];
   if(!source||surveyPitch[source-1]>nativePitch)return null;
  }
  const z=terrainAt(q,u,v);
  if(finite(z)&&finite(h)&&Math.abs(h-z)<170)diffs.push(h-z);
  return z;
 });
 let offset=0;
 if(ref.datum!==q.datum&&!ref.openBase){
  if(diffs.length<12)return;
  diffs.sort((a,b)=>a-b);offset=diffs[Math.floor(.5*diffs.length)];
  if(Math.abs(offset)>150)return;
 }
 const heights=ref.heights.map((v,i)=>{
  if(!finite(sample[i]))return v;
  const x=i%n,y=Math.floor(i/n);
  const mix=ref.openBase?1:Math.min(1,Math.min(x,y,n-1-x,n-1-y)*.5);
  return v+(sample[i]+offset-v)*mix;
 });
 d.terrain={...ref,source:[...new Set([...heads,ref.source])].join(' | '),heights,coarse:false};
 d.openGround={token:q.token,side:q.side,offset,datum:q.datum,pitch:Math.max(atlas.size/(q.side-1),Math.min(...surveyPitch)),source:heads.join(' | '),
    surveyPitch,basePitch:ref.openBase||!finite(nativePitch)?0:nativePitch,openBase:!!ref.openBase};
}
// Report what won after spatial de-duplication, rather than the headline
// LOD advertised by a national data catalog.
function surveySummary(q,atlas){
 const bySource=new Map();
 const get=id=>{
  if(!bySource.has(id))bySource.set(id,{id,tier:providers.get(id)?.tier,buildings:0,models:0,roads:0,lod:0});
  return bySource.get(id);
 };
 for(const b of q.buildings){
  if(!b.openSource)continue;
  const r=get(b.openSource);r.buildings++;
  if(b.openShape)r.models++;
  if(finite(b.openLOD)){
   r.lod=Math.max(r.lod,b.openLOD);
   const group=r.byLOD??={};group[b.openLOD]=(group[b.openLOD]??0)+1;
   if(b.openShape)r.modelLOD=Math.max(r.modelLOD??0,b.openLOD);
  }
 }
 for(const road of q.roads)if(road.openSource){
  const r=get(road.openSource);r.roads++;
  if(road.bridge)r.bridges=(r.bridges??0)+1;
  if(road.tunnel)r.tunnels=(r.tunnels??0)+1;
  r.roadLOD=Math.max(r.roadLOD??0,road.openLOD??0);
 }
 for(const item of q.openAssets??[])if(item.openSource){
  const r=get(item.openSource);r.assets=(r.assets??0)+1;
 }
 for(const ground of atlas.terrain?.sources??[]){
  const r=get(ground.source);r.resolution=Math.min(r.resolution??1e6,ground.resolution);
 }
 return [...bySource.values()].filter(r=>providers.has(r.id)).sort((a,b)=>a.tier-b.tier||b.models-a.models);
}
export function mergeOpen(d,atlas,focus={}){
 if(!atlas){
  if(!d?.buildings?.length||!d.tile||!finite(d.size))return d;
  return {...d,buildings:chooseBuildings(d.buildings,[],d.tile,focus,d.size,d.buildings.length)};
 }
 if(!d&&!atlas.buildings.length&&!atlas.roads.length&&!atlas.assets.length&&!atlas.terrain)return null;
 const base=d??{tile:atlas.tile,buildings:[],roads:[],size:atlas.size};
 const q={...base,openRevision:atlas.revision,openCity:atlas.cityRevision,openRoad:atlas.roadRevision};
 const prefs=atlas.priorities;
 const building=b=>prefer(b,prefs,'buildings');
 const road=r=>prefer(r,prefs,r.bridge?'bridges':r.tunnel?'tunnels':'roads');
 q.buildings=chooseBuildings((base.buildings??[]).map(building),atlas.buildings.map(building),atlas.tile,focus,atlas.size);
 q.roads=chooseRoads((base.roads??[]).map(road),atlas.roads.map(road));
 q.openCoverage=atlas.coverage;
 q.openAssets=atlas.assets.filter(a=>digest(a.openShape)&&Array.isArray(a.geo)&&a.geo.length===2&&a.geo.every(finite)).slice(0,2500);
 q.openSources=Object.entries(atlas.credits??{}).flatMap(([id,text])=>providers.has(id)?[{id,credit:String(text).slice(0,230),homepage:providers.get(id).homepage}]:[]);
 for(const note of atlas.notices??[]){
  if(!providers.has(note.id))continue;
  q.openSources.push({id:note.id,credit:String(note.credit??'').slice(0,230),license:String(note.license??'').slice(0,260)});
 }
 q.openDetail=surveySummary(q,atlas);
 q.source=[...new Set([base.source,...q.openSources.map(o=>o.credit)].filter(Boolean))].join(' | ');
 if(q.buildings.some(b=>b.openSource==='plateau'))q.plateau=true;
 applyOpenGround(q,atlas);return q;
}
// Mesh binaries stay out of regional JSON and of the save file. Only a
// bounded near-field subset is sent by a live section for immediate use.
export async function attachModels(dir,objects,bytes=3*1024*1024){
 let left=bytes,expanded=10000000,limit=720;
 const modelJobs=objects.flatMap((b,i)=>digest(b.openShape)&&!b.openModel?[{b,i}]:[]);
 // Keep distance ordering, but reserve the first pass in each neighborhood
 // for detailed meshes. The original gameplay array is never re-ordered.
 modelJobs.sort((a,b)=>Math.floor(a.i/80)-Math.floor(b.i/80)||detail(b.b)-detail(a.b)||a.i-b.i);
 for(const {b} of modelJobs){
  const k=b.openShape;
  if(!digest(k)||b.openModel)continue;
  if(left<128||limit<1||expanded<1024)break;
  const f=resolve(dir,'open-earth-v1','models',k.slice(0,2),k+'.nrb');
  try{
   const s=await stat(f);if(!s.isFile()||s.size>left||s.size<8)continue;
   const data=await readFile(f);
   const isV2=data.length>=12&&data.subarray(0,4).toString('ascii')==='NRB2';
   const raw=isV2?data.readUInt32LE(4):data.readUInt32LE(0);
   if(hash(data)!==k||raw>expanded||raw>(isV2?4000000:3000000)||raw<15)continue;
   b.openModel=data.toString('base64');left-=data.length;expanded-=raw;limit--;
  }catch{}
 }
}
export async function mergeOpenWindow(dir,entries,lat,lon){
 for(const entry of entries){
  const atlas=await readOpen(dir,entry.tile);
  if(!atlas)continue;
  Object.assign(entry,mergeOpen(entry,atlas,{lat,lon}));
 }
}
export function assetRows(rows,t,scale,w){
 const assets=[];
 for(const row of rows??[]){
  if(!Array.isArray(row.geo)||!row.geo.every(finite)||!digest(row.openShape))continue;
  const [lon,lat]=row.geo;
  let x=(lon+180)*16384/360-t.x-.5;x-=Math.round(x/16384)*16384;
  const y=(1-Math.asinh(Math.tan(lat*Math.PI/180))/Math.PI)*8192-t.y-.5;
  if(Math.abs(x)>.51||Math.abs(y)>.51)continue;
  assets.push({...row,at:[(x+t.dx)*scale,(y+t.dy)*scale],tileSection:(t.dy+(w-1)/2)*w+t.dx+(w-1)/2});
 }
 return assets;
}

// A recovered facade is an alternative to a survey model. Build a per-patch
// exclusion index in z17 patch coordinates (not native tile metres).
export function surveyExclusion(atlas,p){
 const grid=new Map();
 if(atlas?.size>0)for(const b of atlas.buildings??[]){
  if(!b.openShape&&!(b.openTier<=2&&b.observedHeight))continue;
  const q={openSource:b.openSource,openLOD:b.openLOD,ring:b.ring.map(pt=>[(pt[0]/atlas.size+.5)*8-p.x%8,(pt[1]/atlas.size+.5)*8-p.y%8])};
  const box=bounds(q.ring);
  if(box[2]<-.15||box[3]<-.15||box[0]>1.15||box[1]>1.15)continue;
  const row={box,b:q};
  cells(box.map(n=>n*285),k=>{const a=grid.get(k)??[];a.push(row);grid.set(k,a);});
 }
 return function covered(b){
  if(!grid.size||!Array.isArray(b.ring)||b.ring.length<3)return false;
  const box=bounds(b.ring),seen=new Set(),obj={box,b};
  if(!box.every(finite)||box[0]<-4||box[1]<-4||box[2]>5||box[3]>5)return false;
  return cells(box.map(n=>n*285),k=>{
   for(const q of grid.get(k)??[]){
    if(seen.has(q))continue;seen.add(q);
    if(overlap(q,obj))return true;
   }
   return false;
  });
 };
}
