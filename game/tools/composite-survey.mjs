// Registered surface evidence, not a downloader. Local, explicitly approved inputs only.
import {readFile,stat} from 'node:fs/promises';import {resolve} from 'node:path';
import {sha,atomic} from './import-map.mjs';import {jpegSize} from './window.mjs';
const finite=Number.isFinite, vec=(v,n)=>Array.isArray(v)&&v.length===n&&v.every(finite), bounded=(v,a,b)=>finite(v)&&v>=a&&v<=b;
const dot=(a,b)=>a.reduce((s,x,i)=>s+x*b[i],0),sub=(a,b)=>a.map((x,i)=>x-b[i]),add=(a,b)=>a.map((x,i)=>x+b[i]),scale=(a,s)=>a.map(x=>x*s),norm=a=>Math.hypot(...a);
// Calibrated rays in a common local metric frame. Reject near-parallel, behind-camera,
// contradictory or high-uncertainty observations; no claim of image matching.
export function triangulateRays(a,b,maxError=.15){
 if(![a?.origin,a?.direction,b?.origin,b?.direction].every(v=>vec(v,3))||!bounded(maxError,.001,.3))return null;
 const n=norm(a.direction),m=norm(b.direction);if(n<1e-8||m<1e-8)return null;
 const u=scale(a.direction,1/n),v=scale(b.direction,1/m),w=sub(a.origin,b.origin),c=dot(u,v),den=1-c*c;if(den<.0025)return null;
 const d=dot(u,w),e=dot(v,w),s=(c*e-d)/den,t=(e-c*d)/den;if(s<=0||t<=0||s>2000||t>2000)return null;
 const p=add(a.origin,scale(u,s)),q=add(b.origin,scale(v,t)),error=norm(sub(p,q));return error<=maxError?{point:scale(add(p,q),.5),error}:null;
}
// Normalized z17 patch x/y and WGS84 ellipsoid height in metres; RGB in sRGB bytes.
const vertex=v=>vec(v,6)&&bounded(v[0],0,1)&&bounded(v[1],0,1)&&bounded(v[2],-500,10000)&&v.slice(3).every(x=>Number.isInteger(x)&&bounded(x,0,255));
const xy=v=>vec(v,2)&&v.every(x=>bounded(x,-1,2));
const uv=v=>vec(v,2)&&v.every(x=>bounded(x,0,1));
const quad=uvs=>Array.isArray(uvs)&&uvs.length===4&&uvs.every(uv)&&uvs.every((a,i)=>{const b=uvs[(i+1)%4],c=uvs[(i+2)%4],d=(b[0]-a[0])*(c[1]-b[1])-(b[1]-a[1])*(c[0]-b[0]);return Math.abs(d)>1e-8&&Math.sign(d)===Math.sign((uvs[1][0]-uvs[0][0])*(uvs[2][1]-uvs[1][1])-(uvs[1][1]-uvs[0][1])*(uvs[2][0]-uvs[1][0]));});
const permitted=s=>typeof s==='string'&&s.trim().length>0&&s.length<=200&&!/google|cesium\s*ion|googleapis|bing|virtualearth/i.test(s);
export function gridSurface(g){
 if(!g||!['vegetation','ground','road','sidewalk'].includes(g.kind)||!Number.isInteger(g.width)||!Number.isInteger(g.height)||g.width<2||g.height<2||g.width>17||g.height>17||!Array.isArray(g.vertices)||g.vertices.length!==g.width*g.height||g.vertices.some(v=>v!==null&&!vertex(v)))return null;
 const faces=[];const ok=(a,b,c)=>{if(!a||!b||!c)return false;const area=(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);return area>1e-12&&[sub(a,b),sub(b,c),sub(c,a)].every(d=>Math.hypot(d[0],d[1])<=(g.kind==='vegetation'?.05:.02)&&Math.abs(d[2])<=25);};
 for(let y=0;y<g.height-1;y++)for(let x=0;x<g.width-1;x++){const i=y*g.width+x,a=g.vertices[i],b=g.vertices[i+1],c=g.vertices[i+g.width],d=g.vertices[i+g.width+1];for(const tri of [[a,b,c],[b,d,c]])if(ok(...tri))faces.push(tri);}
 return faces.length?{kind:g.kind,faces}:null;
}
// Invert WGS84 ECEF; convert to patch-local Web Mercator only after triangulation.
export function ecefVertex(q,p,rgb){if(!vec(q,3)||!vec(rgb,3)||!rgb.every(x=>Number.isInteger(x)&&bounded(x,0,255)))return null;
 const a=6378137,e2=6.6943799901413165e-3,r=Math.hypot(q[0],q[1]);if(r<1)return null;let lat=Math.atan2(q[2],r*(1-e2));for(let i=0;i<8;i++){const n=a/Math.sqrt(1-e2*Math.sin(lat)**2);lat=Math.atan2(q[2]+e2*n*Math.sin(lat),r);}
 const n=a/Math.sqrt(1-e2*Math.sin(lat)**2),h=r/Math.cos(lat)-n,lon=Math.atan2(q[1],q[0]),N=2**17;let x=(lon+Math.PI)/(2*Math.PI)*N-p.x;x-=Math.round(x/N)*N;const y=(1-Math.asinh(Math.tan(lat))/Math.PI)*.5*N-p.y;
 const v=[x,y,h,...rgb];return vertex(v)?v:null;
}
export function rayGrid(g,p,error){if(g?.frame!=='WGS84-ECEF-metres'||!Number.isInteger(g.width)||!Number.isInteger(g.height)||g.width<2||g.height<2||g.width>17||g.height>17||!Array.isArray(g.samples)||g.samples.length!==g.width*g.height)return null;
 const vertices=g.samples.map(s=>{if(!s||!vec(s.rgb,3))return null;const t=triangulateRays(s.a,s.b,Math.max(.001,error));return t?ecefVertex(t.point,p,s.rgb):null;});return gridSurface({...g,vertices});
}
export function validateSurvey(doc,p){
 if(doc?.schema!==1||doc?.patch?.z!==17||doc.patch.x!==p.x||doc.patch.y!==p.y||doc.datum!=='WGS84-ellipsoid'||doc.rightsConfirmed!==true||doc.derivativesAllowed!==true||!permitted(doc.source)||!permitted(doc.license)||!bounded(doc.registrationErrorM,0,.3)||!['lidar','dsm','registered-multiview','registered-imagery'].includes(doc.method))return null;
 if(process.env.NIGHTRELAY_NONCOMMERCIAL==='0'&&(doc.noncommercial!==false||/non.?commercial|(?:^|[ -])NC(?:$|[ -])/i.test(doc.license)))return null;
 const surfaces=[];let budget=1024;for(const g of (Array.isArray(doc.grids)?doc.grids:[]).slice(0,16)){const s=gridSurface(g);if(!s||s.faces.length>budget)continue;budget-=s.faces.length;surfaces.push(s);}
 if(doc.method==='registered-multiview')for(const g of (Array.isArray(doc.rayGrids)?doc.rayGrids:[]).slice(0,16)){const s=rayGrid(g,p,doc.registrationErrorM);if(!s||s.faces.length>budget)continue;budget-=s.faces.length;surfaces.push(s);}
 const facades=[];for(const f of (Array.isArray(doc.facades)?doc.facades:[]).slice(0,512)){if(typeof f?.buildingId!=='string'||f.buildingId.length>160||!xy(f.a)||!xy(f.b)||!quad(f.uv)||!bounded(f.base,-500,10000)||!bounded(f.top,f.base+.5,f.base+1000)||Math.hypot(f.a[0]-f.b[0],f.a[1]-f.b[1])<1e-6)continue;facades.push(f);}
 return {credit:doc.source+' | '+doc.license,method:doc.method,surfaces,facades,atlasHash:doc.atlasHash};
}
export async function survey(dir,p,out){
 const folder=resolve(dir,'composite-surveys'),file=resolve(folder,`17-${p.x}-${p.y}.json`);try{if((await stat(file)).size>2*1024*1024)return null;const b=await readFile(file);if(sha(b)!==(await readFile(file+'.sha256','utf8')).trim())return null;const d=validateSurvey(JSON.parse(b),p);if(!d)return null;
 if(d.facades.length){try{const f=file+'.jpg';if((await stat(f)).size>4*1024*1024)throw Error('atlas size');const img=await readFile(f),s=jpegSize(img);if(sha(img)!==d.atlasHash||s.w<16||s.h<16||s.w>1024||s.h>1024)throw Error('atlas');await atomic(resolve(out,'facades.jpg'),img);}catch{d.facades=[];}}
 return d;}catch{return null;}
}
// Only exact provider ID plus directed endpoint agreement. No nearest-neighbour
// image transfer to a different building or a different side of the same building.
export function facadeBindings(b,facades){if(!b.id)return [];return b.ring.map((a,i)=>{const c=b.ring[(i+1)%b.ring.length],found=facades.filter(f=>f.buildingId===b.id&&norm(sub(f.a,a))<.0005&&norm(sub(f.b,c))<.0005);return found.length===1?{uv:found[0].uv,base:found[0].base,top:found[0].top}:null;});}
