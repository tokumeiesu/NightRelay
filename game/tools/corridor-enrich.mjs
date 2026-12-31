// Offline corridor enrichment: recovers route names (国道/県道/街路/橋名),
// segment IDs, one-way flags, ground footways, and tramway polylines from
// already-cached .traffic.json and .mobility.json sidecars with zero network I/O.
import {readFile,stat} from 'node:fs/promises';
import {resolve} from 'node:path';
import {createHash} from 'node:crypto';

const MAX_BYTES=24*1024*1024;
const CELL=24;
const roundCm=v=>Math.round(v*100)/100;
const sha=b=>createHash('sha256').update(b).digest('hex');

async function readCheckedJson(file){
 try{
  const info=await stat(file);
  if(!info.isFile()||info.size<2||info.size>MAX_BYTES)return null;
  const bytes=await readFile(file);
  if(bytes.length>MAX_BYTES)return null;
  try{
   const expected=(await readFile(file+'.sha256','utf8')).trim();
   if(expected&&sha(bytes)!==expected)return null;
  }catch{return null;}
  return JSON.parse(bytes.toString('utf8'));
 }catch{return null;}
}

function makeProjector(centerTile,tileSize){
 const n=2**centerTile.z;
 return q=>{
  if(!Array.isArray(q)||q.length<2||!Number.isFinite(q[0])||!Number.isFinite(q[1])||Math.abs(q[1])>=85.052||Math.abs(q[0])>180)return null;
  let dx=(q[0]+180)/360*n-centerTile.x-.5;
  dx-=Math.round(dx/n)*n;
  const dy=(1-Math.asinh(Math.tan(q[1]*Math.PI/180))/Math.PI)*.5*n-centerTile.y-.5;
  return [dx*tileSize,dy*tileSize];
 };
}

function clipPolylineToBox(pts,half){
 const out=[];
 let cur=[];
 const inside=p=>Math.abs(p[0])<=half&&Math.abs(p[1])<=half;
 for(let i=0;i<pts.length;i++){
  const p=pts[i];
  const prev=i>0?pts[i-1]:null;
  if(inside(p)){
   if(!cur.length&&prev)cur.push([roundCm(prev[0]),roundCm(prev[1])]);
   cur.push([roundCm(p[0]),roundCm(p[1])]);
  }else if(cur.length){
   cur.push([roundCm(p[0]),roundCm(p[1])]);
   if(cur.length>=2)out.push(cur);
   cur=[];
  }
 }
 if(cur.length>=2)out.push(cur);
 return out;
}

export async function enrichWindowCorridors(dir,merged){
 if(!merged||!merged.tile||!merged.window?.tiles||!Array.isArray(merged.roads)||!Number.isFinite(merged.size)||merged.size<10)return merged;
 const tileSize=merged.size/Math.max(1,merged.window.width??1);
 const half=merged.size*.5+24;
 const project=makeProjector(merged.tile,tileSize);
 const grid=new Map();
 const seenSeg=new Set();
 const seenWalk=new Set();
 const seenTram=new Set();
 const footways=[];
 const trams=[];

 const addEdge=(ax,ay,bx,by,meta)=>{
  const dx=bx-ax,dy=by-ay,len=Math.hypot(dx,dy);
  if(len<.25)return;
  const seg={ax,ay,bx,by,ux:dx/len,uy:dy/len,len,...meta};
  const x0=Math.floor((Math.min(ax,bx)-5)/CELL),x1=Math.floor((Math.max(ax,bx)+5)/CELL);
  const y0=Math.floor((Math.min(ay,by)-5)/CELL),y1=Math.floor((Math.max(ay,by)+5)/CELL);
  if((x1-x0+1)*(y1-y0+1)>400)return;
  for(let y=y0;y<=y1;y++)for(let x=x0;x<=x1;x++){
   const k=x+','+y;
   let bucket=grid.get(k);
   if(!bucket){bucket=[];grid.set(k,bucket);}
   bucket.push(seg);
  }
 };

 const folder=resolve(dir,'overture-vectors-v3');
 const tiles=merged.window.tiles;
 await Promise.all(tiles.map(async t=>{
  const base=resolve(folder,`${t.z}-${t.x}-${t.y}.json`);
  const [traffic,mobility]=await Promise.all([
   readCheckedJson(base+'.traffic.json'),
   readCheckedJson(base+'.mobility.json'),
  ]);
  if(traffic&&Array.isArray(traffic.edges)){
   for(const e of traffic.edges){
    if(!Array.isArray(e?.shape)||e.shape.length<2)continue;
    const key=(e.segment??'')+':'+(e.from??'')+':'+(e.to??'');
    if(key!=='::'&&seenSeg.has(key))continue;
    if(key!=='::')seenSeg.add(key);
    const rn=typeof e.roadName==='string'&&e.roadName.trim()?e.roadName.trim().slice(0,52):undefined;
    const segId=typeof e.segment==='string'&&e.segment?e.segment.slice(0,64):undefined;
    const fA=Boolean(e.forward?.allowed),bA=Boolean(e.backward?.allowed);
    const onewayDir=fA!==bA?(fA?1:-1):0;
    const meta={roadName:rn,segId,cls:e.class,onewayDir};
    let prev=null;
    for(const q of e.shape){
     const p=project(q);
     if(!p){prev=null;continue;}
     if(prev&&Math.max(Math.abs(prev[0]),Math.abs(prev[1]),Math.abs(p[0]),Math.abs(p[1]))<=half+120){
      addEdge(prev[0],prev[1],p[0],p[1],meta);
     }
     prev=p;
    }
   }
  }
  if(mobility&&Array.isArray(mobility.links)){
   for(const link of mobility.links){
    if(!Array.isArray(link?.shape)||link.shape.length<2)continue;
    const isWalk=link.mode==='walk'&&(link.class==='footway'||link.class==='pedestrian'||link.class==='path'||link.class==='cycleway');
    const isTram=link.mode==='rail'&&link.class==='tram';
    if(!isWalk&&!isTram)continue;
    const id=typeof link.id==='string'?link.id:'';
    if(isWalk){
     if(footways.length>=2500||(id&&seenWalk.has(id)))continue;
     if(id)seenWalk.add(id);
    }else{
     if(trams.length>=600||(id&&seenTram.has(id)))continue;
     if(id)seenTram.add(id);
    }
    const pts=[];
    for(const q of link.shape){
     const p=project(q);
     if(p)pts.push(p);
    }
    if(pts.length<2)continue;
    for(const sub of clipPolylineToBox(pts,half)){
     if(isWalk&&footways.length<2500)footways.push({id:id.slice(0,48),cls:link.class,pts:sub});
     else if(isTram&&trams.length<600)trams.push({id:id.slice(0,48),pts:sub});
    }
   }
  }
 }));

 let namedRoads=0,matchedSegs=0;
 const routeCounts=new Map();
 for(const r of merged.roads){
  if(!Array.isArray(r?.a)||!Array.isArray(r?.b))continue;
  const dx=r.b[0]-r.a[0],dy=r.b[1]-r.a[1],len=Math.hypot(dx,dy);
  if(len<.1)continue;
  const ux=dx/len,uy=dy/len;
  const mx=(r.a[0]+r.b[0])*.5,my=(r.a[1]+r.b[1])*.5;
  const cx=Math.floor(mx/CELL),cy=Math.floor(my/CELL);
  let best=null,bestScore=9e9;
  for(let y=cy-1;y<=cy+1;y++)for(let x=cx-1;x<=cx+1;x++){
   const bucket=grid.get(x+','+y);
   if(!bucket)continue;
   for(const s of bucket){
    const dot=ux*s.ux+uy*s.uy;
    if(Math.abs(dot)<.82)continue;
    const t=((mx-s.ax)*s.ux+(my-s.ay)*s.uy);
    if(t<-3.5||t>s.len+3.5)continue;
    const px=s.ax+s.ux*Math.max(0,Math.min(s.len,t));
    const py=s.ay+s.uy*Math.max(0,Math.min(s.len,t));
    const d=Math.hypot(mx-px,my-py);
    if(d>4.2)continue;
    const score=d+(s.cls===r.class?0:1.8)+(s.roadName?0:.35);
    if(score<bestScore){bestScore=score;best=s;}
   }
  }
  if(best){
   if(best.segId&&!r.segId){r.segId=best.segId;matchedSegs++;}
   if(best.roadName&&!r.roadName){r.roadName=best.roadName;}
   if(best.onewayDir!==0&&r.oneway===undefined)r.oneway=true;
  }
  if(r.roadName){
   namedRoads++;
   routeCounts.set(r.roadName,(routeCounts.get(r.roadName)??0)+1);
  }
 }
 if(footways.length)merged.footways=footways;
 if(trams.length)merged.trams=trams;
 merged.corridorMeta={
  version:1,
  namedRoads,
  matchedSegs,
  footways:footways.length,
  trams:trams.length,
  topRoutes:[...routeCounts.entries()].sort((a,b)=>b[1]-a[1]).slice(0,12),
 };
 return merged;
}
