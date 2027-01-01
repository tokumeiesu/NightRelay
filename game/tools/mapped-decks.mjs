// Reference carriageways stay in their original XYZ tile projection. Map
// bridge and ramp observations only onto close, parallel road alignments.
import {readFile,stat} from 'node:fs/promises';
import {resolve} from 'node:path';
import {atomic,sha} from './import-map.mjs';
import {laneCount,mappedCarriagewayWidth,shoulderProfile} from './carriageways.mjs';
const roadClass=/^(motorway|trunk|primary|secondary|tertiary|unclassified|residential|service)(_link)?$/;
const file=(dir,t)=>resolve(dir,'road-fixtures-v1',`14-${t.x}-${t.y}.json`);
const valid=p=>Array.isArray(p)&&p.length===2&&p.every(Number.isFinite);
function local([lon,lat],tile){
 let x=(lon+180)/360*16384-tile.x-.5;x-=16384*Math.round(x/16384);
 const y=(1-Math.asinh(Math.tan(lat*Math.PI/180))/Math.PI)*8192-tile.y-.5;
 return [x,y].map(v=>Math.round(v*1e8)/1e8);
}
export async function publishDeckMap(dir,tile,features){
 const list=[];
 for(const f of features){
  const t=f?.properties,g=f?.geometry;
  if(!t||g?.type!=='LineString'||!roadClass.test(t.highway)||t.construction||t.disused==='yes'||
     t.tunnel&&t.tunnel!=='no'||t.location==='underground'||!Array.isArray(g.coordinates))continue;
  const link=t.highway.endsWith('_link'),bridge=!!t.bridge&&t.bridge!=='no';
  const layer=Number(t.layer??0);
  const lanes=laneCount(t),width=mappedCarriagewayWidth(t),shoulders=shoulderProfile(t);
  if(!Number.isInteger(layer)||layer<0||layer>5||(!bridge&&!link&&!layer&&!lanes&&!shoulders&&!(width>=2.2&&width<=30)))continue;
  const points=g.coordinates;
  if(points.length<2||points.length>5000||!points.every(valid))continue;
  const tag=String(f.id??'').replace(/^(way\/?|w)/,'');
  if(!/^\d{1,16}$/.test(tag))continue;
  const path=points.map(p=>local(p,tile));
  if(!path.every(valid))continue;
  list.push([tag,t.highway,layer||(bridge?1:0),bridge?1:0,
    Number.isInteger(lanes)&&lanes>0&&lanes<=9?lanes:0,width>=2.2&&width<=30?width:0,path,...(shoulders?[shoulders]:[])]);
 }
 if(!list.length)return '';
 // Retain bridges and links first if metropolitan lane observations alone
 // exceed the receipt budget. Never truncate an individual alignment.
 list.sort((a,b)=>Number(!!(b[2]||b[3]||b[1].endsWith('_link')))-Number(!!(a[2]||a[3]||a[1].endsWith('_link'))));
 let total=128;
 const kept=list.filter(row=>{
  const size=Buffer.byteLength(JSON.stringify(row))+1;
  if(total+size>2399800)return false;
  total+=size;return true;
 });
 const bytes=Buffer.from(JSON.stringify({version:1,tile,ways:kept}));
 if(bytes.length>2400000)return '';
 const hash=sha(bytes);
 const path=file(dir,tile)+'.decks';
 await atomic(path,bytes);
 return hash;
}
export async function loadDeckMap(dir,t){
 if(!dir||!t||t.z!==14)return [];
 try{
  const path=file(dir,t),size=async(p,n)=>{const s=await stat(p);if(!s.isFile()||s.size>n)throw Error('size');return readFile(p);};
  const bytes=await size(path,524288);
  if(sha(bytes)!==(await size(path+'.sha256',128)).toString().trim())return [];
  const receipt=JSON.parse(bytes);
  if(receipt.tile?.x!==t.x||receipt.tile?.y!==t.y||!receipt.decks)return [];
  const data=await size(path+'.decks',2400000);
  if(sha(data)!==receipt.decks)return [];
  const doc=JSON.parse(data);
  if(doc.version===1&&doc.tile?.x===t.x&&doc.tile?.y===t.y&&Array.isArray(doc.ways))return doc.ways;
 }catch{}
 return [];
}
const sub=(a,b)=>[a[0]-b[0],a[1]-b[1]];
const dot=(a,b)=>a[0]*b[0]+a[1]*b[1];
const length=a=>Math.hypot(...a);
const mix=(a,b,t)=>[a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t];
const bin=p=>Math.floor(p[0]/25)+','+Math.floor(p[1]/25);
export function alignDecks(rows,size,ways,center=[0,0],options={}){
 const split=options.split===true;
 let spare=Math.max(0,Math.min(3200,options.spare??(20000-rows.length)));
 if(!ways?.length||!Number.isFinite(size)||size<10)return rows;
 const grid=new Map(),ends=new Map();
 for(const row of ways){
  if(!Array.isArray(row)||row.length!==7&&row.length!==8)continue;
  const [tag,cls,level,bridge,lanes,width,path,profile]=row;
  const shoulders=Array.isArray(profile)&&profile.length===2&&profile.every(n=>Number.isFinite(n)&&
   (n>=0&&n<=5||n===-1||n===-2))?profile:null;
  if(!roadClass.test(cls)||!Number.isInteger(level)||level<0||level>5||!Array.isArray(path)||!path.every(valid))continue;
  const family=cls.replace(/_link$/,''),ramp=cls!==family;
  const xy=p=>[center[0]+p[0]*size,center[1]+p[1]*size];
  for(let i=1;i<path.length;i++){
   const a=xy(path[i-1]),b=xy(path[i]),d=sub(b,a),l=length(d);
   if(l<.08||l>12000)continue;
   const u=d.map(x=>x/l);
   const seg={tag,family,ramp,level,bridge,lanes,width,shoulders,a,b,l,u};
   if(split&&(level||bridge||ramp||lanes||width||shoulders)){
    const put=p=>{
     const key=bin(p);if(!ends.has(key))ends.set(key,[]);
     ends.get(key).push({p,seg});
    };
    if(i===1)put(a);
    if(i===path.length-1)put(b);
   }
   const steps=Math.ceil(l/14);
   let last;
   for(let j=0;j<=steps;j++){
    const k=bin(mix(a,b,j/steps));if(k===last)continue;last=k;
    if(!grid.has(k))grid.set(k,[]);grid.get(k).push(seg);
   }
  }
 }
 function at(p,axis,cls){
  let best=null,score=3.6,conflict=false;
  for(let x=-1;x<=1;x++)for(let y=-1;y<=1;y++){
   const group=grid.get(bin([p[0]+25*x,p[1]+25*y]));
   if(!group)continue;
   for(const w of group){
    if(cls!==w.family&&!(w.ramp&&['motorway','trunk','primary'].includes(cls)))continue;
    const cos=Math.abs(dot(axis,w.u));if(cos<.963)continue;
    const v=sub(p,w.a),s=dot(v,w.u);
    if(s<-.65||s>w.l+.65)continue;
    const e=Math.abs(v[0]*w.u[1]-v[1]*w.u[0])+23*(1-cos);
    if(best&&w.level!==best.level&&Math.abs(e-score)<.6)conflict=true;
    if(e>=score)continue;
    if(e+.6<score)conflict=false;
    score=e;best=w;
   }
  }
  return conflict?null:best;
 }
 // Split at projected *way* ends, not every vertex of the surveyed line.
 // A ramp crossing transversely, or a parallel neighbour on the far side
 // of the median, cannot divide this carriageway.
 if(split&&ends.size&&spare)rows=rows.flatMap(r=>{
  if(!spare||!r||r.tunnel||r.structure||r.underConstruction||r.riseEvidence==='surveyed-deck-profile'||
      !valid(r.a)||!valid(r.b))return [r];
  const d=sub(r.b,r.a),l=length(d);if(l<4.4||l>6000)return [r];
  const axis=d.map(v=>v/l),seen=new Set(),cuts=[];
  const k=String(r.class??'').replace(/_link$/,'');
  const n=Math.ceil(l/17);
  for(let i=0;i<=n&&cuts.length<32;i++){
   const atPoint=mix(r.a,r.b,i/n);
   for(let dx=-1;dx<=1;dx++)for(let dy=-1;dy<=1;dy++){
    const key=bin([atPoint[0]+25*dx,atPoint[1]+25*dy]);if(seen.has(key))continue;
    seen.add(key);
    for(const {p,seg} of ends.get(key)??[]){
     if(seg.family!==k||Math.abs(dot(axis,seg.u))<.967)continue;
     const offset=sub(p,r.a),s=dot(offset,axis);
     if(s<1.2||s>l-1.2||Math.abs(offset[0]*axis[1]-offset[1]*axis[0])>2.25)continue;
     if(!cuts.some(x=>Math.abs(x-s)<1.2))cuts.push(s);
    }
   }
  }
  if(!cuts.length||cuts.length>spare||cuts.length>32)return [r];
  cuts.sort((a,b)=>a-b);
  const positions=[0,...cuts.map(q=>q/l),1],pieces=[];
  for(let j=1;j<positions.length;j++){
   const a=positions[j-1],b=positions[j];
   const part={...r,a:a===0?r.a:mix(r.a,r.b,a),b:b===1?r.b:mix(r.a,r.b,b)};
   if(Number.isFinite(r.riseA)&&Number.isFinite(r.riseB)){
    part.riseA=r.riseA+(r.riseB-r.riseA)*a;part.riseB=r.riseA+(r.riseB-r.riseA)*b;
   }
   pieces.push(part);
  }
  spare-=cuts.length;
  return pieces;
 });
 return rows.map(r=>{
  if(!r||r.tunnel||r.structure==='tunnel'||r.underConstruction||!valid(r.a)||!valid(r.b))return r;
  const v=sub(r.b,r.a),l=length(v);
  if(l<.1)return r;
  const axis=v.map(x=>x/l);
  const hits=[.12,.5,.88].map(f=>at(mix(r.a,r.b,f),axis,String(r.class??'').replace(/_link$/,'')));
  const h=hits[1];
  if(!h||!hits.every(u=>u&&u.level===h.level&&u.ramp===h.ramp))return r;
  if(r.level>0&&h.level>0&&r.level!==h.level&&r.bridgeEvidence)return r;
  if(r.riseEvidence==='surveyed-deck-profile'||r.structure==='footbridge'||r.widthEvidence==='survey'&&!(h.level||h.bridge))return r;
  if(!h.level&&!h.bridge&&r.bridge)return r;
  const next={...r};
  if(h.shoulders&&hits.every(q=>q.tag===h.tag&&dot(axis,q.u)*dot(axis,h.u)>0)){
   next.shoulders=dot(axis,h.u)>0?h.shoulders.slice():h.shoulders.slice().reverse();
  }
  if(h.bridge||h.ramp||h.level)next.deckWay=h.tag;
  if(h.ramp)next.ramp=true;
  if(h.lanes>0&&h.lanes<=9)next.deckLanes=h.lanes;
  if(r.widthEvidence!=='survey'){
   if(h.width>=2.2&&h.width<=30){next.width=h.width;next.mappedWidth=h.width;next.widthEvidence='mapped';}
   else if(h.ramp&&h.lanes>0)next.width=Math.min(30,h.lanes*3.35+1.35);
  }
  if(h.level>0&&!h.bridge&&!r.bridge)next.mappedLayerHint=h.level;
  if(h.level>0&&(h.bridge||r.bridge)){
   next.bridge=true;next.level=h.level;
   if(h.bridge)next.bridgeEvidence='osm-bridge-alignment';
  }
  return next;
 });
}
export async function withDeckMaps(dir,tiles){
 const observations=await Promise.all(tiles.map(t=>loadDeckMap(dir,t.tile)));
 let spare=Math.max(0,20000-tiles.reduce((n,t)=>n+t.roads.length,0));
 return tiles.map((t,i)=>{
  const roads=alignDecks(t.roads,t.size,observations[i],[0,0],{split:true,spare});
  spare-=roads.length-t.roads.length;
  return {...t,roads};
 });
}
