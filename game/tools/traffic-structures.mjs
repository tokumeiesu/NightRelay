// Additional road geometry for navigation and connector-to-connector movement.
// The old preview and spawn set stays surface-only. A line crossing in XY is
// never an interchange. Explicit turn/access rules remain authoritative.
import {edgeRules} from './traffic-rules.mjs';

export const ROAD_PASSAGE_VERSION=2;
const flags=new Set(['is_bridge','is_link','is_ramp','is_roundabout','is_divided','is_motorway','is_toll']);
const interval=r=>r?.between==null?[0,1]:
 Array.isArray(r.between)&&r.between.length===2&&r.between.every(Number.isFinite)&&
 r.between[0]>=0&&r.between[1]<=1&&r.between[0]<r.between[1]?r.between:null;

export function roadPassage(p,lo,hi){
 const items=p.road_flags??[],levels=p.level_rules??[];
 if(!Array.isArray(items)||!Array.isArray(levels)||items.length+levels.length>128||
    (!items.length&&!levels.length)||!(hi>lo))return;
 const rules=[],elevations=[],cuts=new Set([lo,hi]);
 for(const item of items){
  const values=typeof item==='string'?[item]:item?.values,scope=interval(item);
  if(!scope||!Array.isArray(values)||values.length>24||item?.when!=null)return;
  const [a,b]=scope;if(b<=lo||a>=hi)continue;
  if(values.some(flag=>!flags.has(flag)))return;
  rules.push({a,b,values});cuts.add(Math.max(a,lo));cuts.add(Math.min(b,hi));
 }
 for(const row of levels){
  const scope=interval(row);
  if(!scope||!row||row.when!=null)return;
  const [a,b]=scope;if(b<=lo||a>=hi)continue;
  if(!Number.isInteger(row.value)||row.value<0||row.value>5)return;
  elevations.push({a,b,z:row.value});cuts.add(Math.max(a,lo));cuts.add(Math.min(b,hi));
 }
 const safe={...p,road_flags:[],level_rules:[]};
 const forward=edgeRules(safe,'forward',lo,hi),backward=edgeRules(safe,'backward',lo,hi);
 if(forward.unresolved||backward.unresolved||!forward.allowed&&!backward.allowed)return;
 const sorted=[...cuts].sort((a,b)=>a-b), decks=[];
 let ramp=false,roundabout=false;
 for(let i=1;i<sorted.length;i++){
  const a=sorted[i-1],b=sorted[i],m=(a+b)*.5;
  const enabled=r=>r.a<=m&&m<r.b;
  const active=new Set(rules.filter(enabled).flatMap(r=>r.values));
  if(active.has('is_roundabout')){
   if(forward.allowed===backward.allowed)return;
   roundabout=true;
  }
  if(active.has('is_link')||active.has('is_ramp'))ramp=true;
  const grades=new Set(elevations.filter(enabled).map(r=>r.z));
  if(grades.size>1)return;
  const grade=[...grades][0]??0;
  // A level alone is a stacking hint, never proof of a raised surface.
  if(grade&&!active.has('is_bridge'))return;
  if(!active.has('is_bridge'))continue;
  const start=(a-lo)/(hi-lo),end=(b-lo)/(hi-lo);
  const last=decks.at(-1);
  if(last&&last[2]===grade&&Math.abs(last[1]-start)<1e-9)last[1]=end;
  else decks.push([start,end,grade]);
 }
 if(decks.length>16)return;
 return {forward,backward,decks,ramp,roundabout};
}

// Expose separately parsed passages only to the connector-aware consumers.
// Raw graph/preview users keep their stricter spawn contract.
export function connectedRoads(graph){
 if(!Array.isArray(graph?.edges)||graph.passageVersion!==ROAD_PASSAGE_VERSION)return graph;
 return {...graph,edges:graph.edges.map(e=>{
  const p=e.passThrough;
  return p&&!e.partial?{...e,forward:p.forward,backward:p.backward}:e;
 })};
}

export function passageDetails(e){
 const decks=e.passThrough?.decks;
 const blocked=(e.turns??[]).filter(t=>t.connector===e.to);
 if(blocked.length>24||blocked.some(t=>!t.segment||t.segment.length>210||!['forward','backward'].includes(t.heading)))return null;
 return {
  ...(decks?.length?{deckSpans:e.heading==='forward'?decks:decks.slice().reverse().map(([a,b,g])=>[1-b,1-a,g])}:{}),
  ...(e.passThrough?.ramp?{ramp:true}:{}),
  ...(blocked.length?{avoid:blocked.map(t=>t.segment+':'+t.heading)}:{})
 };
}

// A cruise target for near-field cars with active avoidance. Do not change
// the low-speed Mass preview or infer an unrecorded legal speed limit.
const paceByType={motorway:54,trunk:48,primary:40,secondary:36,tertiary:30,
 residential:23,living_street:13,unclassified:22};
export function trafficPace(p,lo,hi,passage){
 let cap=paceByType[p.class]??20;
 if(passage?.ramp)cap=Math.min(cap,30);
 const spec=passage?{...p,road_flags:[],level_rules:[]}:p;
 const speeds=['forward','backward'].map(h=>{
  const r=edgeRules(spec,h,lo,hi,cap);
  return r.allowed?Math.floor(r.speedKph*100)/100:0;
 });
 return speeds.some(n=>n>0)?speeds:undefined;
}
