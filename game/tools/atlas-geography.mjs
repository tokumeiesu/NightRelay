// Geography for the visible globe only. Use the same MVT decoder and
// restricted HTTPS transport as region imports. Never query by place name.
import {mkdir,stat} from 'node:fs/promises';
import {resolve} from 'node:path';
import {landPage} from './atlas-land.mjs';
import {VectorTile,Pbf} from './vector.mjs';
import {atomic,tileAt} from './import-map.mjs';

const HOST='tiles.openfreemap.org', EXT=8192, TTL=14*86400000;
const placeRank={country:0,state:1,province:1,region:1,city:2,county:2,town:3,municipality:3,
  district:3,village:4,suburb:4,borough:4,quarter:4,neighbourhood:4,hamlet:4};
const rail=new Set(['rail','transit','railway','light_rail','subway','tram','monorail','narrow_gauge','funicular']);
const roads=new Set(['motorway','trunk','primary','secondary','tertiary','residential','service','minor','unclassified','living_street','road']);
const caption=v=>typeof v==='string'||typeof v==='number'?String(v).replace(/[\u0000-\u001f\u007f-\u009f\u202a-\u202e\u2066-\u2069]/gu,'').trim().slice(0,82):'';
const localName=p=>caption(p['name:ja']||p.name||p['name:en']||p.name_int);
const code=p=>caption(p.ref??p['route:ref']??p.route_ref).split(/[;,]/u)[0].trim().slice(0,20);
function clip(a,b){
 const dx=b[0]-a[0],dy=b[1]-a[1];let low=0,high=1;
 for(const [p,q] of [[-dx,a[0]],[dx,EXT-a[0]],[-dy,a[1]],[dy,EXT-a[1]]]){
  if(!p){if(q<0)return null;continue;}
  if(p<0)low=Math.max(low,q/p);else high=Math.min(high,q/p);
  if(high<=low)return null;
 }
 return [Math.round(a[0]+dx*low),Math.round(a[1]+dy*low),Math.round(a[0]+dx*high),Math.round(a[1]+dy*high)];
}
export function decodeGeography(bytes,tile,receiveLand=null){
 const {z,x,y}=tile,layers=new VectorTile(new Pbf(bytes)).layers;
 if(receiveLand&&z>=8)receiveLand(landPage(layers,tile));
 const labels=[],ways=[],unique=new Set(),textKeys=new Set();
 function add(kind,q,label,weight=0){
  if(!label||labels.length>4500||!q||q[0]<0||q[0]>=EXT||q[1]<0||q[1]>=EXT)return;
  const key=kind+'/'+label+'/'+Math.floor(q[0]/1150)+'/'+Math.floor(q[1]/1150);
  if(textKeys.has(key))return;
  textKeys.add(key);
  labels.push([kind,Math.round(q[0]),Math.round(q[1]),label,Math.min(1000,Math.max(0,weight||0))]);
 }
 for(const name of ['place','boundary','transportation_name','transportation','waterway']){
  const layer=layers[name];if(!layer||!(layer.extent>0))continue;
  const at=q=>[q.x*EXT/layer.extent,q.y*EXT/layer.extent];
  for(let i=0;i<Math.min(layer.length,36000);++i){
   const f=layer.feature(i),p=f.properties??{},cls=caption(p.class),sub=caption(p.subclass);
   if(name==='place'&&f.type===1){
    const rank=Object.hasOwn(placeRank,cls)?placeRank[cls]:null;
    if(rank==null||z<[0,2,3,6,10][rank])continue;
    const label=localName(p);
    for(const path of f.loadGeometry())if(path[0])add(rank,at(path[0]),label,Number(p.rank)||10);
    continue;
   }
   if(f.type!==2||ways.length>19000)continue;
   let type=-1,kind=-1,label='',priority=7;
   if(name==='boundary'){
    const depth=Number(p.admin_level);
    if(!Number.isInteger(depth)||depth<1||depth>10||Number(p.maritime)===1)continue;
    type=depth<=2?0:depth<=4?1:2;
    if(z<[0,3,7][type]||depth>=9&&z<11)continue;
    priority=type;
   }else if(name==='waterway'){
    if(cls==='dam'||sub==='dam')type=10;
    else if(z>=8&&['river','canal'].includes(cls))type=9;else continue;
    priority=type===10?0:6;kind=7;label=localName(p);
   }else{
    const tube=p.brunnel==='tunnel'||p.tunnel==='yes'||Number(p.layer)<0||p.location==='underground';
    if(rail.has(cls)||rail.has(sub)||rail.has(p.railway)){
     if(z<5||p.service&&z<13||p.usage==='industrial'&&z<13||['disused','abandoned','construction'].includes(sub))continue;
     const urban=['subway','light_rail','tram','monorail'].includes(sub)||cls==='transit';
     type=tube?5:urban?4:3;priority=1;kind=5;
     label=localName(p)||code(p);
    }else if(roads.has(cls)){
     const major=cls==='motorway'||cls==='trunk';
     type=tube?8:major?6:7;priority=tube?0:major?3:5;
     if(!tube&&!major&&cls!=='primary'&&cls!=='secondary'){
      type=z>=13||z>=11&&cls==='tertiary'?11:-1;
      priority=8;
     }
     if(!tube&&z<5)type=-1;
     kind=6;label=code(p);
    }else continue;
    if(name==='transportation_name')type=-1;
   }
   if(type<0&&!label)continue;
   const tint=caption(p.colour||p.color||p['route:colour']);
   const rgb=/^#[0-9a-f]{6}$/i.test(tint)?parseInt(tint.slice(1),16):-1;
   for(const line of f.loadGeometry()){
    let prev=null,best=-1,anchor=null;
    for(const pt of line){
     const pos=at(pt);
     if(!pos.every(Number.isFinite)){prev=null;continue;}
     const span=prev&&clip(prev,pos);prev=pos;
     if(!span)continue;
     const [a,b,c,d]=span,len=Math.hypot(c-a,d-b);
     if(len<1||a===EXT&&c===EXT||b===EXT&&d===EXT)continue;
     if(len>best){anchor=[(a+c)/2,(b+d)/2];best=len;}
     if(type<0||ways.length>=20000)continue;
     const key=type+':'+(a<c||a===c&&b<d?span.join(','):[c,d,a,b].join(','));
     if(unique.has(key))continue;unique.add(key);
     ways.push({row:[type,a,b,c,d,rgb],priority,len});
    }
    if(kind>=0&&anchor)add(kind,anchor,label,Math.max(0,300-best));
   }
  }
 }
 ways.sort((a,b)=>a.priority-b.priority||b.len-a.len);
 labels.sort((a,b)=>a[0]-b[0]||a[4]-b[4]);
 // Separate quotas keep dense street names from evicting railway names.
 const counts=new Uint16Array(8),limits=[12,28,58,86,115,85,196,24];
 return {schema:1,z,x,y,source:'OpenFreeMap / OpenMapTiles / © OpenStreetMap contributors (ODbL)',
    ways:ways.slice(0,7700).map(q=>q.row),labels:labels.filter(q=>++counts[q[0]]<=limits[q[0]])};
}

let endpoint='',until=0;
async function resolveTiles(get){
 if(!endpoint||Date.now()>until){
  const info=JSON.parse(await get('https://'+HOST+'/planet',HOST,1024*1024,6200));
  const pattern=info.tiles?.[0];
  if(typeof pattern!=='string'||!pattern.startsWith('https://'+HOST+'/')||
    !['{z}','{x}','{y}'].every(k=>pattern.includes(k)))throw Error('Unknown atlas template');
  endpoint=pattern;until=Date.now()+12*3600000;
 }
 return endpoint;
}
export async function atlasGeography(dir,lat,lon,level,bounds,{current,ready,lane,once}){
 if(!current())return;
 const z=level>=14?14:Math.max(0,level-(level<=6?2:1)),n=2**z;
 const t=tileAt(Math.max(-84.99,Math.min(84.99,lat)),lon,z);
 const folder=resolve(dir,'map-atlas','geography-v1');
 await mkdir(folder,{recursive:true});
 const seen=new Set(),wanted=[],shift=2**(level-z);
 const extent=k=>z<=2?n-1:Math.min(3,Math.max(1,Math.ceil((bounds[k]??1)/shift)));
 for(let j=-extent(2);j<=extent(3);j++)for(let i=-extent(0);i<=extent(1);i++){
  const x=((t.x+i)%n+n)%n,y=t.y+j,k=z+'-'+x+'-'+y;
  if(y<0||y>=n||seen.has(k))continue;
  seen.add(k);wanted.push({x,y,k,rank:i*i+j*j});
 }
 wanted.sort((a,b)=>a.rank-b.rank);
 const offline=process.env.NIGHTRELAY_OFFLINE==='1';
 let lookup;
 async function tile({x,y,k,rank}){
  if(!current())return;
  const file=resolve(folder,k+'.json'),land=resolve(folder,k+'.land'),key='g-'+k;
  try{
   const s=await stat(file);
   if(s.isFile()&&s.size>45&&s.size<1500000){
    const area=z>=8?await stat(land).catch(()=>null):null;
    const complete=z<8||(area?.isFile()&&area.size>=16&&area.size<=624016&&(area.size-16)%13===0);
    if(current())ready(key);
    if(offline||(complete&&Date.now()-s.mtimeMs<TTL))return;
   }
  }catch{}
  if(!current()||offline)return;
  const get=lane(.28+rank*.42);
  const pattern=await (lookup??=once('geography-endpoint',()=>resolveTiles(get)));
  if(!current())return;
  const url=pattern.replace('{z}',String(z)).replace('{x}',String(x)).replace('{y}',String(y));
  const raw=await get(url,HOST,8*1024*1024,8500);
  if(!current()||!raw.length)return;
  let fills;
  const out=decodeGeography(raw,{z,x,y},data=>{fills=data;});
  if(current()){
   if(fills)await atomic(land,fills);
   await atomic(file,Buffer.from(JSON.stringify(out)));
   if(current())ready('u-'+k);
  }
 }
 // Two vector lanes leave room for orthophotos. An old view cannot keep
 // queuing tasks while the user pans.
 let index=0;
 async function worker(){while(current()&&index<Math.min(z===14?34:25,wanted.length)){const q=wanted[index++];try{await tile(q);}catch{}}}
 await Promise.all([worker(),worker()]);
}
