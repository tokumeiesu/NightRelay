import {roadName} from './drive-book.mjs';
import {roadPassage,trafficPace,ROAD_PASSAGE_VERSION} from './traffic-structures.mjs';
import {edgeRules,canTransition} from './traffic-rules.mjs';
import {TRAFFIC_LANE_VERSION} from './traffic-lanes.mjs';
// Physical connectivity only: do not infer connections from crossing coordinates.
// Restricted segments are retained for inspection but not eligible for NPC preview.
const classes=new Set(['motorway','trunk','primary','secondary','tertiary','residential','living_street','unclassified']);
const coord=p=>Array.isArray(p)&&p.length>=2&&Number.isFinite(p[0])&&Number.isFinite(p[1])&&Math.abs(p[0])<=180&&Math.abs(p[1])<=90;
const distance=(a,b)=>{const rad=Math.PI/180,dl=((b[0]-a[0]+540)%360-180)*rad,dp=(b[1]-a[1])*rad,h=Math.sin(dp/2)**2+Math.cos(a[1]*rad)*Math.cos(b[1]*rad)*Math.sin(dl/2)**2;return 12742000*Math.asin(Math.sqrt(Math.min(1,Math.max(0,h))));};
export function graphFromSegments(collection){
 if(collection?.type!=='FeatureCollection'||!Array.isArray(collection.features)||collection.features.length>100000)throw Error('Invalid road collection');
 const nodes=new Map(),edges=[],seen=new Set();
 for(const f of collection.features){const a=f.properties??{},id=f.id??a.id,line=f.geometry?.coordinates;if(a.subtype!=='road'||!classes.has(a.class)||typeof id!=='string'||seen.has(id)||f.geometry?.type!=='LineString'||!Array.isArray(line)||line.length<2||line.length>10000||!line.every(coord)||!Array.isArray(a.connectors)||a.connectors.length<2||a.connectors.length>1000)continue;
  const refs=a.connectors.map(c=>({id:c.connector_id,at:c.at}));if(refs.some(c=>typeof c.id!=='string'||!c.id||!Number.isFinite(c.at)||c.at<0||c.at>1))continue;refs.sort((a,b)=>a.at-b.at);
  const lengths=[0];for(let i=1;i<line.length;i++)lengths.push(lengths.at(-1)+distance(line[i-1],line[i]));const total=lengths.at(-1);if(total<1)continue;
  const at=t=>{let d=t*total,i=1;while(i<lengths.length-1&&lengths[i]<d)i++;let r=(d-lengths[i-1])/Math.max(1e-10,lengths[i]-lengths[i-1]),x=line[i-1][0],dx=(line[i][0]-x+540)%360-180;return [((x+r*dx+540)%360)-180,line[i-1][1]+r*(line[i][1]-line[i-1][1])];};
  // A parsed directional denial does not invalidate the legal direction.
  // Unknown/conditional rules and geometry-level conflicts still suppress traffic.
  const restricted=['prohibited_transitions','road_flags','level_rules'].some(k=>a[k]!=null&&(!Array.isArray(a[k])||a[k].length>0));
  const rawSide=a.driving_side??a.tags?.driving_side;
  const drivingSide=rawSide==='left'||rawSide==='right'?rawSide:undefined;
  for(const r of refs){const p=at(r.at);if(!nodes.has(r.id))nodes.set(r.id,{id:r.id,position:p,conflict:false});else if(distance(nodes.get(r.id).position,p)>5)nodes.get(r.id).conflict=true;}
  for(let i=1;i<refs.length;i++){let u=refs[i-1],v=refs[i];if(u.id!==v.id&&v.at>u.at){
   const forward=edgeRules(a,'forward',u.at,v.at),backward=edgeRules(a,'backward',u.at,v.at);
   // Partial directional closures cannot justify using the whole centre as a one-way lane.
   const partial=Array.isArray(a.access_restrictions)&&a.access_restrictions.some(r=>Array.isArray(r?.between)&&r.between[0]<v.at&&r.between[1]>u.at&&(r.between[0]>u.at||r.between[1]<v.at));
   const passThrough=restricted&&!partial?roadPassage(a,u.at,v.at):undefined;
   const junctionOnly=restricted&&!partial&&!forward.unresolved&&!backward.unresolved&&Array.isArray(a.prohibited_transitions)&&a.prohibited_transitions.length>0;
   const cruise=partial?undefined:trafficPace(a,u.at,v.at,passThrough);
   edges.push({roadName:roadName(a),cruise,...(passThrough?{passThrough}:{}),...(junctionOnly?{junctionOnly:true}:{}),segment:id,from:u.id,to:v.id,meters:(v.at-u.at)*total,fromAt:u.at,toAt:v.at,previewEligible:!restricted&&!partial&&!forward.unresolved&&!backward.unresolved,class:a.class,forward,backward,drivingSide,shape:[at(u.at),...line.filter((_,j)=>lengths[j]>u.at*total&&lengths[j]<v.at*total),at(v.at)]});
  }if(edges.length>100000)throw Error('Road graph limit');}
  seen.add(id);
 }
 return {schema:1,passageVersion:ROAD_PASSAGE_VERSION,rulesVersion:2,laneVersion:TRAFFIC_LANE_VERSION,kind:'observed-physical-topology',nodes:[...nodes.values()],edges:edges.filter(e=>!nodes.get(e.from).conflict&&!nodes.get(e.to).conflict),driveAuthorized:false};
}
// Directed routes are preview candidates, never permission to ignore missing physical data.
export function directedEdges(graph){const out=[];for(const e of graph.edges){for(const h of ['forward','backward']){const r=e[h];if(!r?.allowed)continue;out.push({...e,...r,heading:h,from:h==='forward'?e.from:e.to,to:h==='forward'?e.to:e.from,shape:h==='forward'?e.shape:[...e.shape].reverse()});}}return out;}
export function previewRoute(graph,start,maxEdges=8){const by=new Map();for(const e of directedEdges(graph)){if(!by.has(e.from))by.set(e.from,[]);by.get(e.from).push(e);}let route=[],visited=new Set([start]),current=start;for(let i=0;i<Math.min(32,Math.max(0,maxEdges));i++){let next=(by.get(current)??[]).filter(e=>!visited.has(e.to)&&(!route.length||canTransition(route.at(-1),e))).sort((a,b)=>a.to.localeCompare(b.to))[0];if(!next)break;route.push(next);visited.add(next.to);current=next.to;}return {start,route,driveAuthorized:false};}
