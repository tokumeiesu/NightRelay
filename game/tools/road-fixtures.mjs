import {highStreet} from './high-street.mjs';
import {parkingPaint} from './parking-paint.mjs';
import {placeJapanSigns} from './jp-road-signs.mjs';
import {normalizeSign} from './sign-catalog.mjs';
// Explicit tagged OSM geometry from bounded OpenPlanetData static ranges.
// No public Overpass or editing API is used by NIGHT RELAY.
import {readFile,lstat,mkdir,open,unlink,readdir,mkdtemp,rm,chmod} from 'node:fs/promises';
import {resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {spawn,execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {gzip,gunzip,inflateRawSync} from 'node:zlib';
import {createServer} from 'node:http';
import {atomic,sha,tileAt} from './import-map.mjs';
import {highwayCorridors,urbanParkingCorridors} from './highway-access.mjs';
import {decodeRoadXML} from './road-osm-xml.mjs';
import {readOpen} from './open-earth.mjs';
import {publishLandscape} from './mapped-landscape.mjs';
import {goreHatch} from './gore-hatch.mjs';
import {mappedDams} from './mapped-dams.mjs';
import {sceneInfrastructure} from './scene-infrastructure.mjs';
import {agencyCredit,assembleAgencyRoadPaint,loadAgencyRoadPaint} from './agency-road-paint.mjs';
import {publishDeckMap} from './mapped-decks.mjs';
import {attachApproaches,joinTrackEnds} from './street-approaches.mjs';
import {trafficJurisdiction} from './traffic-lanes.mjs';
const tool=fileURLToPath(import.meta.url),run=promisify(execFile),DAY=86400000;
const ROOT='road-fixtures-v1';
export const ROAD_CREDIT='ﾂｩ OpenStreetMap contributors (ODbL) | https://www.openstreetmap.org/copyright';
const SNAPSHOT_CREDIT=ROAD_CREDIT+' | OpenPlanetData';
const GOB='https://download.openplanetdata.com/osm/planet/gob/v1/planet-latest.osm.gob';
const RELEASE='https://github.com/clarisma/geodesk-gol/releases/download/v2.5.4/';
const TOOL={
 'win32-x64':['win','gol.exe','c3ab189b8dc77a58b0e5b5ff49b033bd21cb931877da9253a19de1345964c5fe'],
 'linux-x64':['linux','gol','02b31849c9b11fec7d6d55cba180760cd6829feb817819ad1d32ef02dddeb1ef']
};
const MAXOUT=512*1024, MAXRAW=3*1024*1024, MAXGOL=92*1024*1024, N=16384;
const contextSpec='w[waterway=river,stream,canal,dam,weir], a[waterway=dam,weir], w[man_made=dam], a[man_made=dam], w[barrier=hedge], a[natural=shrubbery,scrub,grassland], a[landuse=grass], a[access=private], w[barrier=fence,wall,railing,retaining_wall,city_wall], n[barrier=gate,lift_gate,swing_gate,sliding_gate,entrance,kissing_gate,stile,turnstile], n[entrance=main,yes,garage,service]';
const fixturesSpec='n[highway=traffic_signals], n[crossing=traffic_signals], n[highway=crossing][crossing:signals=yes], w[highway=primary_link,secondary_link,tertiary_link], n[traffic_sign], w[traffic_sign], n[hazard], w[hazard], n[emergency=phone], n[highway=emergency_bay,passing_place,elevator], n[amenity=toilets,parking_entrance], n[tourism=information][information=guidepost], n[traffic_sign:forward], n[traffic_sign:backward], n[highway=milestone][ref], n[highway=emergency_access_point], n[highway=rest_area,services], n[highway=traffic_sign], w[highway][traffic_sign:forward], w[highway][traffic_sign:backward], w[highway][maxheight], w[highway][maxweight], w[highway][maxwidth], w[highway][minspeed], w[highway][hazmat=no], w[highway][overtaking=no], n[highway=stop,give_way], n[traffic_calming], w[highway][maxspeed], w[highway][maxspeed:forward], w[highway][maxspeed:backward], w[highway][ref], w[turn:lanes], w[turn:lanes:forward], w[turn:lanes:backward], w[highway][bus:lanes], w[highway][bus:lanes:forward], w[highway][bus:lanes:backward], w[highway][psv:lanes], w[highway][psv:lanes:forward], w[highway][psv:lanes:backward], w[highway][parking:left:restriction], w[highway][parking:right:restriction], w[highway][incline], w[barrier=guard_rail], w[barrier=kerb], w[highway=footway][footway=sidewalk][tactile_paving], w[barrier=threshold], w[entrance][kerb], w[road_marking], a[road_marking=gore_chevron], w[footway=crossing], w[cycleway=crossing], w[path=crossing], n[highway=crossing], n[kerb][tactile_paving], n[barrier=kerb][kerb=lowered,flush], w[highway=footway][footway=sidewalk], n[barrier=toll_booth], n[highway=toll_gantry], n[highway=services,rest_area], a[highway=services,rest_area], a[amenity=parking,parking_space], w[highway=motorway,motorway_link,service], w[highway][lanes], w[highway][sidewalk], w[highway][sidewalk:left], w[highway][sidewalk:right], w[highway][sidewalk:both], w[highway][lanes:forward][lanes:backward], w[highway][destination], w[highway][destination:forward], w[highway][destination:backward], w[highway][destination:ref], w[highway][destination:ref:forward], w[highway][destination:ref:backward], w[railway=rail,light_rail,tram,monorail,subway,narrow_gauge,funicular], n[railway=station,halt,tram_stop,subway_entrance,buffer_stop], n[public_transport=station][subway=yes], n[railway=stop][subway=yes], a[building=train_station], a[railway=platform], w[railway=platform], a[railway=station,halt], a[public_transport=station][train=yes], n[highway=motorway_junction], w[highway=trunk,trunk_link], n[highway=bus_stop], n[amenity=shelter][shelter_type=public_transport], n[public_transport=platform][bus=yes], n[public_transport=platform][tram=yes], n[public_transport=stop_position][train=yes], n[public_transport=station], n[amenity=ferry_terminal], n[aerialway=station], n[railway=level_crossing,tram_level_crossing], w[embedded_rails], w[embedded_rails:lanes], w[highway=primary,secondary,tertiary,unclassified,residential,living_street], a[power=generator][generator:source=solar], a[power=plant][plant:source=solar], w[landuse=farmland,paddy,greenhouse_horticulture], w[building=greenhouse]';
const f=x=>Number.isFinite(x),pt=p=>Array.isArray(p)&&p.length>=2&&f(p[0])&&f(p[1])&&Math.abs(p[0])<=180&&Math.abs(p[1])<=85.052;
const valid=t=>t?.z===14&&[t.x,t.y].every(v=>Number.isInteger(v)&&v>=0&&v<N);
const key=t=>'14-'+t.x+'-'+t.y;
const region=(dir,t)=>resolve(dir,ROOT,key(t)+'.json');
const store=dir=>resolve(dir,ROOT);
const tileLat=y=>Math.atan(Math.sinh(Math.PI*(1-2*y/N)))*180/Math.PI;
export const bbox=t=>[t.x/N*360-180,tileLat(t.y+1),(t.x+1)/N*360-180,tileLat(t.y)];
const belongs=(q,b)=>q[0]>=b[0]&&q[0]<b[2]&&q[1]>b[1]&&q[1]<=b[3];
const round=q=>q.slice(0,2).map(x=>Math.round(x*1e8)/1e8);
function world(q,lat){return [q[0]*111319.49*Math.cos(lat*Math.PI/180),q[1]*111319.49];}
const dist=(a,b,lat)=>Math.hypot(...world(a.map((v,i)=>v-b[i]),lat));
function clip(a,b,e){
 const d=[b[0]-a[0],b[1]-a[1]];
 if(Math.abs(d[0])>.9||Math.abs(d[1])>.9)return null;
 let lo=0,hi=1;
 for(let k=0;k<2;k++){
  if(d[k]===0){if(a[k]<e[k]||a[k]>e[k+2])return null;continue;}
  const u=(e[k]-a[k])/d[k],v=(e[k+2]-a[k])/d[k];
  lo=Math.max(lo,Math.min(u,v));hi=Math.min(hi,Math.max(u,v));
 }
 if(hi-lo<1e-7)return null;
 return [lo,hi].map(z=>round(a.map((k,i)=>k+d[i]*z)));
}
const evidence=t=>{
 for(const k of ['crossing:markings','crossing','crossing_ref','footway:crossing:markings'])
  if(k==='crossing:markings'&&t[k]!==undefined)
   return (t[k]==='zebra'||t[k]==='lines'&&[undefined,'white'].includes(t['crossing:markings:colour']??t['crossing:markings:color']))?k+'='+t[k]:'';
  else if(t[k]==='zebra')return k+'=zebra';
 return '';
};
const curbHeight=t=>{
 const raw=t['kerb:height']??t.height;
 const m=/^(\d+(?:\.\d+)?)\s*(mm|cm|m)?$/.exec(String(raw??'').trim());
 return m?Number(m[1])/(m[2]==='mm'?1000:m[2]==='cm'?100:1):NaN;
};
const curbProfile=t=>t.kerb==='flush'?'flush-level':t.kerb==='lowered'?'low-level':'';
const plausibleCurb=(h,profile)=>!f(h)||(profile==='flush-level'?h>=0&&h<=.01:profile==='low-level'?h>=.005&&h<=.04:true);
const clean=t=>!(t.bridge&&t.bridge!=='no'||t.tunnel&&t.tunnel!=='no'||t.layer&&t.layer!=='0'||t.location==='underground'||t.highway==='construction'||t.abandoned==='yes'||t.disused==='yes'||t.ruins==='yes'||['highway','barrier','road_marking','traffic_sign'].some(k=>t['disused:'+k]||t['abandoned:'+k]||t['demolished:'+k]));
// Keep bends at staggered refuges; a single chord may cut diagonally
// across the intersection. Discard the short step along a traffic island.
function crossingLegs(points,lat){
 const paths=[],v=points.map(p=>world(p,lat));
 let start=0;
 const emit=end=>{
  const d=dist(points[start],points[end],lat);
  if(d>=1.2&&d<=69)paths.push([points[start],points[end]]);
 };
 for(let i=1;i<v.length-1&&paths.length<8;i++){
  const u=v[i][0]-v[start][0],w=v[i][1]-v[start][1];
  const a=v[i+1][0]-v[i][0],b=v[i+1][1]-v[i][1];
  const product=Math.hypot(u,w)*Math.hypot(a,b);
  if(product<.06||u*a+w*b>product*.955)continue;
  emit(i);start=i;
 }
 if(paths.length<8)emit(v.length-1);
 return paths;
}
function fid(r){
 const n=String(r.id??r.properties?.id??'').replace(/^osm:/,'');
 if(/^atlas-[a-z0-9-]{1,38}-[a-f0-9]{16}$/.test(n)&&r.openSource&&['Point','LineString'].includes(r.geometry?.type))return n;
 const im=/^(?:(node|way|n|w)[/:]?)?(\d{1,16})$/i.exec(n.toLowerCase());
 if(!im||!Number.isSafeInteger(Number(im[2])))return '';
 const g=r.geometry?.type;
 const inferred=g==='Point'?'n':g==='LineString'||g==='Polygon'&&r.properties?.road_marking==='gore_chevron'?'w':'';
 const source=im[1]?.[0]?.toLowerCase()??inferred;
 return source&&inferred&&source===inferred?'osm:'+source+im[2]:'';
}
export function normalizeRoadFixtures(t,doc){
 if(!valid(t)||!Array.isArray(doc?.features)||doc.features.length>14000)throw Error('Unsupported road feature input');
 const bounds=bbox(t),lat=(bounds[1]+bounds[3])*.5,fixtures=[],marks=[],seen=new Set(),crossNodes=[],crossWays=[],sidewalks=[],tactileEnds=[],kerbEnds=[],kerbWays=[];
 const countryAt=p=>trafficJurisdiction(p)?.code??'';
 const constants={schema:1,normalizer:48,tile:{z:14,x:t.x,y:t.y},source:ROAD_CREDIT};
 const add=(arr,row)=>{if(!seen.has(row.id)){seen.add(row.id);arr.push(row);}};
 function mark(ref,tag,shape,cross=false,detail='',dashPhaseCm=null,crossWidth=null){
  const kind=detail||(cross?'crossing-zebra':'stop-line');
  if(!shape?.every(pt)||shape.length<2||shape.length>24||!shape.every(q=>detail?q[0]>=bounds[0]-1e-8&&q[0]<=bounds[2]+1e-8&&q[1]>=bounds[1]-1e-8&&q[1]<=bounds[3]+1e-8:belongs(q,bounds)))return;
  const ends=[shape[0],shape.at(-1)],width=dist(...ends,lat);
  if(width<(cross?2.1:1.1)||width>(cross?32:28))return;
  // A striped crossing/solid transverse line must be straight in its mapped
  // portion. Do not flatten curves, islands or roundabout crossings into paint.
  const [a,b]=ends.map(q=>world(q,lat)),dx=b[0]-a[0],dy=b[1]-a[1];
  if(shape.some(q=>{const p=world(q,lat);return Math.abs((p[0]-a[0])*dy-(p[1]-a[1])*dx)/width>.23;}))return;
  if(marks.some(m=>m.kind===kind&&(
     dist(m.shape[0],ends[0],lat)+dist(m.shape[1],ends[1],lat)<.6||
     dist(m.shape[0],ends[1],lat)+dist(m.shape[1],ends[0],lat)<.6)))return;
  const middle=ends[0].map((x,i)=>(x+ends[1][i])*.5), jp=kind==='crossing-zebra'&&countryAt(middle)==='JP';
  const parsed=/^(\d+(?:\.\d+)?)\s*m?$/.exec(String(crossWidth??'').trim());
  const mapped=parsed&&Number(parsed[1])>=.8&&Number(parsed[1])<=12?Number(parsed[1]):0;
  add(marks,{id:ref+':mark',kind,shape:ends.map(round),sourceTag:tag,...(dashPhaseCm===null?{}:{dashPhaseCm}),...(jp?{paintProfile:'JP-201',crosswalkWidthM:mapped||4,widthBasis:mapped?'mapped':'standard-default'}:{})},160);
 }
 for(const r of doc.features){
  const id=fid(r),q=r?.geometry?.coordinates,tags=r?.properties;
  if(!id||!tags||typeof tags!=='object')continue;
  const pathCross=['footway','cycleway','path','pedestrian'].includes(tags.highway)&&
    (tags[tags.highway]==='crossing'||tags.footway==='crossing'||tags.cycleway==='crossing'||tags.crossing==='marked');
  // Keep an explicit road crossing over water, but do not turn an ordinary
  // pedestrian overpass into paint on the street below it.
  const isDeck=!!(tags.bridge&&!['no','false','0'].includes(tags.bridge)&&Number(tags.layer??1)>0);
  if(!clean(tags)&&!(isDeck&&(pathCross||tags.highway==='crossing')&&
      clean({...tags,bridge:'no',layer:'0'})))continue;
  if(r.geometry.type==='Point'&&pt(q)&&belongs(q,bounds)){
   const direction=tags['traffic_sign:direction']??tags['traffic_signals:direction']??tags.direction;
   const bearing=typeof direction==='string'&&/^\d{1,3}(?:\.\d{1,2})?$/.test(direction)&&Number(direction)<360?Number(direction):null;
   const endpointProfile=curbProfile(tags),endpointH=curbHeight(tags);
   if(tags.barrier==='kerb'&&endpointProfile&&plausibleCurb(endpointH,endpointProfile))
    kerbEnds.push({id,p:round(q),profile:endpointProfile,h:endpointH});
   if(['lowered','flush','rolled'].includes(tags.kerb)&&['yes','contrasted'].includes(tags.tactile_paving))tactileEnds.push({id,p:round(q)});
   if(tags.highway==='crossing'){
    if(!isDeck&&evidence(tags))crossNodes.push({id,p:round(q),tag:evidence(tags)});
    const forbidden=['no','none','unmarked','separate'].includes(tags['crossing:markings'])||
      ['no','unmarked','informal'].includes(tags.crossing)||tags.foot==='no';
    // Do not invent a width or a bearing for a lone crossing node. The
    // on-screen road mesh supplies its endpoints after pairing and grading.
    const w=Number.parseFloat(tags.width);
    add(marks,{id:id+':crossing-site',kind:forbidden?'crossing-omit':'crossing-site',shape:[round(q)],
      sourceTag:evidence(tags)||'highway=crossing',...(isDeck?{deckCrossing:true}:{}),...(w>=1&&w<=10?{crosswalkWidthM:w}:{})});
   }
   if(isDeck)continue;
   const sign=normalizeSign(tags);
   const kind=(tags.highway==='traffic_signals'||tags.highway==='crossing'&&
    (tags.crossing==='traffic_signals'||tags['crossing:signals']==='yes'))?'signal':typeof tags.traffic_sign==='string'&&
     (/^[A-Za-z0-9][A-Za-z0-9_:+,; .\[\]\/-]{0,56}$/.test(tags.traffic_sign)||sign.type!=='generic')&&!['no','none','unknown'].includes(tags.traffic_sign)?'sign':'';
   if(kind)add(fixtures,{id,kind,shape:[round(q)],...(bearing===null?{}:{bearing}),...(kind==='sign'?sign:kind==='signal'?{country:['US','JP'].includes(tags['addr:country'])?tags['addr:country']:'',layout:['horizontal','vertical'].includes(tags['traffic_signals:layout'])?tags['traffic_signals:layout']:''}:{})},360);
   continue;
  }
  if(tags.road_marking==='gore_chevron'&&tags.disused!=='yes'&&tags.abandoned!=='yes'&&
     [undefined,'white'].includes(tags.colour??tags.color)){
   const ring=r.geometry.type==='LineString'?q:r.geometry.type==='Polygon'&&q?.length===1?q[0]:null;
   if(ring?.every(p=>pt(p)&&belongs(p,bounds))){
     const scale=[111319.49*Math.cos(lat*Math.PI/180),111319.49],jp=countryAt(ring[0])==='JP';
    const rows=goreHatch(ring,scale,jp);
    const outline=jp&&rows.length?goreHatch(ring,scale,true,true):[];
    for(const [i,shape] of rows.entries())add(marks,{id:id+':gore:'+i,kind:'white-gore-hatch',sourceTag:'road_marking=gore_chevron',shape:shape.map(round),...(jp?{paintProfile:'JP-107'}:{})},96);
    for(const [i,shape] of outline.entries())add(marks,{id:id+':gore-outline:'+i,kind:'white-gore-outline',sourceTag:'road_marking=gore_chevron',shape:shape.map(round)},96);
   }
   continue;
  }
  if(r.geometry.type!=='LineString'||!Array.isArray(q)||q.length<2||!q.every(pt))continue;
  if(pathCross&&q.length<=48){
   const tag=evidence(tags);
   const blocked=['no','none','unmarked'].includes(tags['crossing:markings'])||
       ['unmarked','no','informal'].includes(tags.crossing)||tags.foot==='no';
   const complete=q.length<=24&&q.every(x=>belongs(x,bounds));
   if(!isDeck&&complete)crossWays.push({id,q,width:tags.width,tag,explicit:tags['crossing:markings']!==undefined,blocked});
   else if(q.some(x=>belongs(x,bounds))){
    // Preserve both ends where a crossing straddles a z14 seam. The
    // shared id suppresses the duplicate from the neighbouring tile.
    const width=Number.parseFloat(tags.width);
    for(const [i,leg] of crossingLegs(q,lat).entries()){
     if(!leg.some(x=>belongs(x,bounds)))continue;
     add(marks,{id:id+':seam:'+i,kind:blocked?'crossing-omit':'crossing-site',shape:leg.map(round),
      sourceTag:tag||'footway=crossing',...(isDeck?{deckCrossing:true}:{}),...(width>=1&&width<=10?{crosswalkWidthM:width}:{})});
    }
   }
   if(isDeck)continue;
  }
  if(tags.highway==='footway'&&tags.footway==='sidewalk')sidewalks.push([q[0],q[1],q.at(-2),q.at(-1)]);
  if(['lane_divider','edge_line'].includes(tags.road_marking)&&['solid','dashed','broken'].includes(tags.stroke)&&(['white','yellow'].includes(tags.colour??tags.color))){
   const colour=tags.colour??tags.color;
   const stroke=tags.stroke==='solid'?'solid':'dashed';
   const markKind=colour+(tags.road_marking==='edge_line'?'-edge-':'-lane-')+stroke;
   const limit=Math.min(q.length-1,120);
   let chainCm=0;
   for(let j=0;j<limit;j++){
    const from=chainCm;
    chainCm+=dist(q[j],q[j+1],(q[j][1]+q[j+1][1])*.5)*100;
    const seg=clip(q[j],q[j+1],bounds);if(!seg)continue;
    const clippedAt=dist(q[j],seg[0],(q[j][1]+q[j+1][1])*.5)*100,part=dist(seg[0],seg[1],(q[j][1]+q[j+1][1])*.5)*100;
    const n=Math.ceil(dist(seg[0],seg[1],lat)/23.);
    if(n<1||n>32)continue;
    for(let k=0;k<n;k++){
     const interpolate=t=>round(seg[0].map((v,i)=>v+(seg[1][i]-v)*t));
     mark(id+':'+j+':'+k,'road_marking='+tags.road_marking+';stroke='+stroke+';colour='+colour,[interpolate(k/n),interpolate((k+1)/n)],false,markKind,stroke==='dashed'?((from+clippedAt+k*part/n)%600):null);
    }
   }
  }
  if((tags.road_marking==='stop_line'||tags.road_marking==='solid_stop_line')&&(!(tags.colour??tags.color)||(tags.colour??tags.color)==='white')){
   if(tags.stroke===undefined||['solid','continuous'].includes(tags.stroke)){
    const prior=marks.length;
    mark(id,'road_marking='+tags.road_marking,q,false);
    // An optional mapped direction is provenance only. Geometry, not the
    // sign face, sets the orientation of this symmetric pavement stripe.
    if(marks.length>prior&&['forward','backward'].includes(tags.direction))
     marks.at(-1).sourceDirection=tags.direction;
   }
  }
  const tactile=tags.highway==='footway'&&tags.footway==='sidewalk'&&['yes','contrasted','warning','guidance'].includes(tags.tactile_paving);
  const kind=tactile?'tactile':tags.barrier==='guard_rail'?'guardrail':
    tags.barrier==='threshold'||tags.entrance&&['raised','lowered','rolled'].includes(tags.kerb)?'threshold':
    tags.barrier==='kerb'&&tags.kerb!=='no'?'curb':'';
  if(!kind)continue;
  // Keep actual bends. Long roads are clipped at the cell edge, not bridged
  // across absent points. Each published piece has an independently stable id.
  const h=curbHeight(tags), tagged=curbProfile(tags);
  const profile=kind==='curb'?(tagged==='low-level'&&h>.04&&h<=.32?'lowered':tagged||(tags.kerb==='rolled'?'lowered':'')):'';
  if(kind==='curb')kerbWays.push(q);
  if(!plausibleCurb(h,profile))continue;
  const hValid=kind==='curb'&&f(h)&&(profile?profile!=='flush-level'&&(profile==='low-level'?h>=.005&&h<=.04:h>=.02&&h<=.32):h>=.02&&h<=.32);
  let chain=[],ix=0,run=0;const maxRun=kind==='tactile'?2.7:kind==='curb'?9.:Infinity;
  const flush=()=>{if(chain.length>1)add(fixtures,{id:id+':'+ix++,kind,shape:chain,...(hValid?{heightM:h}:{}),...(profile?{profile}:{}),...(kind==='tactile'?{profile:tags.tactile_paving==='warning'?'warning':tags.tactile_paving==='guidance'?'guidance':'inferred-guidance',placement:'explicit-sidewalk'}:{})},kind==='tactile'||kind==='curb'?620:360);chain=[];run=0;};
  for(let j=0;j<q.length-1;j++){
   const s=clip(q[j].slice(0,2),q[j+1].slice(0,2),bounds);
   if(!s||dist(s[0],s[1],lat)<.38){flush();continue;}
   if(chain.length&&dist(chain.at(-1),s[0],lat)>.06)flush();
   const len=dist(s[0],s[1],lat),parts=Math.max(1,Math.ceil(len/maxRun));
   if(parts>300)continue;
   if(!chain.length)chain.push(s[0]);
   for(let k=0;k<parts;k++){
    const begin=k===0?s[0]:round(s[0].map((v,i)=>v+(s[1][i]-v)*k/parts));
    if(run+len/parts>maxRun+.01&&chain.length>1){flush();chain.push(begin);}
    chain.push(k===parts-1?s[1]:round(s[0].map((v,i)=>v+(s[1][i]-v)*(k+1)/parts)));run+=len/parts;
    if(chain.length>=24){const end=chain.at(-1);flush();chain.push(end);}
   }
  }
  flush();
 }
 for(const n of tactileEnds){
  const directions=[];for(const way of sidewalks){for(const [a,b] of [[way[0],way[1]],[way[3],way[2]]]){
   if(dist(n.p,a,lat)>.18)continue; const span=dist(a,b,lat);if(span>=.85)directions.push({a,b,span});
  }}
  if(directions.length!==1)continue;const {a,b,span}=directions[0];
  const at=m=>round(a.map((v,i)=>v+(b[i]-v)*m/span));
  const shape=[at(.29),at(.60)];if(!shape.every(p=>belongs(p,bounds)))continue;
  add(fixtures,{id:n.id+":tactile",kind:"tactile",shape,profile:"inferred-warning",placement:"explicit-sidewalk"},360);
 }
 // A node fixes the location of the seam, not its span. Only bridge a
 // visualization across the recorded pedestrian alignment at an exact,
 // unambiguous endpoint. No placeholder wall at a traffic-control node.
 for(const n of kerbEnds){
  const ends=[];
  for(const c of crossWays)for(const [a,b] of [[c.q[0],c.q[1]],[c.q.at(-1),c.q.at(-2)]]){
   if(dist(n.p,a,lat)<=.04&&dist(a,b,lat)>=.4)ends.push({a,b,way:c});
  }
  if(ends.length!==1)continue;
  const p=world(n.p,lat);
  if(kerbWays.some(q=>q.some((a,i)=>{
   if(i+1===q.length)return false;
   const [u,v]=[a,q[i+1]].map(w=>world(w,lat)),dx=v[0]-u[0],dy=v[1]-u[1],l=dx*dx+dy*dy;
   if(l<.015)return false;
   const t=Math.max(0,Math.min(1,((p[0]-u[0])*dx+(p[1]-u[1])*dy)/l));
   return Math.hypot(u[0]+dx*t-p[0],u[1]+dy*t-p[1])<.28;
  })))continue; // defer to separately mapped curb geometry
  const {a,b,way}=ends[0];
  const u=world(a,lat),v=world(b,lat),len=Math.hypot(v[0]-u[0],v[1]-u[1]);
  const w=/^(\d+(?:\.\d+)?)\s*m?$/.exec(String(way.width??'').trim());
  const width=w&&Number(w[1])>=.7&&Number(w[1])<=6?Math.min(2.4,Number(w[1])):1.35;
  const axis=[-(v[1]-u[1])/len,(v[0]-u[0])/len];
  const deg=[111319.49*Math.cos(lat*Math.PI/180),111319.49];
  const shape=[-width/2,width/2].map(t=>round(n.p.map((x,i)=>x+t*axis[i]/deg[i])));
  if(!shape.every(p=>belongs(p,bounds)))continue;
  add(fixtures,{id:n.id+':crossing-kerb',kind:'curb',shape,profile:n.profile,placement:'mapped-crossing-end',
     sourceWay:way.id,bearing:(Math.atan2(v[0]-u[0],v[1]-u[1])*180/Math.PI+360)%360,...(f(n.h)&&n.profile==='low-level'?{heightM:n.h}:{})},620);
 }
 for(const r of crossWays)if(!r.blocked&&r.tag)
  mark(r.id,r.tag,r.q,true,r.tag==='crossing:markings=lines'?'crossing-lines':'',null,r.width);
 const corroborated=new Map();
 for(const n of crossNodes){
  // A painted node can corroborate the one very close, explicitly mapped
  // ways alignment, not supply an imaginary length or direction.
  const p=world(n.p,lat);
  const matches=crossWays.filter(r=>!r.blocked&&r.q.some((q,i)=>{
   if(i===r.q.length-1)return false;
   const a=world(q,lat),b=world(r.q[i+1],lat);const dx=b[0]-a[0],dy=b[1]-a[1],l=dx*dx+dy*dy;
   if(l<.03)return false;
   const u=((p[0]-a[0])*dx+(p[1]-a[1])*dy)/l;
   return u>=-.015&&u<=1.015&&Math.hypot(a[0]+u*dx-p[0],a[1]+u*dy-p[1])<.58;
  }));
  if(matches.length===1&&!matches[0].explicit&&!matches[0].tag){
   const way=matches[0],prior=corroborated.get(way);
   corroborated.set(way,prior===undefined||prior===n.tag?n.tag:'');
  }
 }
 for(const [way,tag] of corroborated)if(tag)
  mark(way.id,tag,way.q,true,tag==='crossing:markings=lines'?'crossing-lines':'',null,way.width);
 for(const w of crossWays){
  if(w.q.length<2||!w.q.every(pt))continue;
  if(!w.blocked&&seen.has(w.id+':mark'))continue;
  const width=Number.parseFloat(w.width);
  for(const [i,leg] of crossingLegs(w.q,lat).entries()){
   add(marks,{id:w.id+':crossing-site'+(i?':'+i:''),kind:w.blocked?'crossing-omit':'crossing-site',
     shape:leg.map(round),sourceTag:w.tag||'footway=crossing',...(width>=1&&width<=10?{crosswalkWidthM:width}:{})});
  }
 }
  // Aisle edges are separate from parking-row striping. No claim about measured spaces,
 // drive opening hours, kerbs or actual width absent in the source.
 for(const f of doc.features){const p=f?.properties,q=f?.geometry?.coordinates;
  if(f?.geometry?.type!=='LineString'||!p||p.highway!=='service'||p.service!=='parking_aisle'||
     !['paved','asphalt','concrete','concrete:lanes','paving_stones'].includes(p.surface)||!clean(p)||
     !Array.isArray(q)||q.length<2||q.length>1800)continue;
  const id=String(f.id??'').match(/^(?:way[/:]?|w)?(\d{1,16})$/i)?.[1];if(!id)continue;
  for(let i=1;i<q.length;i++){
   const a=q[i-1],b=q[i];if(!Array.isArray(a)||!Array.isArray(b)||a.length<2||b.length<2||
      ![...a.slice(0,2),...b.slice(0,2)].every(Number.isFinite))continue;
   const fit=clip(a.slice(0,2),b.slice(0,2),bounds);if(!fit)continue;
   const len=dist(...fit,lat);if(len<1.2||len>850)continue;
   const n=Math.ceil(len/14);
   for(let k=0;k<n;k++){
    const point=m=>round(fit[0].map((v,j)=>v+(fit[1][j]-v)*m/n));
    add(fixtures,{id:'osm:w'+id+':paved-aisle:'+i+':'+k,kind:'parking-aisle',shape:[point(k),point(k+1)],surface:p.surface,grade:0},450);
   }
  }
 }
 const access=highwayCorridors(t,doc.features);
 access.grounds=[...access.grounds,...urbanParkingCorridors(t,doc.features)].slice(0,8);
 // UI hints and signs are gameplay guidance; they are not regulatory paint,
 // physical barriers, a toll transaction, or official turn instructions.
 for(const gate of access.tolls)add(fixtures,gate,620);
 for(const area of access.grounds){
  for(const [kind,routes] of [['guide-entry',area.enters],['guide-return',area.returns]]){
   // Preserve actual direction, and deduplicate shared service aisles
   // between alternatives. A tile publishes only its clipped ground runs.
   const emitted=new Set();
   for(const [alt,route] of routes.entries())for(let i=0;i<route.geometry.length&&i<84;i++){
    const [a,b]=route.geometry[i],seg=clip(a,b,bounds);
    if(route.segments[i].grade!==0||!seg||dist(...seg,lat)<1.0)continue;
    const key=JSON.stringify(seg);if(emitted.has(key))continue;emitted.add(key);
    add(fixtures,{id:area.id+':'+kind+':'+alt+':'+i,kind,shape:seg,grade:0},620);
   }
  }
 }
 const local=trafficJurisdiction([(bounds[0]+bounds[2])*.5,lat]);
 const country=doc.country??doc.profile?.country??local?.code??'';
 const ambient=sceneInfrastructure(bounds,doc.features,access,marks,{code:country,side:local?.side},
    Array.isArray(doc.streetContext)?doc.streetContext.slice(0,28000):[]);
 const classOrder=r=>r.kind==='guide-board'||r.kind==='level-crossing'?0:r.kind==='mono'?1:r.kind==='tram-flush'?2:3;
 ambient.fixtures.sort((a,b)=>classOrder(a)-classOrder(b));
 const rail=ambient.fixtures.filter(f=>['railway','tram-flush','mono'].includes(f.kind));
 // Keep approaches for admitted crossings before filling area-wide quotas.
 // Round-robin by road/track way and spatial cell avoids spending the entire
 // budget on the first dense station. Reserve seams of the same global path.
 const crossings=ambient.fixtures.filter(f=>f.kind==='level-crossing');
 const atCross=new Map();
 for(const f of rail)for(const id of f.nearbyCrossings??[]){if(!atCross.has(id))atCross.set(id,[]);atCross.get(id).push(f);}
 const graph=ambient.railLinks.map(item=>[item.id,item.grade,item.a,item.b,item.seam?1:0]);
 joinTrackEnds(rail);
 const completeCrossings=crossings.filter(c=>{const k=c.id.split(':')[1].slice(1);
   const near=atCross.get(k)??[];
   return near.some(f=>f.crossing)&&near.filter(f=>!f.crossing).length>=2;
 });
 // Do not let dense curb data suppress all transit or guide boards.
 const normal=fixtures.filter(f=>!['curb','guardrail','tactile','threshold'].includes(f.kind));
 const edge=fixtures.filter(f=>['curb','guardrail','tactile','threshold'].includes(f.kind));
 const streetObjects=[...normal,...completeCrossings];
 attachApproaches(streetObjects,doc.features,doc.country??doc.profile?.country);
 const additions=highStreet([...doc.features,...(Array.isArray(doc.streetPlaces)?doc.streetPlaces:[])],bounds,country,streetObjects,[...marks,...ambient.marks]);
 // The clipped lane group owns its approach. Retain the native divider
 // and the legacy single-pocket fallback only if there is no complete group.
 const painted=new Set(additions.filter(r=>r.use==='paint:turn').map(r=>r.sourceWay+':'+r.approach));
 ambient.marks=ambient.marks.filter(m=>{
  if(m.kind!=='white-turn-approach')return true;
  const src=/^osm:w(\d+):turn:(-?1):/.exec(m.id);
  return !src||!painted.has(src[1]+':'+src[2]);
 });
 const waySigns=placeJapanSigns([...doc.features,...(Array.isArray(doc.streetPlaces)?doc.streetPlaces:[])],bounds,country,[...streetObjects,...additions,...ambient.fixtures]);
 return {...constants,trafficCountry:country,trafficSide:local?.side??'',fixtures:[...streetObjects,...additions,...waySigns,...ambient.fixtures.filter(f=>f.kind==='guide-board'),
  ...rail,...mappedDams(doc,bounds,clip,round),...parkingPaint([...doc.features,...(doc.streetContext??[])],bounds),...edge,...ambient.fixtures.filter(f=>f.kind==='street-context')],
  railNetwork:{version:1,coordinateOrder:'lon,lat',edges:graph},
  marks:[...marks,...ambient.marks],access};
}
async function readBounded(file,cap){
 const m=await lstat(file);if(!m.isFile()||m.isSymbolicLink()||m.size<1||m.size>cap)throw Error('road data size');
 const b=await readFile(file);if(b.length!==m.size)throw Error('road data changed');return b;
}
async function fetchRelease(url){
 const allowed=new Set(['github.com','release-assets.githubusercontent.com','objects.githubusercontent.com']);
 const sig=AbortSignal.timeout(22000);
 for(let i=0;i<4;i++){
  const u=new URL(url);
  if(u.protocol!=='https:'||!allowed.has(u.hostname)||u.username||u.password||u.port)throw Error('road tool host');
  const r=await fetch(u,{redirect:'manual',signal:sig,headers:{'User-Agent':'NightRelay road tool bootstrap'}});
  if([301,302,303,307,308].includes(r.status)){
   url=new URL(r.headers.get('location')??'',u).href;await r.body?.cancel();continue;
  }
  if(!r.ok||!r.body)throw Error('road tool HTTP '+r.status);
  let n=0;const pieces=[];
  for await(const b of r.body){n+=b.byteLength;if(n>2_500_000)throw Error('road tool archive limit');pieces.push(b);}
  return Buffer.concat(pieces);
 }
 throw Error('road tool redirects');
}
function archiveFile(bytes,want){
 const e=bytes.length-22;
 if(e<22||bytes.readUInt32LE(e)!==0x06054b50||bytes.readUInt16LE(e+20)!==0)throw Error('road tool ZIP footer');
 const n=bytes.readUInt16LE(e+10);let p=bytes.readUInt32LE(e+16);
 if(n<1||n>10)throw Error('road tool ZIP entries');
 for(let i=0;i<n;i++){
  if(p+46>e||bytes.readUInt32LE(p)!==0x02014b50)throw Error('road tool ZIP entry');
  const flags=bytes.readUInt16LE(p+8),method=bytes.readUInt16LE(p+10);
  const cs=bytes.readUInt32LE(p+20),sz=bytes.readUInt32LE(p+24);
  const nl=bytes.readUInt16LE(p+28),xl=bytes.readUInt16LE(p+30),cl=bytes.readUInt16LE(p+32),off=bytes.readUInt32LE(p+42);
  if(p+46+nl+xl+cl>e)throw Error('road tool ZIP name');
  if(bytes.subarray(p+46,p+46+nl).toString('utf8')===want){
   if((flags&~0x808)!==0||!sz||sz>3_200_000||off+30>p||bytes.readUInt32LE(off)!==0x04034b50)throw Error('road tool ZIP payload');
   const base=off+30+bytes.readUInt16LE(off+26)+bytes.readUInt16LE(off+28);
   if(base+cs>p)throw Error('road tool ZIP layout');
   const block=bytes.subarray(base,base+cs);
   const out=method===8?inflateRawSync(block,{maxOutputLength:sz}):method===0?block:null;
   if(out?.length!==sz)throw Error('road tool ZIP length');
   return out;
  }
  p+=46+nl+xl+cl;
 }
 throw Error('road tool executable absent');
}
async function prepare(dir){
 const spec=TOOL[process.platform+'-'+process.arch];if(!spec)throw Error('road tool unsupported platform');
 const [suffix,exe,expected]=spec,root=resolve(store(dir),'tool-2.5.4'),archive=resolve(root,'original.zip'),target=resolve(root,exe);
 await mkdir(root,{recursive:true});let b;
 try{b=await readBounded(archive,2_500_000);if(sha(b)!==expected)b=null;}catch{}
 if(!b){b=await fetchRelease(RELEASE+'gol-2.5.4-'+suffix+'.zip');if(sha(b)!==expected)throw Error('road tool archive SHA-256');await atomic(archive,b);}
 const bin=archiveFile(b,exe);
 let match=false;try{match=sha(await readBounded(target,3_200_000))===sha(bin);}catch{}
 if(!match){await atomic(target,bin);if(process.platform!=='win32')await chmod(target,0o700);}
 return target;
}
// A loopback, one-resource bridge lets the pinned CLI use the existing
// Node HTTPS transport. It cannot target arbitrary addresses or request the
// complete planet. In-flight GOB ranges must share the same provider ETag.
async function gobBridge(){
 let uri=GOB;
 const abort=new AbortController(),signal=AbortSignal.any([abort.signal,AbortSignal.timeout(52000)]);
 const withRange=async (a,b,tag)=>{
  const r=await fetch(uri+'?range='+a+'-'+b,{redirect:'error',signal,headers:{
    'User-Agent':'NightRelay road fixtures (bounded static ranges)',Range:'bytes='+a+'-'+b}});
  const cc=new RegExp('^bytes ([0-9]+)-([0-9]+)/([0-9]+)$').exec(r.headers.get('content-range')??'');
  const got=r.headers.get('etag');
  if(r.status!==206||!cc||Number(cc[1])!==a||Number(cc[2])!==b||tag&&got!==tag||
    !got||!/^"[-.a-zA-Z0-9:_]{1,100}"$/.test(got)||!r.body){
    await r.body?.cancel();throw Error('GOB range freshness or length');
  }
  let n=0;const chunks=[];
  for await(const x of r.body){n+=x.byteLength;if(n>b-a+1)throw Error('GOB response budget');chunks.push(x);}
  if(n!==b-a+1)throw Error('short GOB range');
  return {total:Number(cc[3]),tag:got,data:Buffer.concat(chunks)};
 };
 const control=await withRange(0,63);
 if(control.total<2048||control.total>120*1024**3)throw Error('invalid GOB length');
 let requests=0,bytes=64;
 const server=createServer(async (req,res)=>{
  try{
   if(req.url!=='/road.gob'||!['GET','HEAD'].includes(req.method)||++requests>110)throw Error('road downloader request');
   const hdr={'Content-Type':'application/octet-stream','Accept-Ranges':'bytes','ETag':control.tag};
   if(req.method==='HEAD'){res.writeHead(200,{...hdr,'Content-Length':control.total});res.end();return;}
   if(process.env.NIGHTRELAY_STREET_DEBUG==='1')console.error('GOB local',req.method,req.headers.range??'probe');
   if(!req.headers.range){
    // GeoDesk starts by checking the length using an ordinary GET. Supply
    // HTTP metadata only; the unbounded request never goes upstream.
    const p=await withRange(0,16383,control.tag);
    res.writeHead(200,{...hdr,'Content-Length':p.data.length});
    res.end(p.data);return;
   }
   const m=/^bytes=([0-9]*)-([0-9]*)$/.exec(req.headers.range??'');
   if(!m||!m[1]&&!m[2])throw Error('whole-archive transfer denied');
   const a=m[1]?Number(m[1]):control.total-Number(m[2]);
   const b=(m[1]&&m[2])?Number(m[2]):control.total-1;
   if(![a,b].every(Number.isSafeInteger)||a<0||b<a||b>=control.total||b-a+1>12*1024*1024||
        (bytes+=b-a+1)>40*1024*1024)throw Error('road downloader range limit');
   const out=await withRange(a,b,control.tag);
   if(out.total!==control.total)throw Error('GOB changed during download');
   res.writeHead(206,{...hdr,'Content-Length':out.data.length,'Content-Range':'bytes '+a+'-'+b+'/'+control.total});res.end(out.data);
  }catch(e){
   if(process.env.NIGHTRELAY_STREET_DEBUG==='1')console.error('Road range skipped:',String(e.message).slice(0,100));
   if(!res.headersSent)res.writeHead(502);
   res.end();
  }
 });
 await new Promise((yes,no)=>{server.once('error',no);server.listen(0,'127.0.0.1',yes);});
 return {url:'http://127.0.0.1:'+server.address().port+'/road.gob',close(){abort.abort();server.closeAllConnections();server.close();}};
}
// Retain observed controls and their connecting roads ahead of cosmetic
// detail, with round-robin coverage of the whole tile. The existing cap on
// document size still applies to local user input and downstream consumers.
function boundedDistrict(features,bounds){
 if(features.length<=14000)return features;
 const [w,s,e,n]=bounds,groups=Array.from({length:7},()=>new Map());
 for(const row of features){
  const p=row.properties??{},g=row.geometry,coords=g?.coordinates;
  const sample=g?.type==='Point'?coords:g?.type==='LineString'?coords?.[0]:coords?.[0]?.[0];
  const validPoint=pt(sample);
  const cell=validPoint?Math.max(-2,Math.min(9,Math.floor(8*(sample[0]-w)/(e-w))))+
                         16*Math.max(-2,Math.min(9,Math.floor(8*(sample[1]-s)/(n-s)))):0;
  const control=p.traffic_sign||p['traffic_sign:forward']||p['traffic_sign:backward']||
   p.road_marking||p.hazard||p.crossing||p.footway==='crossing'||p.cycleway==='crossing'||
   p.traffic_calming||p.type==='restriction'||p['bus:lanes']||p['bus:lanes:forward']||p['bus:lanes:backward']||p['turn:lanes']||p['turn:lanes:forward']||p['turn:lanes:backward']||
   /^(stop|give_way|traffic_signals|traffic_sign|crossing|motorway_junction)$/.test(p.highway);
  const major=/^(motorway|trunk|primary|secondary|tertiary)(_link)?$/.test(p.highway);
  const transit=p.railway||p.public_transport||p.highway==='bus_stop'||p.barrier==='toll_booth';
  const regulation=p.maxspeed||p.maxheight||p.maxwidth||p.maxweight||p.destination||p.ref;
  const tier=p.railway?0:control?0:major||transit?1:regulation?2:
   /^(unclassified|residential|living_street|road)$/.test(p.highway)?3:
   p.highway&&p.highway!=='service'?4:p.highway==='service'?5:6;
  const group=groups[tier];
  if(!group.has(cell))group.set(cell,[]);
  group.get(cell).push(row);
 }
 const result=[];
 for(const group of groups){
  const queues=[...group.entries()].sort((a,b)=>a[0]-b[0]).map(([,items])=>items);
  for(let i=0;queues.length;i++)for(let k=queues.length-1;k>=0;--k){
   const lane=queues[k];if(i>=lane.length){queues.splice(k,1);continue;}
   result.push(lane[i]);if(result.length===14000)return result;
  }
 }
 return result;
}
async function fetchGOBScope(dir,t,halo){
 const exe=await prepare(dir),temp=await mkdtemp(resolve(store(dir),'.road-work-')),gol=resolve(temp,'tile.gol');
  const b=bbox(t);
 const box=[Math.max(-180,b[0]-halo),Math.max(-85,b[1]-halo),Math.min(180,b[2]+halo),Math.min(85,b[3]+halo)].join(',');
 let bridge;
 try{
  const usesProxy=Boolean(process.env.HTTPS_PROXY||process.env.https_proxy);
  if(usesProxy)bridge=await gobBridge();
  await new Promise((yes,no)=>{
   const cp=spawn(exe,['load',gol,bridge?.url??GOB,'--bbox',box,'-C','1','--waynode-ids'],{stdio:process.env.NIGHTRELAY_STREET_DEBUG==='1'?'inherit':'ignore',windowsHide:true});
   const deadline=setTimeout(()=>{cp.kill();},42000);
   const budget=setInterval(async()=>{try{if((await lstat(gol)).size>MAXGOL)cp.kill();}catch{}},180);
   cp.once('error',e=>{clearTimeout(deadline);clearInterval(budget);no(e);});
   cp.once('close',code=>{clearTimeout(deadline);clearInterval(budget);code===0?yes():no(Error('road tiles unavailable or exceeded budget'));});
  });
  const st=await lstat(gol);if(st.size>MAXGOL||!st.isFile())throw Error('road tile size');
  const queryRoads=async (area,allowGeo)=>{
   // Preserve way/node IDs and restrictions for the manoeuvre planner.
   // The cap is per query, including when a dense tile is subdivided.
   try{
    const {stdout:xml}=await run(exe,['query',gol,fixturesSpec+', r[type=restriction]','--bbox',area.join(','),'-f','xml','--complete-relations','restriction'],
       {timeout:8000,maxBuffer:6*1024*1024,windowsHide:true});
    const doc=decodeRoadXML(xml);
    if(doc.features.length||!allowGeo)return doc;
   }catch(e){
    if(!allowGeo||/maxBuffer|feature budget|bounded OSM/i.test(String(e.message)))throw e;
   }
   const {stdout}=await run(exe,['query',gol,fixturesSpec,'--bbox',area.join(','),'-f','geojson'],{timeout:7000,maxBuffer:MAXRAW,windowsHide:true});
   const parsed=JSON.parse(stdout);
   if(!Array.isArray(parsed.features)||parsed.features.length>14000)throw Error('road feature budget');
   return parsed;
  };
  const extent=box.split(',').map(Number);
  let roads;
  try{roads=await queryRoads(extent,true);}
  catch(e){
   if(!/maxBuffer|feature budget|bounded OSM/i.test(String(e.message)))throw e;
   const seen=new Map();
   let queries=0;
   const collect=async (area,level)=>{
    const [w,s,east,n]=area;
    const x=(w+east)*.5,y=(s+n)*.5;
    for(const part of [[w,s,x,y],[x,s,east,y],[w,y,x,n],[x,y,east,n]]){
     if(++queries>20)throw Error('road tile size');
     let section;
     try{section=await queryRoads(part,true);}
     catch(err){
      if(level===0&&/maxBuffer|feature budget|bounded OSM/i.test(String(err.message))){
       await collect(part,level+1);continue;
      }
      throw err;
     }
     for(const f of section.features){
      if(!f||(!f.geometry&&f.properties?.type!=='restriction'))continue;
      const k=String(f.id??(f.geometry?.type+'/'+f.properties?.id));
      if(!f.id&&!f.properties?.id)continue;
      if(!seen.has(k)||(!seen.get(k).nodeIds&&f.nodeIds))seen.set(k,f);
      if(seen.size>56000)throw Error('road tile size');
     }
    }
   };
   await collect(extent,0);
   roads={type:'FeatureCollection',features:boundedDistrict([...seen.values()],b)};
  }
  // A dense parcel layer must not prevent the base road network and
  // transit nodes being refreshed. Only this optional layer is split.
  try{
   const queryContext=async bounds=>{
    const {stdout}=await run(exe,['query',gol,contextSpec,'--bbox',bounds.join(','),'-f','geojson'],
        {timeout:8500,maxBuffer:4*1024*1024,windowsHide:true});
    const values=JSON.parse(stdout).features;
    if(!Array.isArray(values))throw Error('street context');
    return values;
   };
   const [w,s,e,n]=box.split(',').map(Number);
   try{roads.streetContext=await queryContext([w,s,e,n]);}
   catch{
    const x=(w+e)*.5,y=(s+n)*.5,all=new Map();
    for(const b of [[w,s,x,y],[x,s,e,y],[w,y,x,n],[x,y,e,n]]){
     for(const f of await queryContext(b))if(f?.geometry)all.set(f.id??JSON.stringify(f.geometry),f);
    }
    roads.streetContext=[...all.values()];
   }
  }catch(e){if(process.env.NIGHTRELAY_STREET_DEBUG==='1')console.warn('Street boundaries deferred',String(e.message).slice(0,100));}
  try{
   const spec='n[amenity=telephone,post_box,vending_machine], n[amenity=restaurant,cafe,fast_food,food_court,pharmacy,ice_cream], a[amenity=restaurant,cafe,fast_food,pharmacy], n[shop], a[shop]';
   const {stdout}=await run(exe,['query',gol,spec,'--bbox',box,'-f','geojson'],{timeout:9000,maxBuffer:6*1024*1024,windowsHide:true});
   const items=JSON.parse(stdout).features;
   if(Array.isArray(items))roads.streetPlaces=items.slice(0,22000);
  }catch(e){if(process.env.NIGHTRELAY_STREET_DEBUG==='1')console.warn('Street places deferred',String(e.message).slice(0,90));}
  try{
   const selector='n[natural=tree,waterfall], n[waterway=waterfall], w[waterway=waterfall], w[natural=tree_row,cliff,waterfall], a[natural=wood,water,grassland,scrub,heath,shrubbery,beach,sand,shingle,scree,fell,bare_rock,glacier,snowfield], a[landuse=forest,farmland,paddy,meadow,grass,greenhouse_horticulture,orchard,vineyard,farmyard,allotments,plant_nursery,pasture,ranch,farm], a[landcover=grass,snow,sand], a[building], a[amenity=parking], a[waterway=riverbank], a[landuse=reservoir], a[water=reservoir], w[highway]';
   const read=async bounds=>{
    const {stdout}=await run(exe,['query',gol,selector,'--bbox',bounds.join(','),'-f','geojson'],
       {timeout:10000,maxBuffer:4*1024*1024,windowsHide:true});
    const features=JSON.parse(stdout).features;if(!Array.isArray(features))throw Error('Invalid landscape features');
    return features;
   };
   const [w,s,e,n]=box.split(',').map(Number);
   try{roads.landscapeFeatures=await read([w,s,e,n]);}
   catch{
    const x=(w+e)*.5,y=(s+n)*.5;
    const chunks=[[w,s,x,y],[x,s,e,y],[w,y,x,n],[x,y,e,n]];
    roads.landscapeFeatures=(await Promise.all(chunks.map(read))).flat();
   }
  }catch(e){if(process.env.NIGHTRELAY_STREET_DEBUG==='1')console.warn('Landscape scope not published:',String(e.message).slice(0,120));}
  // Do not withhold roads when a dense vegetation query fails.
  return roads;
 }finally{bridge?.close();await rm(temp,{recursive:true,force:true}).catch(()=>{});}
}
async function fetchGOB(dir,t){
 try{return await fetchGOBScope(dir,t,.0055);}
 catch(e){
  if(!String(e.message).match(/road tile size|road tiles unavailable or exceeded budget|stdout maxBuffer|feature budget|bounded OSM/i))throw e;
  return fetchGOBScope(dir,t,0);
 }
}
async function cached(dir,t,now){
 const target=region(dir,t);
 try{
  const b=await readBounded(target,MAXOUT),digest=(await readBounded(target+'.sha256',160)).toString().trim();
  const v=JSON.parse(b),age=now()-(await lstat(target)).mtimeMs;
  if(sha(b)!==digest||![ROAD_CREDIT,SNAPSHOT_CREDIT].includes(v.source)||v.schema!==1||v.tile?.z!==14||v.tile.x!==t.x||v.tile.y!==t.y||
    !Array.isArray(v.fixtures)||!Array.isArray(v.marks)||age< -10000||age>120*DAY)return null;
  return {state:'ready',cached:true,openRevision:v.openRevision,stale:age>21*DAY||v.normalizer!==48,reprocess:v.normalizer!==48&&age<=21*DAY,fixtures:v.spatial?.fixtures??v.fixtures.length,marks:v.spatial?.marks??v.marks.length};
 }catch{return null;}
}
async function recentBackoff(dir,t,now){
 try{const x=JSON.parse(await readBounded(resolve(store(dir),key(t)+'.retry.json'),512));return x.until>now()&&x.until<now()+DAY&&x.scope===key(t);}
 catch{return false;}
}
async function trim(dir,keep){
 const name=store(dir),hits=[];
 for(const k of (await readdir(name)).filter(a=>/^14-\d{1,5}-\d{1,5}\.json$/.test(a))){
  const p=resolve(name,k),s=await lstat(p).catch(()=>null);
  if(p!==keep&&s?.isFile()&&!s.isSymbolicLink())hits.push({p,t:s.mtimeMs,s:s.size});
 }
 let size=0;for(const [i,h] of hits.sort((a,b)=>b.t-a.t).entries())if(i>=116||(size+=h.s)>28*1024*1024){
  await unlink(h.p).catch(()=>{});await unlink(h.p+'.sha256').catch(()=>{});
 }
}
// Spatial index pages are content addressed. Each fixed page budget splits
// a cell into as many independent chunks as it needs; no prefix is discarded.
export function spatialPages(snapshot){
 const cells=new Map(),graph=new Map((snapshot.railNetwork?.edges??[]).map(r=>[r[0],r]));
 function group(items,kind){
  for(const row of items){
   const coords=row.shape;
   const x=Math.max(-180,Math.min(179.99999999,coords[0][0])),y=Math.max(-85.05,Math.min(85.05,coords[0][1]));
   const cell=tileAt(y,x,17),key=cell.x+':'+cell.y+':'+kind;
   if(!cells.has(key))cells.set(key,{kind,items:[]});
   cells.get(key).items.push(row);
  }
 }
 group(snapshot.fixtures,'fixtures');group(snapshot.marks,'marks');
 const pages=[];
 for(const cell of cells.values())for(let i=0;i<cell.items.length;){
  const batch=[];let bytesUsed=0;
  while(i<cell.items.length&&batch.length<384){
   const item=cell.items[i],cost=Buffer.byteLength(JSON.stringify(item))+130;
   if(batch.length&&bytesUsed+cost>410000)break;
   batch.push(item);bytesUsed+=cost;i++;
  }
  const bounds=[Infinity,Infinity,-Infinity,-Infinity];
  for(const row of batch)for(const p of row.shape){
    bounds[0]=Math.min(bounds[0],p[0]);bounds[1]=Math.min(bounds[1],p[1]);bounds[2]=Math.max(bounds[2],p[0]);bounds[3]=Math.max(bounds[3],p[1]);
  }
  const edges=cell.kind==='fixtures'?batch.map(row=>graph.get(row.id)).filter(Boolean):[];
  const data={schema:1,tile:snapshot.tile,kind:cell.kind,rows:batch,...(edges.length?{railNetwork:{version:1,coordinateOrder:'lon,lat',edges}}:{})};
  const bytes=Buffer.from(JSON.stringify(data));
  pages.push({kind:cell.kind,bounds,bytes,hash:sha(bytes),rows:batch.length,track:cell.kind==='fixtures'&&batch.some(r=>r.kind==='railway'||r.kind==='tram-flush'||(r.kind==='guide-board'&&['transit:rail','transit:metro','transit:entrance','transit:tram','transit:lrt'].includes(r.use)))});
 }
 return pages;
}
async function publishSpatialPages(target,snapshot){
 const pages=spatialPages(snapshot);
 await mkdir(target+'.pages',{recursive:true});
 for(const p of pages){
   const dest=resolve(target+'.pages',p.hash+'.json');
   try{if(sha(await readBounded(dest,MAXOUT))===p.hash)continue;}catch{}
   await atomic(dest,p.bytes);
 }
 // Legacy preview is kept only when it contains the whole tile. Native
 // readers select the full page directory instead when it is present.
 const small=snapshot.fixtures.length<=340&&snapshot.marks.length<=300&&Buffer.byteLength(JSON.stringify(snapshot))<320000;
 return {...snapshot,fixtures:small?snapshot.fixtures:[],marks:small?snapshot.marks:[],
  railNetwork:{version:1,coordinateOrder:'lon,lat',edgeCount:snapshot.railNetwork.edges.length},
  spatial:{version:1,fixtures:snapshot.fixtures.length,marks:snapshot.marks.length,railIndex:2,railPages:pages.filter(p=>p.track).map(p=>p.hash),pages:pages.map(p=>[p.kind,p.bounds,p.hash,p.rows])}};
}
async function currentLandscape(dir,t){
 const path=resolve(dir,'mapped-landscape-v2',key(t)+'.json');
 try { const b=await readBounded(path,2300000);
  const header=JSON.parse(b);return header.landCoverRevision===4&&header.landform?.v===1&&sha(b)===(await readFile(path+'.sha256','utf8')).trim(); }
 catch {return false;}
}
// Keep a compact copy of the original survey. Updating an independent
// relief, road or land-cover layer must not require redownloading OSM.
const compressSurvey=promisify(gzip),decompressSurvey=promisify(gunzip);
const originalSurvey=(dir,t)=>resolve(dir,'open-earth-v1','streets',key(t)+'.geojson.gz');
async function saveStreetInput(dir,t,doc){
 if(!doc||!Array.isArray(doc.features)||doc.features.length>14000)return;
 const b=Buffer.from(JSON.stringify(doc));if(b.length>24000000)return;
 const compressed=await compressSurvey(b,{level:3});if(compressed.length>6400000)return;
 await mkdir(resolve(dir,'open-earth-v1','streets'),{recursive:true});
 await atomic(originalSurvey(dir,t),compressed);
}
async function streetInput(dir,t){
 try{
  const data=await readBounded(originalSurvey(dir,t),6400000);
  const doc=JSON.parse(await decompressSurvey(data,{maxOutputLength:24000000}));
  if(Array.isArray(doc.features)&&doc.features.length<=14000)return doc;
 }catch{}
 return null;
}
async function keepPublished(dir,t,snapshot,keepAll){
 const target=region(dir,t),b=await readBounded(target,MAXOUT);
 if(sha(b)!==(await readBounded(target+'.sha256',160)).toString().trim())return;
 const old=JSON.parse(b);
 if(!keepAll&&!old.agencyPaint)return;
 const ids=new Set([...snapshot.fixtures,...snapshot.marks].map(f=>f.id));
 const currentTracks=new Set(snapshot.fixtures.filter(r=>r.railKind).map(r=>JSON.stringify(r.shape)));
 const edges=new Set(snapshot.railNetwork.edges.map(e=>e[0]));
 const insert=(kind,rows,network)=>{
  for(const row of rows){
   if(row.railKind&&currentTracks.has(JSON.stringify(row.shape)))continue;
   if(ids.has(row.id)||(!keepAll&&!row.providerId)||String(row.id).startsWith('atlas-'))continue;
   ids.add(row.id);snapshot[kind].push(row);
  }
  for(const edge of network?.edges??[])if(keepAll&&!edges.has(edge[0])&&ids.has(edge[0])){
   edges.add(edge[0]);snapshot.railNetwork.edges.push(edge);
  }
 };
 if(old.spatial?.version===1){
  let left=32000000;
  for(const [kind,,digest] of old.spatial.pages){
   if(!['fixtures','marks'].includes(kind)||!keepAll&&kind!=='marks'||!/^[a-f0-9]{64}$/.test(digest))continue;
   const data=await readBounded(resolve(target+'.pages',digest+'.json'),MAXOUT);
   if((left-=data.length)<0)break;
   if(sha(data)!==digest)continue;
   const page=JSON.parse(data);insert(kind,page.rows,page.railNetwork);
  }
 }else{insert('fixtures',old.fixtures,old.railNetwork);insert('marks',old.marks);}
 if(old.agencyPaint)snapshot.agencyPaint=old.agencyPaint;
 if(keepAll&&old.access&&!snapshot.access?.grounds?.length)snapshot.access=old.access;
}
function openContext(t,atlas,base){
 if(!atlas)return base;
 const raw=atlas.features.filter(f=>f.geometry&&f.properties);
 const extra=raw.flatMap((f,i)=>{
  const geom=f.geometry;
  const splits=geom.type==='MultiLineString'?'LineString':geom.type==='MultiPolygon'?'Polygon':null;
  const rows=splits?geom.coordinates.slice(0,300).map(coordinates=>({type:splits,coordinates})): [geom];
  return rows.map((geometry,j)=>{
   const real=f.openSource==='osm'&&/^[nw]\d{1,16}$/.test(f.id??'')&&j===0;
   const id=real?f.id:'atlas-'+f.openSource+'-'+sha(Buffer.from(JSON.stringify([geometry,f.properties]))).slice(0,16);
   return {...f,id,geometry};
  });
 }).slice(0,13000);
 const mapped=base??{features:[],type:'FeatureCollection'};
 const walk=extra.filter(f=>['railway','waterway','highway','bridge','traffic_sign','crossing','barrier','tactile_paving','road_marking'].some(k=>f.properties[k]));
 const leading=walk.filter(f=>f.openTier<3),rest=walk.filter(f=>!(f.openTier<3));
 const seen=new Set(),features=[];
 const priority=(f)=>['rail','light_rail','subway','tram','station','halt','subway_entrance','buffer_stop','narrow_gauge','funicular','monorail'].includes(f.properties?.railway)?0:1;
 for(const f of [...leading,...(mapped.features??[]),...rest].sort((a,b)=>priority(a)-priority(b))){
  const id=fid(f);
  if(id&&seen.has(id))continue;
  if(id)seen.add(id);
  features.push(f);if(features.length===14000)break;
 }
 return {...mapped,features,
   landscapeFeatures:[...extra,...(mapped.landscapeFeatures??[])],openRevision:atlas.revision};
}
export async function streetFixtures(dir,t,{now=Date.now,readSource=fetchGOB,readAgency=loadAgencyRoadPaint,withLocal=true,offline=process.env.NIGHTRELAY_OFFLINE==='1'}={}){
 if(!valid(t))return {state:'outside coverage'};
 const old=await cached(dir,t,now);
 const landscaped=await currentLandscape(dir,t);
 const atlas=await readOpen(dir,t),changed=atlas?.revision!==old?.openRevision&&!!atlas?.features.length;
 if(old&&!old.stale&&landscaped&&!changed)return old;
 if(!changed&&await recentBackoff(dir,t,now))return old??{state:'deferred'};
 try{
  await mkdir(store(dir),{recursive:true});
  let source;
  if(withLocal)try{source=JSON.parse(await readBounded(resolve(dir,'road-fixture-inputs-v1',key(t)+'.geojson'),MAXRAW));}catch{}
  let raw=source;
  if(!raw&&(offline||old?.reprocess||changed&&old&&!old.stale))raw=await streetInput(dir,t);
  if(!raw&&!offline)try{
   raw=await readSource(dir,t);
   if(readSource===fetchGOB)await saveStreetInput(dir,t,raw).catch(()=>{});
  }catch(e){raw=await streetInput(dir,t);if(!raw&&!atlas?.features.length)throw e;}
  if(!raw&&!atlas?.features.length)return old??{state:'not cached offline'};
  const mapped=openContext(t,atlas,raw);
  const snapshot=normalizeRoadFixtures(t,mapped);
  if(atlas){snapshot.openRevision=atlas.revision;snapshot.openCredits=atlas.credits;}
  if(!offline){
   try{
    const box=bbox(t),agency=await readAgency(box);
    const marks=assembleAgencyRoadPaint(box,agency,mapped.features,snapshot.marks);
    if(marks.length){snapshot.marks.push(...marks);snapshot.agencyPaint={credit:agencyCredit,fragments:marks.length,sources:[...new Map(marks.map(m=>[m.providerId,{id:m.providerId,name:m.providerLabel,source:m.sourceUrl,license:m.licenseUrl}])).values()]};}
   }catch{}
  }
  if(old&&(!raw||offline&&!snapshot.agencyPaint))await keepPublished(dir,t,snapshot,!raw);
  if(source||Array.isArray(mapped.landscapeFeatures)){
   const byId=new Map();
   for(const f of [...mapped.features,...(mapped.landscapeFeatures??[])]){
    if(f&&f.geometry)byId.set(f.id??JSON.stringify(f),f);
   }
   await publishLandscape(dir,t,{features:[...byId.values()]}).catch(e=>{if(process.env.NIGHTRELAY_STREET_DEBUG==='1')console.warn('Landscape write/normalize failed:',String(e.message).slice(0,180));});
  }
  if(!source)snapshot.source=SNAPSHOT_CREDIT;
  const decks=await publishDeckMap(dir,t,mapped.features).catch(()=>'');
  if(decks)snapshot.decks=decks;
  const target=region(dir,t), published=await publishSpatialPages(target,snapshot),b=Buffer.from(JSON.stringify(published));
  if(b.length>MAXOUT)throw Error('road spatial page directory too large');
  await atomic(target,b);await atomic(target+'.sha256',sha(b));
  await unlink(resolve(store(dir),key(t)+'.retry.json')).catch(()=>{});
  await trim(dir,target).catch(()=>{});
  return {state:'ready',cached:false,fixtures:snapshot.fixtures.length,marks:snapshot.marks.length};
 }catch(e){
  if(!offline)await atomic(resolve(store(dir),key(t)+'.retry.json'),JSON.stringify({scope:key(t),until:now()+3*3600e3})).catch(()=>{});
  return old??{state:'source unavailable',reason:String(e.message).slice(0,95)};
 }
}
export async function activeRoadFixtures(dir,t,{launch,now=Date.now}={}){
 if(!valid(t)||process.env.NIGHTRELAY_STREET_FIXTURES==='0')return null;
 const old=await cached(dir,t,now);
 const landscaped=await currentLandscape(dir,t);
 const cache=resolve(dir,'open-earth-v1','tiles',key(t),'atlas.json');
 const atlasTime=(await lstat(cache).catch(()=>null))?.mtimeMs??0;
 const changed=atlasTime>((await lstat(region(dir,t)).catch(()=>null))?.mtimeMs??0);
 if(!changed&&(old&&!old.stale&&landscaped||await recentBackoff(dir,t,now)))return old;
 if(!changed&&process.env.NIGHTRELAY_OFFLINE==='1'&&!await lstat(resolve(dir,'road-fixture-inputs-v1',key(t)+'.geojson')).catch(()=>null))return old;
 if(!changed&&!TOOL[process.platform+'-'+process.arch]&&!await lstat(resolve(dir,'road-fixture-inputs-v1',key(t)+'.geojson')).catch(()=>null))return old;
 await mkdir(store(dir),{recursive:true});
 const lease=resolve(store(dir),'worker.lock');
 const active=await lstat(lease).catch(()=>null);
 if(active&&now()-active.mtimeMs<95000)return old;
 if(active?.isFile()&&!active.isSymbolicLink())await unlink(lease).catch(()=>{});
 (launch??(()=>{const c=spawn(process.execPath,[tool,'--tile',dir,String(t.x),String(t.y)],{detached:true,windowsHide:true,stdio:'ignore'});c.on('error',()=>{});c.unref();}))();
 return old;
}
if(process.argv[1]&&resolve(process.argv[1])===tool){
 let dir,t;
 if(process.argv[2]==='--tile'){
  dir=resolve(process.argv[3]);t={z:14,x:Number(process.argv[4]),y:Number(process.argv[5])};
 }else{
  dir=resolve(process.env.NIGHTRELAY_WORLD_DIR??'world');
  t=tileAt(Number(process.argv[2]),Number(process.argv[3]));
 }
 if(!valid(t)||process.env.NIGHTRELAY_STREET_FIXTURES==='0')throw Error('invalid street request');
 const r=store(dir);await mkdir(r,{recursive:true});let lock;
 try{lock=await open(resolve(r,'worker.lock'),'wx');}catch(e){if(e.code==='EEXIST')process.exit(0);throw e;}
 try{console.log(JSON.stringify(await streetFixtures(dir,t)));}
 finally{await lock.close();await unlink(resolve(r,'worker.lock')).catch(()=>{});}
}



