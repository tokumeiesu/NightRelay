// Source polygon scan strips, not navigable bathymetry. Islands/holes use even-odd fill.
// Coordinates are normalized XYZ tile fractions and never extrapolated outside the tile.
import {atomic} from './import-map.mjs';import {resolve} from 'node:path';import {mkdir,readFile,stat} from 'node:fs/promises';
const clamp=(x)=>Math.max(0,Math.min(1,x));
function uv(t,p){const n=2**t.z;let x=(p[0]+180)/360*n-t.x;x-=Math.round((x-.5)/n)*n;const lat=Math.max(-85.05112878,Math.min(85.05112878,p[1]))*Math.PI/180;return [x,(1-Math.asinh(Math.tan(lat))/Math.PI)*.5*n-t.y];}
function spans(rings,y){let edges=[];for(const ring of rings)for(let i=1;i<ring.length;i++){let [x0,y0]=ring[i-1],[x1,y1]=ring[i];if((y0>y)===(y1>y))continue;edges.push(x0+(x1-x0)*(y-y0)/(y1-y0));}edges.sort((a,b)=>a-b);let out=[];for(let i=0;i+1<edges.length;i+=2){let a=clamp(edges[i]),b=clamp(edges[i+1]);if(b-a>1e-6)out.push([a,b]);}return out;}
function intersect(a,b){let out=[];let i=0,j=0;while(i<a.length&&j<b.length){let lo=Math.max(a[i][0],b[j][0]),hi=Math.min(a[i][1],b[j][1]);if(hi-lo>1e-6)out.push([lo,hi]);if(a[i][1]<b[j][1])i++;else j++;}return out;}
export function waterStrips(doc,n=128){if(!doc?.tile||doc.tile.z!==14||!Array.isArray(doc.polygons)||!Number.isInteger(n)||n<16||n>256)throw Error('water visual input');let out=[],visits=0;for(const p of doc.polygons){if(p.surfaceChannel===false&&['river','stream','canal'].includes(p.subtype))continue;if(!Array.isArray(p.rings)||!p.rings.length)continue;let rings=p.rings.map(r=>r.map(q=>uv(doc.tile,q)));let count=rings.reduce((a,r)=>a+r.length,0);if(count<4||count>100000)continue;let lo=1,hi=0;for(const [x,y] of rings[0]){lo=Math.min(lo,y);hi=Math.max(hi,y);}let a=Math.max(0,Math.floor(lo*n)),b=Math.min(n,Math.ceil(hi*n));if(visits+(b-a)*count*3>6_000_000)continue;visits+=(b-a)*count*3;const type=p.subtype==='ocean'?1:p.subtype==='lake'||p.subtype==='reservoir'?2:p.subtype==='river'||p.subtype==='stream'||p.subtype==='canal'?3:0;for(let row=a;row<b;row++){let y0=row/n,y1=(row+1)/n;let intervals=intersect(intersect(spans(rings,y0+1e-8),spans(rings,(y0+y1)/2)),spans(rings,y1-1e-8));for(const [x0,x1] of intervals){if(out.length>=16000)break;out.push([x0,y0,x1,y1,type]);}if(out.length>=16000)break;}if(out.length>=16000)break;}return {schema:1,tile:doc.tile,source:doc.source,quality:'polygon-mask-visual-only',strips:out};}
const classification=p=>p.subtype==='ocean'?1:
 ['lake','reservoir'].includes(p.subtype)?2:['river','stream','canal'].includes(p.subtype)?3:0;
export async function writeWaterVisual(dir,doc){
 if(!doc)return null;
 const data=waterStrips(doc),folder=resolve(dir,'water-visual-v1');
 const filename=resolve(folder,`${doc.tile.z}-${doc.tile.x}-${doc.tile.y}.json`);
 const reaches=sections(doc,3);
 if(reaches.length)data.riverSections=reaches;
 data.areaSections={};
 // Keep a complete fallback for every class. Only remove an entire optional
 // class if adding its exact contour would exceed the reader's file limit.
 let used=Buffer.byteLength(JSON.stringify(data));
 for(const id of [2,1,0]){
  const section=sections(doc,id);
  if(!section.length)continue;
  const bytes=Buffer.byteLength(JSON.stringify(section))+8;
  if(used+bytes>=4*1024*1024-128)continue;
  data.areaSections[id]=section;used+=bytes;
 }
 await mkdir(folder,{recursive:true});
 const text=JSON.stringify(data);
 try{
  if((await stat(filename)).size===Buffer.byteLength(text)&&await readFile(filename,'utf8')===text)return data;
 }catch{}
 await atomic(filename,text);
 return data;
}

// Each trapezoid spans two adjacent vertex ordinates. Between those rows
// the ordering of edges of a simple polygon cannot change. Pairing the
// intersections preserves islands, inside bends and oblique narrow channels.
function sections(doc,id){
 const output=[];let budget=8000000;
 for(const feature of doc.polygons){
  if(classification(feature)!==id||(id===3&&feature.surfaceChannel===false)||!Array.isArray(feature.rings))continue;
  const edges=[],ys=new Set([0,1]);
  for(const ring of feature.rings){
   if(!Array.isArray(ring)||ring.length<3)continue;
   const line=ring.map(p=>uv(doc.tile,p)),first=line[0],last=line.at(-1);
   if(last[0]!==first[0]||last[1]!==first[1])line.push(first);
   for(let j=1;j<line.length;j++){
    let [a,b]=[line[j-1],line[j]];
    if(a[1]>b[1])[a,b]=[b,a];
    if(b[1]-a[1]<1e-10||b[1]<=0||a[1]>=1)continue;
    edges.push([a,b]);ys.add(clamp(a[1]));ys.add(clamp(b[1]));
    for(const x of [0,1]){
     const f=(x-a[0])/(b[0]-a[0]);
     if(f>0&&f<1)ys.add(clamp(a[1]+(b[1]-a[1])*f));
    }
   }
  }
  if(edges.length<2)continue;
  const rows=[...ys].sort((a,b)=>a-b);
  const local=[];
  edges.sort((a,b)=>a[0][1]-b[0][1]);
  let active=[],at=0;
  for(let j=1;j<rows.length;j++){
   const y=rows[j-1],end=rows[j],mid=(y+end)*.5;
   if(end-y<1e-9)continue;
   while(at<edges.length&&edges[at][0][1]<=mid)active.push(edges[at++]);
   active=active.filter(e=>e[1][1]>mid);
   if((budget-=active.length)<0)return [];
   const x=([a,b],v)=>a[0]+(b[0]-a[0])*(v-a[1])/(b[1]-a[1]);
   active.sort((a,b)=>x(a,mid)-x(b,mid));
   for(let i=1;i<active.length;i+=2){
    const l=active[i-1],r=active[i];
    if(clamp(x(r,mid))-clamp(x(l,mid))<1e-7)continue;
    const rec=[y,end,clamp(x(l,y)),clamp(x(r,y)),clamp(x(l,end)),clamp(x(r,end))];
    const rounded=rec.map(v=>Math.round(v*1e9)/1e9);
    if(rounded[1]>rounded[0]&&rounded[3]>=rounded[2]&&rounded[5]>=rounded[4])local.push(rounded);
    if(output.length+local.length>12500)return [];
   }
  }
  output.push(...local);
 }
 return output;
}
