// A compact index for local traffic. Never expand the population of spawn
// candidates just because a junction has many short connector fragments.
import {readFile,stat} from 'node:fs/promises';
import {sha,atomic} from './import-map.mjs';
import {connectedRoads,passageDetails,ROAD_PASSAGE_VERSION} from './traffic-structures.mjs';
import {directedEdges} from './traffic-graph.mjs';
import {lanePath,TRAFFIC_LANE_VERSION} from './traffic-lanes.mjs';

const maxBytes=24*1024*1024;
export async function saveTrafficPage(file,topology,source){
 if(topology?.rulesVersion!==2||topology.laneVersion!==TRAFFIC_LANE_VERSION||
    !Array.isArray(topology.simulationLinks)||!Array.isArray(topology.edges)||topology.edges.length>100000)return;
 const output=file+'.drives', links=topology.simulationLinks.slice(0,4096);
 const keys=new Map(links.map((link,i)=>[link.key,i]));
 // Route continuation can use short links. The lane fitter still checks
 // geometry, direction, rule conflicts and local traffic side for each one.
 for(const e of directedEdges(connectedRoads(topology))){
  if(links.length>=12288)break;
  if(e.meters<2.25||e.meters>2000||!(e.speedKph>0&&e.speedKph<=20))continue;
  const key=e.segment+':'+Math.min(e.fromAt,e.toAt)+':'+e.heading;
  if(e.unresolved||(!e.previewEligible&&!e.passThrough&&!e.junctionOnly))continue;
  const cruise=e.cruise?.[e.heading==='forward'?0:1];
  const pace=Number.isFinite(cruise)&&cruise>0&&cruise<=58?{cruiseKph:cruise}:{};
  if(keys.has(key)){
   const index=keys.get(key);links[index]={...links[index],...pace};continue;
  }
  const data=passageDetails(e);if(!data)continue;
  const track=lanePath(e.previewEligible?e:{...e,previewEligible:true});if(!track)continue;
  keys.set(key,links.length);
  links.push({key,from:e.from,to:e.to,speedKph:e.speedKph,continuationOnly:!e.previewEligible||e.meters<30,...track,...data,...pace});
 }
 const bytes=Buffer.from(JSON.stringify({schema:1,source,passageVersion:ROAD_PASSAGE_VERSION,rulesVersion:2,laneVersion:TRAFFIC_LANE_VERSION,simulationLinks:links}));
 if(bytes.length>maxBytes)return;
 await atomic(output,bytes);
 await atomic(output+'.sha256',sha(bytes));
}
export async function addTrafficPage(file){
 try{
  const [base,index]=await Promise.all([stat(file),stat(file+'.drives').catch(()=>null)]);
  if(base.size<=0||base.size>maxBytes)return;
  const hash=(await readFile(file+'.sha256','utf8')).trim();
  if(index?.size>0&&index.size<=maxBytes&&index.mtimeMs>=base.mtimeMs){
   const page=await readFile(file+'.drives');
   const stamp=await readFile(file+'.drives.sha256','utf8').catch(()=>'');
   const head=page.subarray(0,180).toString();
   if(sha(page)===stamp.trim()&&head.includes('"source":"'+hash+'"')&&head.includes('"passageVersion":'+ROAD_PASSAGE_VERSION+','))return;
  }
  const source=await readFile(file);
  if(source.length>maxBytes||sha(source)!==hash)return;
  await saveTrafficPage(file,JSON.parse(source),hash);
 }catch{
  // Legacy pages remain playable even when their graph is incomplete.
 }
}
