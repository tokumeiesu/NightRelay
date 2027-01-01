// Maneuvers come from the directed connectors the route actually uses.
// Names and numbers are limited to observations on the chosen outbound way.
import {canTransition} from './traffic-rules.mjs';
const unwrap=v=>(v%360+540)%360-180;
const rad=Math.PI/180;
const clean=value=>typeof value==='string'?value.replace(/[\u0000-\u001f\u007f-\u009f\u202a-\u202e\u2066-\u2069]/g,' ').replace(/\s+/g,' ').trim().slice(0,52):'';
export function roadName(p){
 const name=clean(p.names?.primary??p.tags?.name);
 const ref=clean(p.tags?.ref??p.ref);
 return name||ref||undefined;
}
function bearing(shape,atEnd){
 const origin=atEnd?shape.at(-1):shape[0];
 if(!origin)return NaN;
 const k=Math.cos(origin[1]*rad);let a=NaN;
 for(let i=1;i<shape.length;i++){
  const other=atEnd?shape.at(-i-1):shape[i];
  const x=unwrap(other[0]-origin[0])*k,y=other[1]-origin[1];
  if(Math.hypot(x,y)<1e-9)continue;
  a=Math.atan2(x,y)/rad+(atEnd?180:0);
  if(Math.hypot(x,y)*111195>=8.)break;
 }
 return a;
}
export function onBridge(edge,u){
 const fraction=edge.heading==='backward'?1-u:u;
 return edge.passThrough?.decks?.some(([a,b])=>fraction>=a-1e-6&&fraction<=b+1e-6)??false;
}
const ramp=e=>!!e.passThrough?.ramp||/_link$/.test(e.class);
const ring=e=>!!e.passThrough?.roundabout;
const major=e=>e.class==='motorway'||e.class==='trunk';
const outgoing=(by,e)=>(by.get(e.to)??[]).filter(next=>canTransition(e,next));
function roundExit(legs,index,by){
 let exits=0;
 for(let i=index;i<legs.length&&i<index+64;i++){
  const edge=legs[i].edge;
  if(!ring(edge))break;
  const options=outgoing(by,edge);
  if(options.some(q=>!ring(q)))exits++;
  if(legs[i+1]&&!ring(legs[i+1].edge))return {number:exits<=12?exits:0,label:clean(legs[i+1].edge.roadName)};
 }
 return {number:0,label:''};
}

export function driveBook(legs,by){
 const cues=[],decks=[];
 for(let i=0;i<legs.length;i++){
  const leg=legs[i],e=leg.edge,beg=leg.start,finish=leg.finish;
  const u0=leg.cut?.u??0,u1=leg.end?.u??1;
  if(finish-beg>.05&&u1>u0+1e-8){
   for(const [from,to] of (e.passThrough?.decks??[])){
    const a=Math.max(u0,e.heading==='forward'?from:1-to),b=Math.min(u1,e.heading==='forward'?to:1-from);
    if(b<=a)continue;
    const at=x=>beg+(finish-beg)*(x-u0)/(u1-u0);
    if(decks.length<1024)decks.push([at(a),at(b)]);
   }
  }
  if(!i||beg<.15||cues.length>=1024)continue;
  const before=legs[i-1].edge;
  if(!canTransition(before,e))continue;
  const heading=bearing(before.shape,true),delta=unwrap(bearing(e.shape,false)-heading);
  if(!Number.isFinite(delta))continue;
  const possibilities=outgoing(by,before);
  const alt=possibilities.filter(q=>q.k!==e.k);
  const continuing=before.segment===e.segment;
  let side=Math.abs(delta)>8?Math.sign(delta):0,action='',number=0,label=clean(e.roadName);
  if(ring(e)&&!ring(before)){
   action='circle';side=0;
   const exit=roundExit(legs,i,by);number=exit.number;label=exit.label;
  }else if(!ring(e)&&ring(before)){
   action='leave';side=0;
  }else if(ring(e))continue;
  else if(ramp(e)&&!ramp(before)){
   action=major(before)?'exit':'ramp';
  }else if(ramp(before)&&!ramp(e)&&major(e)){
   action='merge';
  }else if(alt.length&&!continuing&&Math.abs(delta)>32&&Math.abs(delta)<170){
   action='turn';
  }else if(alt.length&&Math.abs(delta)<60&&(major(before)||ramp(before)||!continuing)){
   // Use the other branch to disambiguate a fork even when our own
   // centerline hardly bends. Do not label a side street as a split.
   const branch=alt.map(other=>unwrap(bearing(other.shape,false)-heading))
     .filter(x=>Number.isFinite(x)&&Math.abs(x)<60&&Math.abs(x-delta)>9);
   if(branch.length===1){side=delta<branch[0]?-1:1;action='keep';}
  }
  if(!action)continue;
  cues.push([beg,action,side,number,label]);
 }
 decks.sort((a,b)=>a[0]-b[0]);
 return {revision:1,cues,decks};
}
