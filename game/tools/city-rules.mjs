// Runtime procedural city plans in projected metres. No third-party meshes required.
import {carriagewayAttributes} from './carriageways.mjs';
const clamp=(x,a,b)=>Math.max(a,Math.min(b,x));
const length=(a,b)=>Math.hypot(b[0]-a[0],b[1]-a[1]);
const mix=(a,b,t)=>a.map((v,i)=>v+(b[i]-v)*t);
const validRange=r=>Array.isArray(r)&&r.length===2&&r.every(Number.isFinite)&&r[0]>=0&&r[1]<=1&&r[1]>r[0];
const span=r=>validRange(r?.between)?r.between:[0,1];
// Keep route codes separate from street names. Overture routes may be scoped
// to part of a way, while OSM tiles usually carry a single ref string.
function routeCode(props,mid){
 const choices=[props.ref,props.tags?.ref];
 if(Array.isArray(props.routes))for(const r of props.routes){
  if(!r)continue;
  if(typeof r==='string'){choices.push(r);continue;}
  const [a,b]=span(r);if(mid<a||mid>b)continue;
  choices.push(r.ref,r.route_number,r.number,r.route);
 }
 for(const v of choices){
  if(typeof v!=='string'&&typeof v!=='number')continue;
  const value=String(v).split(/[;|]/,1)[0].trim();
  if(value.length>0&&value.length<=15&&/\d/.test(value)&&!/[\x00-\x1f\x7f\u202a-\u202e\u2066-\u2069]/.test(value))return {roadRef:value};
 }
 return {};
}
// Overture flags may be simple strings or scoped rules; split at all scope boundaries.
export function roadParts(line,props){
 if(line.length<2||line.some(p=>!p.every(Number.isFinite)))return [];
 const d=[0];for(let i=1;i<line.length;i++)d.push(d.at(-1)+length(line[i-1],line[i]));const total=d.at(-1);if(total<1)return [];
 const flags=Array.isArray(props.road_flags)?props.road_flags:[], levels=Array.isArray(props.level_rules)?props.level_rules.filter(r=>r&&typeof r==='object'):[];
 const rules=flags.every(v=>typeof v==='string')?[{values:flags}]:flags.filter(v=>v&&Array.isArray(v.values));
 const ramps=[...rules.filter(r=>r.values.includes('is_bridge')),...levels.filter(r=>r.value>0)].flatMap(r=>{let [a,b]=span(r),h=clamp((b-a)*total*.08,1,Math.max(5,(r.value??1)*5)),d=Math.min((b-a)/2,Math.max(12,h/.12)/total);return [a+d,b-d];});
 const cuts=[...d.map(v=>v/total),...rules.flatMap(span),...levels.flatMap(span),...[props.lane_rules,props.width_rules,props.routes].filter(Array.isArray).flat().filter(Boolean).flatMap(span),...ramps].sort((a,b)=>a-b).filter((v,i,a)=>i===0||v-a[i-1]>1e-9);
 let cursor=1;const at=t=>{while(cursor<d.length-1&&t*total>d[cursor])cursor++;return mix(line[cursor-1],line[cursor],clamp((t*total-d[cursor-1])/Math.max(1e-9,d[cursor]-d[cursor-1]),0,1));};
 const parts=[];for(let i=1;i<cuts.length&&parts.length<50000;i++){let start=cuts[i-1],end=cuts[i],mid=(start+end)/2,active=r=>mid>=span(r)[0]&&mid<=span(r)[1],f=rules.filter(active).flatMap(r=>r.values),level=levels.find(active)?.value??0;level=Number.isFinite(level)?clamp(Math.trunc(level),-5,5):0;let tunnel=f.includes('is_tunnel')||level<0,bridge=!tunnel&&f.includes('is_bridge'),scope=rules.find(r=>active(r)&&r.values.includes('is_bridge'))??levels.find(active),[lo,hi]=span(scope),height=clamp((hi-lo)*total*.08,1,Math.max(5,level*5)),lift=t=>bridge?height*clamp(Math.min(t-lo,hi-t)*total/Math.min((hi-lo)*total/2,Math.max(12,height/0.12)),0,1):0;
 let a=at(start),b=at(end);if(length(a,b)>.05)parts.push({a,b,bridge,tunnel,...carriagewayAttributes(props,mid),...routeCode(props,mid),...(f.includes('is_link')||f.includes('is_ramp')?{ramp:true}:{}),...(f.includes('is_bridge')?{bridgeEvidence:'mapped-bridge-flag'}:{}),...(f.includes('is_under_construction')?{underConstruction:true}:{}),...(f.includes('is_tunnel')?{tunnelEvidence:'mapped-tunnel-flag'}:{}),level:bridge||tunnel?level:0,...(level>0&&!bridge&&!tunnel?{mappedLayerHint:level}:{}),riseA:lift(start),riseB:lift(end)});
 }return parts;
}
export function clippedRoad(part,cl){const len=length(part.a,part.b);if(len<.05)return null;let t=p=>clamp(length(part.a,p)/len,0,1);return {...part,a:cl[0],b:cl[1],riseA:part.riseA+(part.riseB-part.riseA)*t(cl[0]),riseB:part.riseA+(part.riseB-part.riseA)*t(cl[1])};}
// Source geometry is metadata, not permission to invent visible buildings.
// Strip legacy procedural plans and synthetic junction geometry from cached regions.
export function planCity(region){
 const buildings=(region.buildings??[]).map(({city,...source})=>source);
 const roads=(region.roads??[]).filter(r=>!r.junction).map(({trimA,trimB,...source})=>source);
 return {...region,roads,buildings,plants:[],cityRules:{version:2,mode:'source-only',proceduralVisuals:false}};
}
