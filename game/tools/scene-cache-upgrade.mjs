// Upgrade the active scene from its own data. Never fetch, condition ground,
// or reinterpret a registered survey. Keep raw tile and appearance caches intact.
import {readFile,stat,mkdir} from 'node:fs/promises';
import {resolve} from 'node:path';
import {loadDeckMap,alignDecks} from './mapped-decks.mjs';
import {connectRoads,protectPierSites} from './road-structures.mjs';
import {planArchitecture} from './architecture.mjs';
import {atomic,sha} from './import-map.mjs';
import {sectionWidth} from './carriageways.mjs';
export const sceneDetailGeneration=5;
const limit=32*1024*1024;
const validTile=t=>t?.z===14&&[t.x,t.y].every(x=>Number.isInteger(x)&&x>=0&&x<16384);
const point=q=>Array.isArray(q)&&q.length===2&&q.every(x=>typeof x==='number'&&Number.isFinite(x)&&Math.abs(x)<30000);
export function upgradeRegion(region,expected,observations=new Map()){
 const {tile,window,terrain,roads,size}=region??{};
 if(region?.schema!==1||!validTile(tile)||!validTile(expected)||tile.x!==expected.x||tile.y!==expected.y||
  ![1,3,5].includes(window?.width)||!Number.isFinite(size)||size<10||size>15000||
  !Number.isInteger(terrain?.n)||terrain.n<2||terrain.n>321||terrain.heights?.length!==terrain.n**2||
  !Array.isArray(roads)||roads.length>20000||roads.some(r=>!r||!point(r.a)||!point(r.b)))
  throw Error('Wrong or invalid active scene; previous region retained');
 if(terrain.conditioning?.version===1)throw Error('Obsolete collision terrain requires normal refresh');
 if(Object.hasOwn(region,'measuredLocalGeo'))throw Error('Registered terrain is not eligible for a generic scene upgrade');
 if((region.sceneDetailGeneration??0)>=sceneDetailGeneration)
  throw Error('Scene already current or newer');
 // Older mergeWindow snapshots are either raw or already modelled. Never
 // split an existing tunnel again or discard a previously accepted profile.
 const alreadyProfiled=roads.some(r=>r.structure||r.tunnelGroup||r.chainA!==undefined||r.joinA);
 const hasDeck=roads.some(r=>r.bridge||r.structure==='bridge'||r.mappedLayerHint>0||sectionWidth(r)!==r.width)||observations.size>0;
 const protectedDeck=roads.some(r=>r.structure==='bridge'&&r.riseEvidence!=='inferred-layer-clearance');
 const revise=hasDeck&&!protectedDeck;
 let input=roads;
 if(revise){
  const groups=new Map(),span=size/window.width;
  input=roads.map((r,i)=>{
   if(r.tunnel||r.tunnelGroup||r.structure==='footbridge')return {...r};
   const next={...r};
   for(const key of ['joinA','joinB','junctionA','junctionB','apronA','apronB','chainA','chainB','gradeA','gradeB','pier','portalA','portalB','gore'])delete next[key];
   if(r.structure==='bridge')for(const key of ['structure','riseEvidence','riseA','riseB'])delete next[key];
   const section=r.tileSection??0;
   if(!groups.has(section))groups.set(section,[]);
   groups.get(section).push(i);
   return next;
  });
  const portions=new Map();
  let spare=20000-input.length;
  for(const [section,indices] of groups){
   const origin=[(section%window.width-(window.width-1)/2)*span,(Math.floor(section/window.width)-(window.width-1)/2)*span];
   const evidence=observations.get(section);
   if(!evidence?.length)continue;
   const fitted=alignDecks(indices.map(i=>({...input[i],_sectionRow:i})),span,evidence,origin,{split:true,spare});
   spare-=fitted.length-indices.length;
   for(const row of fitted){
    const {_sectionRow:order,...part}=row;
    if(!portions.has(order))portions.set(order,[]);
    portions.get(order).push(part);
   }
  }
  if(portions.size)input=input.flatMap((r,i)=>portions.get(i)??[r]);
 }
 const patched=alreadyProfiled&&!revise?roads:connectRoads(input,{tiles:window.tiles??[],size:size/window.width,
  width:window.width,buildings:region.buildings??[],retainTubes:true});
 const updated=protectPierSites(patched,region.buildings??[]).roads;
 // Keep footprint-only exclusions and registered geometry unmodified. Replan
 // solids against all neighbours, including outlines without extrusion data.
 let buildings=region.buildings;
 if(Array.isArray(buildings)){
  const solids=buildings.filter(b=>b&&b.height>0&&Array.isArray(b.ring));
  if(solids.length){
   const copies=new Map(solids.map(b=>[b,{...b}]));
   planArchitecture([...copies.values()],updated,{tile,span:size/window.width,width:window.width,objects:buildings});
   buildings=buildings.map(b=>copies.get(b)??b);
  }
 }
 return {...region,roads:updated,buildings,sceneDetailGeneration,
  ...(revise?{deckProfileRevision:1}:{})};
}
export async function upgradeActiveScene(dir,expected,output){
 const original=resolve(dir,'region.json'),info=await stat(original);
 if(!info.isFile()||info.size<1||info.size>limit)throw Error('Active scene size');
 const raw=await readFile(original),region=JSON.parse(raw),observations=new Map();
 const w=region?.window?.width;
 if([1,3,5].includes(w)&&Array.isArray(region.window.tiles)){
  for(const t of region.window.tiles.slice(0,w*w)){
   if(!validTile(t)||!Number.isInteger(t.ix)||!Number.isInteger(t.iy))continue;
   const data=await loadDeckMap(dir,t);
   if(data.length)observations.set(t.iy*w+t.ix,data);
  }
 }
 const next=upgradeRegion(region,expected,observations);
 const bytes=Buffer.from(JSON.stringify(next));if(bytes.length>limit)throw Error('Upgraded scene size');
 const backup=resolve(dir,'scene-cache-history');await mkdir(backup,{recursive:true});
 await atomic(resolve(backup,'region-'+sha(raw)+'.json'),raw);
 await atomic(output,bytes);
 return next;
}
