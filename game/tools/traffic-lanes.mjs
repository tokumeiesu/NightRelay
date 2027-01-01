// The lane centre is a game estimate, never survey or access permission.
// Natural Earth Admin-0 map units (public domain) select local left/right traffic.
import {readFileSync} from 'node:fs';
import {gunzipSync} from 'node:zlib';
export const TRAFFIC_LANE_VERSION=1;
const bins=new Map(), memo=new Map();
const wide=5, bin=(x,y)=>Math.floor(x/wide)+100*Math.floor(y/wide);
const lon=x=>((x+540)%360)-180;
let attempted=false;
function init(){
 if(attempted)return;
 attempted=true;
 try{
  const rows=JSON.parse(gunzipSync(readFileSync(new URL('./traffic-jurisdictions.json.gz',import.meta.url)),{maxOutputLength:8*1024*1024}));
  for(const [side,rings,iso] of rows){
   if(!['left','right'].includes(side)||!rings[0]?.length)continue;
   let west=Infinity,east=-Infinity,south=Infinity,north=-Infinity;
   for(const [x,y] of rings[0]){west=Math.min(west,x);east=Math.max(east,x);south=Math.min(south,y);north=Math.max(north,y);}
   const entry={side,code:/^[A-Z]{2}$/.test(iso??"")?iso:null,rings,west,east,south,north};
   for(let x=Math.floor(west/wide);x<=Math.floor(east/wide);x++)for(let y=Math.floor(south/wide);y<=Math.floor(north/wide);y++){
    const key=x+100*y;if(!bins.has(key))bins.set(key,[]);bins.get(key).push(entry);
   }
  }
 }catch{bins.clear();}
}
function contains(ring,x,y){
 let inside=false;
 for(let i=0,j=ring.length-1;i<ring.length;j=i++){
  const [a,b]=ring[i],[c,d]=ring[j];
  if((b>y)!==(d>y)&&x<(c-a)*(y-b)/(d-b)+a)inside=!inside;
 }
 return inside;
}
export function trafficJurisdiction([x,y]){
 if(!Number.isFinite(x)||!Number.isFinite(y)||Math.abs(x)>180||Math.abs(y)>85)return null;
 init();const key=x+':'+y;if(memo.has(key))return memo.get(key);
 let side=null,code=null,geographyConflict=false;
 for(const e of bins.get(bin(x,y))??[]){
  if(x<e.west||x>e.east||y<e.south||y>e.north||!contains(e.rings[0],x,y)||e.rings.slice(1).some(r=>contains(r,x,y)))continue;
  if(side&&side!==e.side){side=null;break;}
  if(side&&code!==e.code)geographyConflict=true;
  side=e.side;code=e.code;
 }
 if(memo.size>=50000)memo.clear();
 const result=side?Object.freeze({side,code:geographyConflict?null:code}):null;
 memo.set(key,result);
 return result;
}
export function drivingSide(position){return trafficJurisdiction(position)?.side??null;}
const highwayWidth={motorway:12,trunk:11,primary:10,secondary:9,tertiary:8,residential:6,unclassified:6,living_street:5};
export function lanePath(e,lookup=drivingSide){
 if(!e?.previewEligible||!Array.isArray(e.shape)||e.shape.length<2||e.shape.length>128||
    !e.shape.every(p=>Array.isArray(p)&&p.length===2&&p.every(Number.isFinite)&&Math.abs(p[0])<=180&&Math.abs(p[1])<85))return null;
 const mono=e.forward?.allowed!==e.backward?.allowed;
 if(mono){
  // Do not infer one-way from incompletely parsed or conditional restrictions.
  const opposite=e.heading==='forward'?e.backward:e.forward;
  return opposite?.denied===true&&!opposite.unresolved?{shape:e.shape,lane:'oneway'}:null;
 }
 if(!e.forward?.allowed||!e.backward?.allowed||!highwayWidth[e.class])return null;
 const checked=e.shape[0], side=e.drivingSide??lookup(checked);
 if(side!=='left'&&side!=='right')return null;
 const north=111195,east=north*Math.cos(checked[1]*Math.PI/180),offset=(side==='left'?1:-1)*Math.min(1.8,highwayWidth[e.class]/4),points=[];
 for(let i=0;i<e.shape.length;++i){
  const p=e.shape[i], prior=i?e.shape[i-1]:null;
  const mid=prior?[lon(prior[0]+lon(p[0]-prior[0])*.5),(p[1]+prior[1])*.5]:null;
  if(!e.drivingSide&&(lookup(p)!==side||mid&&lookup(mid)!==side))return null;
  const xy=[lon(p[0]-checked[0])*east,(p[1]-checked[1])*north];
  if(!points.length||Math.hypot(xy[0]-points.at(-1)[0],xy[1]-points.at(-1)[1])>.2)points.push(xy);
 }
 if(points.length<2)return null;
 const unit=(p,q)=>{const x=q[0]-p[0],y=q[1]-p[1],s=Math.hypot(x,y);return [x/s,y/s]};
 const shape=[];
 for(let i=0;i<points.length;i++){
  const d=i?unit(points[i-1],points[i]):unit(points[i],points[1]), n=i+1<points.length?unit(points[i],points[i+1]):d;
  const dot=d[0]*n[0]+d[1]*n[1];if(dot<-.25)return null;
  const miter=offset/(1+dot), p=points[i];
  shape.push([lon(checked[0]+(p[0]-(d[1]+n[1])*miter)/east),checked[1]+(p[1]+(d[0]+n[0])*miter)/north]);
 }
 // Reject curves against which offsetting would collapse or reverse a segment.
 for(let i=1;i<shape.length;i++){
  const dx=lon(shape[i][0]-shape[i-1][0])*east,dy=(shape[i][1]-shape[i-1][1])*north;
  if(dx*(points[i][0]-points[i-1][0])+dy*(points[i][1]-points[i-1][1])<=0)return null;
 }
 return {shape,lane:side};
}
