import {readFile,lstat} from 'node:fs/promises';
import {resolve,isAbsolute} from 'node:path';
import {spawn} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {sha} from './import-map.mjs';
import {tileCenter} from './window.mjs';
import {SENTINEL,sentinelTile} from './sentinel.mjs';
import {decodeTerrain} from './terrain.mjs';
const finite=Number.isFinite, rad=Math.PI/180;
export function clockSearch(day,where){
 if(typeof day!=='string'||!/^(19|20)\d{2}-\d{2}-\d{2}$/.test(day))return null;
 const t=Date.parse(day+'T12:00:00Z');
 if(!finite(t)||new Date(t).toISOString().slice(0,10)!==day)return null;
 const center=Math.round(t/60000-where.lon*4)*60000,base=center-720*60000,grid=[];
 for(let m=0;m<1440;m+=2){
  const sun=sunPosition(new Date(base+60000*m).toISOString(),where);
  if(sun&&sun[1]>=7&&sun[1]<=72)grid.push([m,...sun]);
 }
 return {base,grid};
}

export function sunPosition(stamp,{lat,lon}){
 if(typeof stamp!=='string'||!/^(19|20)\d\d-\d\d-\d\dT\d\d:\d\d:\d\d(?:\.\d+)?(?:Z|[+-]\d\d:\d\d)$/.test(stamp)||![lat,lon].every(finite))return null;
 const date=new Date(stamp);if(!finite(+date))return null;
 const yr=date.getUTCFullYear(), days=(Date.UTC(yr+1,0,1)-Date.UTC(yr,0,1))/86400000;
 const fractional=(+date-Date.UTC(yr,0,1))/86400000;
 const g=2*Math.PI/days*(fractional-.5), c=Math.cos(g),s=Math.sin(g);
 const eq=229.18*(.000075+.001868*c-.032077*s-.014615*Math.cos(2*g)-.040849*Math.sin(2*g));
 const dec=.006918-.399912*c+.070257*s-.006758*Math.cos(2*g)+.000907*Math.sin(2*g)-.002697*Math.cos(3*g)+.00148*Math.sin(3*g);
 const hour=((fractional%1)*1440+eq+4*lon)/4-180,L=lat*rad,H=hour*rad;
 return [(Math.atan2(Math.sin(H),Math.cos(H)*Math.sin(L)-Math.tan(dec)*Math.cos(L))/rad+180)%360,
  Math.asin(Math.sin(L)*Math.sin(dec)+Math.cos(L)*Math.cos(dec)*Math.cos(H))/rad];
}
export function metadataSun(x,center){
 if(x?.singleAcquisition!==true||!['aerial','satellite'].includes(x.kind))return null;
 const az=x.sunAzimuth,el=x.sunElevation;
 const sun=finite(az)&&finite(el)?[az,el]:sunPosition(x.acquiredAt,center);
 return sun&&sun[0]>=0&&sun[0]<360&&sun[1]>=7&&sun[1]<=72?sun:null;
}
const load=async (file,max)=>{try{const s=await lstat(file);return s.isFile()&&s.size>0&&s.size<=max?await readFile(file):null;}catch{return null;}};
const js=b=>{try{return b?JSON.parse(b):null;}catch{return null;}};
const hash=x=>typeof x==='string'&&/^[a-f0-9]{64}$/.test(x);
const transform=x=>Array.isArray(x)&&x.length===3&&x.every(finite)&&x[2]>0&&x[2]<=8&&Math.abs(x[0])<=8&&Math.abs(x[1])<=8;
function grid(g){return transform(g?.transform)&&Array.isArray(g.meters)&&g.meters.length>=3&&g.meters.length<=129&&g.meters.every(r=>Array.isArray(r)&&r.length===g.meters.length&&r.every(z=>z===null||finite(z)&&z>-500&&z<9000));}
function footprint(p){return Array.isArray(p)&&p.length>=3&&p.length<=32&&p.every(q=>Array.isArray(q)&&q.length===2&&q.every(v=>finite(v)&&v>=-.4&&v<=1.4));}
function scan(frames,rings,span){
 const py=process.env.NIGHTRELAY_CAPTURE_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON;
 if(!py||!isAbsolute(py)||!frames.length)return Promise.resolve([]);
 return new Promise(done=>{let bytes='',failed=false;
  const p=spawn(py,['-B',fileURLToPath(new URL('./shadow-height.py',import.meta.url))],{windowsHide:true,stdio:['pipe','pipe','ignore']});
  const tm=setTimeout(()=>{failed=true;p.kill();done([]);},8500);
  p.stdout.setEncoding('utf8');p.stdout.on('data',v=>{bytes+=v;if(bytes.length>250000){failed=true;p.kill();}});
  p.on('error',()=>{clearTimeout(tm);done([]);});
  p.on('close',code=>{clearTimeout(tm);const q=failed||code!==0?null:js(bytes);done(q&&Array.isArray(q.heights)&&Array.isArray(q.walls)?q:{heights:[],walls:[]});});
  p.stdin.on('error',()=>{});p.stdin.end(JSON.stringify({frames,rings,span}));
 });
}
async function cachedGround(dir,p,t){
 for(const name of ['dem5a_png','dem_png']){
  const file=resolve(dir,'gsi-dem-v1',`14-${t.x}-${t.y}`,name+'.png'),b=await load(file,4*1024*1024);
  if(!b||sha(b)!==(await load(file+'.sha256',100))?.toString().trim())continue;
  try{
   const d=decodeTerrain(b,97,'gsi',[0,0,1,1],{allowGsiNoData:true});
   return {transform:[-(p.x%8),-(p.y%8),8],meters:Array.from({length:97},(_,i)=>d.heights.slice(i*97,(i+1)*97).map(v=>finite(v)?v:null))};
  }catch{}
 }
 // Datum comes from the same independent terrain source used by the camera.
 return null;
}
async function cachedAerial(dir,p,ground,span,add,stats){
 const folder=resolve(dir,'gsi-camera-local-v4',`17-${p.x}-${p.y}`);
 const b=await load(resolve(folder,'descriptor.json'),96000),d=js(b),proof=js(await load(resolve(folder,'verified.json'),200000));
 if(!d||proof?.sha!==sha(b)||!finite(proof?.until)||proof.until<Date.now()||
    d.patch?.x!==p.x||d.patch?.y!==p.y||d.patch?.z!==17||d.source!=='GSI Japan original aerial exposures'||
    d.rightsConfirmed!==true||d.derivativesAllowed!==true||d.datum!=='JGD-orthometric-local-v1'||!Array.isArray(d.views))return;
 stats.aerialOriginalCandidates=d.views.length;
 // Only cameras whose ground XY independently stayed within two metres.
 // Relative-only survey lift is retained as such; it cannot provide a clock datum on its own.
 const g=d.localGroundProof;
 if(!grid(ground)||!g||g.accepted!==true||!finite(g.xyP90M)||g.xyP90M>2||g.points<12){stats.aerialOriginalGate='independent ground registration not accepted';return;}
 stats.aerialOriginalGate='ground registration accepted';
 const mat=(v,n)=>Array.isArray(v)&&v.length===n&&v.every(q=>Array.isArray(q)&&q.length===n&&q.every(finite));
 for(const v of d.views.slice(0,6)){
  if(!/^view-(?:[0-9]|[12][0-9])\.png$/.test(v?.file??'')||!mat(v.K,3)||!mat(v.cameraToECEF,3)||
    !Array.isArray(v.centerECEF)||v.centerECEF.length!==3||!v.centerECEF.every(finite))continue;
  const local=tileCenter(p),L=local.lat*rad,O=local.lon*rad,up=[Math.cos(L)*Math.cos(O),Math.cos(L)*Math.sin(O),Math.sin(L)];
  const height=v.centerECEF.reduce((t,x,i)=>t+up[i]*x,0)-6378137*Math.sqrt(1-.00669437999014*Math.sin(L)**2);
  const z0=ground.meters[Math.floor(ground.meters.length/2)][Math.floor(ground.meters.length/2)];
  if(!finite(z0)||v.K[0][0]<100||v.K[1][1]<100||height-z0<70||height-z0>12000)continue;
  const gsd=(height-z0)/Math.min(v.K[0][0],v.K[1][1])*1.2;
  await add({id:'GSI '+v.exposureId,sha256:v.sha256,kind:'aerial',captureDate:v.captureDate,singleAcquisition:true,gsd,
    credit:'GSI Japan original aerial exposures | https://service.gsi.go.jp/map-photos/app/faq',pin:{p,K:v.K,R:v.cameraToECEF,C:v.centerECEF}},resolve(folder,v.file),[0,0,1]);
 }
}
export async function shadowBuildingHeights(dir,p,t,span,rows,neighbors=[],credit='',activeTerrain=null,knownLandmarks=[]){
 const root=resolve(dir,'shadow-observations-v1'),key=`17-${p.x}-${p.y}`,local=tileCenter(p);
 const tN=Math.sqrt(activeTerrain?.heights?.length??0);
 const active=Number.isInteger(tN)&&tN>=33&&tN<=129&&['JGD-orthometric','EGM96','EGM2008','orthometric'].includes(activeTerrain.datum)?{transform:[-(p.x%8),-(p.y%8),8],meters:Array.from({length:tN},(_,i)=>activeTerrain.heights.slice(i*tN,(i+1)*tN))}:null;
 const ground=js(await load(resolve(root,key+'-ground.json'),350000))??active??await cachedGround(dir,p,t), frames=[];
 const stats={method:'cast-shadow-height-v1',aerialFrames:0,satelliteFrames:0,groundReady:grid(ground),clockCandidates:0,clockVerified:0,clockDiagnostics:[],accepted:0,aerialHeights:0,satelliteHeights:0,photoWallFaces:0,conflicts:0};
 const files=js(await load(resolve(root,key+'.json'),180000));
 const add=async (r,file,groundTransform)=>{
  if(frames.length>=16||!r||!transform(groundTransform)||!hash(r.sha256)||!finite(r.gsd)||r.gsd<.04||r.gsd>35||
     typeof r.id!=='string'||r.id.length>120||!r.id||frames.some(q=>q.id===r.id||q.sha256===r.sha256)||
     typeof r.credit!=='string'||!r.credit||r.credit.length>320||/[\r\n]/.test(r.credit))return;
  if(r.singleAcquisition!==true||!['aerial','satellite'].includes(r.kind))return;
  const sun=metadataSun(r,local),date=!sun?clockSearch(r.captureDate??r.acquiredAt,local):null;
  if(!sun&&!date?.grid.length)return;
  const b=await load(file,12*1024*1024);
  if(!b||sha(b)!==r.sha256)return;
  frames.push({id:r.id,sha256:r.sha256,sun,clockGrid:date?.grid,clockBase:date?.base,gsd:r.gsd,transform:groundTransform,file,kind:r.kind,credit:r.credit,registeredWalls:r.registeredWalls,pin:r.pin,ground:stats.groundReady?ground:undefined});
  stats[r.kind+'Frames']++;if(date)stats.clockCandidates++;
 };
 if(Array.isArray(files))for(const r of files.slice(0,16)){
  if(!/^[A-Za-z0-9_-]{1,80}\.jpg$/.test(r?.name??'')||r.registration!=='single-exposure-ground-registered-v1'||r.rightsConfirmed!==true||r.derivativesAllowed!==true||r.noncommercial===true&&process.env.NIGHTRELAY_NONCOMMERCIAL==='0')continue;
  await add(r,resolve(root,r.name),r.transform);
 }
 await cachedAerial(dir,p,ground,span,add,stats);
 const sf=resolve(dir,'regions',`14-${t.x}-${t.y}`,'sentinel-photo.jpg');
 // Only a coarse-object candidate can produce three independent native Sentinel-2 pixels.
 // Orthophoto visual selection does not prevent a separate bounded satellite acquisition.
 const big=rows.some(r=>footprint(r.ring)&&[0,1].every(k=>Math.max(...r.ring.map(x=>x[k]))-Math.min(...r.ring.map(x=>x[k]))>=30/span));
 if(big&&stats.groundReady&&process.env.NIGHTRELAY_OFFLINE!=='1'&&!await load(sf+'.source.json',5000)){
  const mark=resolve(root,`14-${t.x}-${t.y}-satellite.retry`);
  const old=await lstat(mark).catch(()=>null);
  if(!old||Date.now()-old.mtimeMs>3*3600000){
   const {mkdir,writeFile}=await import('node:fs/promises');
   try{await mkdir(root,{recursive:true});await writeFile(mark,'single-frame satellite shadow acquisition');await sentinelTile(sf,t,{timeoutMs:3000}).catch(()=>{});}catch{}
  }
 }
 const sr=js(await load(sf+'.source.json',5000));
 const receipt=(await load(sf+'.sha256',100))?.toString().trim();
 if(sr?.source===SENTINEL&&finite(sr.cloud)&&sr.cloud<=8&&sr.singleAcquisition===true&&sr.sha256===receipt)
   await add({kind:'satellite',singleAcquisition:true,acquiredAt:sr.date,sunAzimuth:sr.sunAzimuth,sunElevation:sr.sunElevation,
    sha256:receipt,id:sr.id,gsd:10,credit:SENTINEL},sf,[-(p.x%8),-(p.y%8),8]);
 const items=rows.filter(r=>r.recoveredBuilding&&r.visualOnly&&r.observedRoofOnSite!==true&&r.roofImageEvidence&&
    r.heightEvidence==='photo-footprint-estimate'&&footprint(r.ring)).slice(0,180);
 if(!frames.length||!stats.groundReady){stats.clockInputState=stats.groundReady?'no usable exposures':'independent ground unavailable';return {stats,credit};}
 const shapeKey=a=>a.id??JSON.stringify(a.ring);
 const ids=new Set(items.map(shapeKey));
 const facePickingKey=a=>sha(Buffer.from(JSON.stringify(a.ring)));
 for(const f of frames){
  if(!Array.isArray(f.registeredWalls))continue;
  f.facades=f.registeredWalls.slice(0,32).flatMap(q=>{
   if(q?.method!=='visibility-verified-facade-quad-v1'||!hash(q.ringSha256)||!Number.isInteger(q.edge)||
     !Array.isArray(q.quad)||q.quad.length!==4||!q.quad.every(v=>Array.isArray(v)&&v.length===2&&v.every(finite)))return [];
   const index=items.findIndex(a=>q.ringSha256===facePickingKey(a));
   return index>=0&&q.edge>=0&&q.edge<items[index].ring.length?[{index,edge:q.edge,quad:q.quad}]:[];
  });delete f.registeredWalls;
 }
 const rings=[...items.map(a=>a.ring),...neighbors.filter(a=>!ids.has(shapeKey(a))&&footprint(a.ring)).slice(0,550).map(a=>a.ring)];
 const anchors=[];
 const unique=new Set();
 for(const a of knownLandmarks.slice(0,64)){
  if(!a||typeof a.id!=='string'||unique.has(a.id)||!['surveyed-flat-roof','surveyed-vertical-marker'].includes(a.method)||
     !finite(a.height)||a.height<2||a.height>100||!Array.isArray(a.ring)||![1,3,4,5,6,7,8].includes(a.ring.length)||
     !a.ring.every(q=>Array.isArray(q)&&q.length===2&&q.every(v=>finite(v)&&v>=0&&v<=1)))continue;
  if(items.some(r=>r.id===a.id||a.ring.some(q=>{
   const x=r.ring.map(v=>v[0]),y=r.ring.map(v=>v[1]);return q[0]>=Math.min(...x)-.006&&q[0]<=Math.max(...x)+.006&&q[1]>=Math.min(...y)-.006&&q[1]<=Math.max(...y)+.006;
  })))continue;
  const center=a.ring.reduce((c,q)=>c.map((x,j)=>x+q[j]/a.ring.length),[0,0]);
  if(anchors.some(q=>Math.hypot(q.center[0]-center[0],q.center[1]-center[1])*span<12))continue;
  const ringIndex=rings.findIndex(r=>r.length===a.ring.length&&r.every(q=>a.ring.some(v=>Math.hypot(q[0]-v[0],q[1]-v[1])<.004)));
  anchors.push({id:a.id,ring:a.ring,height:a.height,ringIndex,center});unique.add(a.id);
  if(anchors.length>=9)break;
 }
 anchors.sort((a,b)=>a.id.localeCompare(b.id));
 anchors.forEach((q,i)=>q.holdout=(i%3===2));
 stats.independentAnchors=anchors.length;
 stats.clockInputState=anchors.length<3?'insufficient independent landmarks':stats.clockCandidates?'awaiting independent holdout':'no date-only registered exposure';
 for(const f of frames){if(f.clockGrid)f.anchors=anchors;}
 const result=await scan(frames,rings,span);
 for(const obs of result?.clocks??[]){
  const f=frames.find(v=>v.id===obs.source);if(!f||!finite(f.clockBase))continue;
  const timestamp=m=>new Date(f.clockBase+m*60000).toISOString();
  stats.clockDiagnostics.push({...obs,...(Array.isArray(obs.minutes)?{utcRange:obs.minutes.map(timestamp)}:{}),...(finite(obs.minute)?{estimatedUTC:timestamp(obs.minute)}:{})});
  stats.clockVerified+=Number(obs.state==='held-out-verified');
 }
 const s=new Map(frames.map(f=>[f.id,f])), grouped=new Map();
 for(const m of result?.heights??[]){
  if(!Number.isInteger(m?.index)||!items[m.index]||!s.has(m.source)||!finite(m.height)||m.height<2.5||m.height>160||
    !finite(m.uncertainty)||m.uncertainty<.01||m.uncertainty>80||![2,3].includes(m.rays)||!finite(m.length)||m.length<.01||m.length>90)continue;
  const v=grouped.get(m.index)??[];if(!v.some(q=>q.source===m.source))v.push(m);grouped.set(m.index,v);
 }
 for(const [i,v] of grouped){
  const a=[...v].sort((a,b)=>a.height-b.height), median=a[Math.floor((a.length-1)/2)].height;
  if(a.some(q=>Math.abs(q.height-median)>Math.max(2,.23*median,1.5*q.uncertainty))){stats.conflicts++;continue;}
  const included=[...new Set([credit,...a.map(q=>s.get(q.source).credit)].flatMap(x=>x.split(' | ')).filter(Boolean))].join(' | ');
  if(included.length>500)continue;
  const row=items[i],height=a.length%2?median:(median+a[a.length/2].height)/2;
  if(row.roofMesh?.rise>0&&row.roofMesh.rise>height-1.5)continue;
  row.height=height;row.heightEvidence='cast-shadow-estimate';
  row.shadowHeight={method:stats.method,relativeM:height,measurements:a};
  stats.accepted++;credit=included;
  const assigned=new Set();
  row.shadowWallBands=(result.walls??[]).filter(w=>w?.index===i&&Number.isInteger(w.edge)&&w.edge>=0&&w.edge<row.ring.length&&
    s.has(w.source)&&Array.isArray(w.colors)&&w.colors.length===20&&w.colors.every(c=>typeof c==='string'&&/^#[0-9a-f]{6}$/.test(c))).flatMap(w=>{
   if(assigned.has(w.edge))return [];
   const merged=[...new Set([credit,s.get(w.source).credit].flatMap(x=>x.split(' | ')))].join(' | ');
   if(merged.length>500)return [];
   credit=merged;assigned.add(w.edge);stats.photoWallFaces++;return [{edge:w.edge,colors:w.colors}];
  });
  for(const kind of new Set(a.map(q=>s.get(q.source).kind)))stats[kind+'Heights']++;
 }
 return {stats,credit};
}
