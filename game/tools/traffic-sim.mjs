// Far traffic: one directed link at a time; no unsignalled intersection traversal.
// Abstract simulation state is not a physical spawn authorization.
import {directedEdges} from './traffic-graph.mjs';
import {lanePath,TRAFFIC_LANE_VERSION} from './traffic-lanes.mjs';
export function trafficSeeds(graph,limit=4096){
 if(graph?.rulesVersion!==2||graph.laneVersion!==TRAFFIC_LANE_VERSION)return [];
 const used=new Set(),out=[];
 for(const e of directedEdges(graph)){
  if(e.meters<30||e.meters>2000||e.speedKph<=0)continue;
  const key=e.segment+':'+Math.min(e.fromAt,e.toAt)+':'+e.heading;
  if(used.has(key))continue;
  const track=lanePath(e);
  if(!track)continue;
  used.add(key);
  out.push({key,from:e.from,to:e.to,heading:e.heading,meters:e.meters,speedKph:e.speedKph,...track});
  if(out.length>=limit)break;
 }
 return out;
}
export function makeTraffic(graph,limit=4096){const links=trafficSeeds(graph,limit),agents=[];for(let i=0;i<links.length;i++){const l=links[i];for(let s=5;s<l.meters-10&&agents.length<limit;s+=12)agents.push({link:i,s,speed:0});if(agents.length>=limit)break;}return {links,agents};}
export function stepTraffic(state,dt){if(!Number.isFinite(dt)||dt<=0||dt>.25)throw Error('fixed step required');const groups=new Map();for(const a of state.agents){if(!groups.has(a.link))groups.set(a.link,[]);groups.get(a.link).push(a);}for(const [i,as] of groups){const l=state.links[i];let ahead=l.meters-5;as.sort((a,b)=>b.s-a.s);for(const a of as){const gap=Math.max(0,ahead-a.s),target=Math.min(l.speedKph/3.6,Math.sqrt(2*3*gap));a.speed=Math.max(0,Math.min(target,a.speed+2*dt));a.s+=Math.min(gap,a.speed*dt);ahead=a.s-8;}}return state;}
