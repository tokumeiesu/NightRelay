// Road furniture, lane-layout conventions and rail geometry all share a
// coordinate-scoped fixture receipt. Geometry is not a claim of a survey.
import {directionalLaneEvidence,mappedCarriagewayWidth,sectionWidth} from './carriageways.mjs';
import {inferBalancedOpposing} from './lane-policy.mjs';
import {joinedOffsets} from './lane-offset.mjs';
import {bridgedOpposingRoads} from './bridge-opposing.mjs';
import {junctionTurnMarks} from './junction-turn-marks.mjs';
import {stopLinks} from './stop-links.mjs';
import {streetEnclosures} from './lot-boundaries.mjs';
const F=n=>Number.isFinite(n);
const good=p=>Array.isArray(p)&&p.length>=2&&F(p[0])&&F(p[1])&&Math.abs(p[0])<=180&&Math.abs(p[1])<=85.052;
const round=p=>p.slice(0,2).map(x=>Math.round(x*1e8)/1e8);
const clean=t=>!['yes','true'].includes(t.disused)&&!['yes','true'].includes(t.abandoned)&&!t.construction&&t.location!=='underground';
const pointId=r=>/^(?:node[/:]?|n)?(\d{1,16})$/i.exec(String(r.id??''))?.[1];
const wayId=r=>/^(?:way[/:]?|w)?(\d{1,16})$/i.exec(String(r.id??''))?.[1];
const clamp=(a,l,h)=>Math.max(l,Math.min(h,a));
const text=s=>typeof s==='string'?s.replace(/[\u0000-\u001f\u007f\u202a-\u202e\u2066-\u2069]/g,'').split(';').map(x=>x.trim()).filter(Boolean).slice(0,2).join(' / ').slice(0,58):'';
const grade=t=>{
 const b=t.bridge&&t.bridge!=='no',tunnel=t.tunnel&&t.tunnel!=='no';
 if(tunnel)return null;
 const l=t.layer??(b?'1':'0');
 if(!/^[0-5]$/.test(String(l))||b&&Number(l)===0||!b&&Number(l)>0)return null;
 return Number(l);
};
// Rails may change structure while preserving the same alignment. A missing
// layer on a tagged bore is a relative depth, never a reason to drop the way.
function railLayer(t){
 const n=/^-?\d+$/.test(String(t.layer))?clamp(Number(t.layer),-8,8):0;
 if(t.bridge&&t.bridge!=='no'||t.location==='overground'||t.location==='elevated')return Math.max(n,1);
 if((t.tunnel&&t.tunnel!=='no'&&t.tunnel!=='building_passage')||t.location==='underground'||n<0)
  return Math.min(n,-1);
 if(n>0)return n;
 if(t.railway==='subway'&&!t.layer&&!t.location&&!t.tunnel&&!t.bridge&&t.covered!=='no')return -1;
 return 0;
}
function frame(lat){
 const m=[111195*Math.cos(lat*Math.PI/180),111195];
 return {d:(a,b)=>Math.hypot((b[0]-a[0])*m[0],(b[1]-a[1])*m[1]), m,
  bearing:(a,b)=>(Math.atan2((b[0]-a[0])*m[0],(b[1]-a[1])*m[1])*180/Math.PI+360)%360};
}
function lerp(a,b,u){return a.map((x,i)=>x+(b[i]-x)*u);}
const parse=(x,l,h)=>{
 const s=/^(\d+(?:\.\d+)?)\s*(?:m)?$/.exec(String(x??'').trim());
 return s&&Number(s[1])>=l&&Number(s[1])<=h?Number(s[1]):0;
};
function nearPoint(p,a,b,m){
 const d=[(b[0]-a[0])*m[0],(b[1]-a[1])*m[1]],v=[(p[0]-a[0])*m[0],(p[1]-a[1])*m[1]],L=d[0]**2+d[1]**2;
 const q=L?clamp((d[0]*v[0]+d[1]*v[1])/L,0,1):0;return Math.hypot(v[0]-d[0]*q,v[1]-d[1]*q);
}
const belongs=(p,b)=>p[0]>=b[0]&&p[0]<b[2]&&p[1]>b[1]&&p[1]<=b[3];
function clip(a,b,e){
 let l=0,h=1;
 for(let i=0;i<2;i++){const d=b[i]-a[i];if(!d){if(a[i]<e[i]||a[i]>e[i+2])return null;continue;}
 const p=(e[i]-a[i])/d,q=(e[i+2]-a[i])/d;l=Math.max(l,Math.min(p,q));h=Math.min(h,Math.max(p,q));}
 if(h-l<1e-7)return null;return [round(lerp(a,b,l)),round(lerp(a,b,h))];
}
function segmentRows(points,B,M,step,emit){
 const S=points.length;

 for(let j=1;j<S;j++){
  const seg=clip(points[j-1],points[j],B);if(!seg)continue;
  const span=M.d(...seg),n=Math.ceil(span/step);
  if(span<.03||n<1)continue;
  for(let k=0;k<n;k++)emit([round(lerp(seg[0],seg[1],k/n)),round(lerp(seg[0],seg[1],(k+1)/n))],j,k);
 }
}
// Standard material colors and dimensions (simulated). Per-country sign
// rules can be extended without creating a new prefab for a location.
const policies={
 JP:{highway:'green',local:'blue',side:'left',whiteDivider:true},
 GB:{highway:'blue',local:'green',side:'left',whiteDivider:true},
 US:{highway:'green',local:'green',side:'right',whiteDivider:true},
 DE:{highway:'blue',local:'yellow',side:'right',whiteDivider:true},
 default:{highway:'green',local:'blue',side:'right',whiteDivider:false}
};
function policy(t,profile){
 const found=policies[t['addr:country']??t['is_in:country_code']??profile?.code];
 return found??{...policies.default,side:profile?.side==='left'?'left':'right',whiteDivider:profile?.side==='left'||profile?.side==='right'};
}
const road=t=>['motorway','motorway_link','trunk','trunk_link','primary','secondary','tertiary','unclassified','residential','service','living_street'].includes(t.highway);
const express=t=>['motorway','motorway_link','trunk','trunk_link'].includes(t.highway);
const activeRails=new Set(['rail','light_rail','tram','monorail','subway','narrow_gauge','funicular']);
const segregated=t=>['yes','separate','designated'].includes(t.segregated)||t.embedded_rails==='no'||t['railway:embedded']==='no'||['grass','grass_paver','ballast','gravel'].includes(t.surface);
const stops=t=>t.amenity==='ferry_terminal'?'ferry':t.aerialway==='station'?'cable':t.railway==='tram_stop'||t.tram==='yes'?'tram':t.subway==='yes'?'metro':t.light_rail==='yes'?'lrt':t.monorail==='yes'?'monorail':t.highway==='bus_stop'||t.bus==='yes'?'bus':t.train==='yes'||['station','halt'].includes(t.railway)?'rail':t.public_transport==='station'?'station':'';
const motorwayRef=t=>text(t).split(' / ').slice(0,2).join(' / ');
const withRef=(name,ref)=>name&&ref&&!name.includes(ref)?text(ref+' '+name):name||ref;

function stationRailGeometry(stop,rails,M){
 if(!['rail','metro'].includes(stop.mode))return null;
 const p=stop.p;let best=null,score=85;
 for(const r of rails){
  if(!(stop.mode==='metro'?['subway','light_rail','rail'].includes(r.t.railway):['rail','narrow_gauge'].includes(r.t.railway))||r.t.access==='private'||r.t.usage==='industrial'||r.t.service)continue;
  for(let i=1;i<r.p.length;i++){
   const a=r.p[i-1],b=r.p[i],vx=(b[0]-a[0])*M.m[0],vy=(b[1]-a[1])*M.m[1],d=vx*vx+vy*vy;
   if(d<4)continue;
   const dx=(p[0]-a[0])*M.m[0],dy=(p[1]-a[1])*M.m[1],u=clamp((dx*vx+dy*vy)/d,0,1),q=lerp(a,b,u);
   const dist=M.d(p,q),weighted=dist+(String(stop.t.layer??'')===String(r.l)?-18:0);
   if(weighted>=score||dist>85)continue;
   score=weighted;best={position:round(q),bearing:M.bearing(a,b),grade:r.l,
     heightM:r.l<0?0:parse(r.t.height,3,34)||(r.l?3.8+1.75*r.l:0),hand:Math.sign(dx*vy-dy*vx)||1};
  }
 }
 return best;
}
export function sceneInfrastructure(box,features,access,existingMarks,profile,streetContext=[]){
 const M=frame((box[1]+box[3])*.5),fixtures=[],marks=[],roads=[],railRows=[],cross=[],stopRows=[],ids=new Set(), railLinks=[];
 function add(a,r){if(!ids.has(r.id)){ids.add(r.id);a.push(r);}}
 for(const r of features){
  const t=r?.properties,g=r?.geometry,coords=g?.coordinates;
  if(!t||!g||!clean(t.railway||t.station||t.subway?{...t,location:''}:t))continue;
  if(g.type==='Point'&&(t.railway==='subway_entrance'||t.station==='subway'||t.subway==='yes'&&stops(t)==='metro'))continue;
  if(g.type==='Point'&&good(coords)&&['level_crossing','tram_level_crossing'].includes(t.railway)&&belongs(coords,box)&&pointId(r)){
   cross.push({i:pointId(r),p:coords,t});continue;
  }
  // Geographical stops are not GTFS arrivals and are not generated from a route name.
  const mode=t.station==='subway'?'metro':stops(t),sid=pointId(r);
  if((mode==='rail'||mode==='metro')&&g.type==='Polygon'&&wayId(r)&&Array.isArray(coords?.[0])&&coords[0].length>=4&&coords[0].every(good)){
   const v=coords[0].slice(0,-1),label=text(t.name??t['name:en']??t.ref);
   if(label&&v.length){const pos=[0,1].map(i=>v.reduce((a,b)=>a+b[i],0)/v.length);if(belongs(pos,box)&&!stopRows.some(x=>x.label===label&&M.d(x.p,pos)<120))stopRows.push({mode,id:'w'+wayId(r),p:pos,label,t,tag:'railway'});}
   continue;
  }
  if(mode&&g.type==='Point'&&sid&&good(coords)&&(grade(t)===0||mode==='rail'||mode==='metro')){
   const label=text(t.name??t['name:en']??t.ref);if(label&&mode==='rail'){for(let i=stopRows.length-1;i>=0;i--)if(stopRows[i].id.startsWith('w')&&stopRows[i].label===label&&M.d(stopRows[i].p,coords)<120)stopRows.splice(i,1);}
   if(label)stopRows.push({mode,id:sid,p:coords,label,t,tag:t.railway?'railway':t.highway?'highway':t.amenity?'amenity':t.aerialway?'aerialway':'public_transport'});
   continue;
  }
  const id=wayId(r),l=activeRails.has(t.railway)?railLayer(t):grade(t);
  if(!id||l===null||g.type!=='LineString'||!Array.isArray(coords)||coords.length<2||!coords.every(good))continue;
  if(road(t)&&grade(t)!=null)roads.push({id,l,p:coords,t,nodeIds:r.nodeIds});
  if(activeRails.has(t.railway))railRows.push({id,l,p:coords,t,nodeIds:r.nodeIds});
 }
 // Per-tile spatial rail candidates; never scan city-wide roads for each rail sample.
 const bufferStops=features.filter(f=>f.geometry?.type==='Point'&&['buffer_stop','derail'].includes(f.properties?.railway)&&good(f.geometry.coordinates)).map(f=>f.geometry.coordinates);
 const roadBins=new Map(), key=(x,y)=>x+':'+y;
 const bin=p=>p.map((x,i)=>Math.floor(x*M.m[i]/64));
 for(const o of roads){
  if(o.l!==0||!['residential','unclassified','primary','secondary','tertiary','service','living_street','trunk'].includes(o.t.highway)||
     o.t.motor_vehicle==='no'||o.t.access==='private'||segregated(o.t))continue;
  const explicit=[o.t.embedded_rails,o.t['embedded_rails:lanes']].some(x=>typeof x==='string'&&x.split('|').some(v=>['tram','light_rail','yes'].includes(v.trim())));
  const width=parse(o.t.width,3,30)||clamp((Number(o.t.lanes)||2)*2.9,4.6,12);
  for(let i=1;i<o.p.length;i++){
   const ab=clip(o.p[i-1],o.p[i],[box[0]-.0004,box[1]-.0004,box[2]+.0004,box[3]+.0004]);if(!ab)continue;
   const [a,b]=ab,span=M.d(a,b);if(span<1)continue;
   const N=Math.ceil(span/36);
   for(let j=0;j<N;j++){
    const u=lerp(a,b,j/N),v=lerp(a,b,(j+1)/N),lo=bin(u.map((x,k)=>Math.min(x,v[k])-18/M.m[k])),hi=bin(u.map((x,k)=>Math.max(x,v[k])+18/M.m[k]));
    const row={id:o.id,a:u,b:v,explicit,width,angle:M.bearing(u,v)};
    for(let x=lo[0];x<=hi[0];x++)for(let y=lo[1];y<=hi[1];y++){
     const k=key(x,y);if(!roadBins.has(k))roadBins.set(k,[]);roadBins.get(k).push(row);
    }
   }
  }
 }
 const verifiedDecks=bridgedOpposingRoads(roads,M);
 for(const r of roads){
  const {id,l,p,t}=r,Q=policy(t,profile),deck=verifiedDecks.has(id);
  const fw=text(t['destination:lang:en:forward']??t['destination:forward']),bw=text(t['destination:lang:en:backward']??t['destination:backward']);
  const one=t.oneway==='-1'?-1:t.oneway==='yes'||t.oneway==='1'||t.oneway==='true'||t.highway==='motorway'&&t.oneway===undefined?1:0;
  const shared=text(t['destination:lang:en']??t.destination),ref=motorwayRef(t['destination:ref']);
  const fwRef=motorwayRef(t['destination:ref:forward']),bwRef=motorwayRef(t['destination:ref:backward']);
  for(const [dir,label] of [[1,withRef(fw||(one===1?shared:''),fwRef||(one===1?ref:''))],[-1,withRef(bw||(one===-1?shared:''),bwRef||(one===-1?ref:''))]]){
   if(!label||one&&one!==dir||t['destination:conditional'])continue;
   const q=dir>0?p:p.slice().reverse();let soFar=0;
   for(let j=1;j<q.length;j++){
    const a=q[j-1],b=q[j],len=M.d(a,b);
    const pos=lerp(a,b,clamp((Math.min(48,Math.max(15,len*.6))-soFar)/Math.max(.1,len),.15,.85));
    if(soFar+len<14){soFar+=len;continue;}
    if(belongs(pos,box)&&len>2){
     add(fixtures,{id:'osm:w'+id+':destination:'+dir,kind:'guide-board',shape:[round(pos)],grade:l,bearing:(M.bearing(a,b)+180)%360,
      color:express(t)&&(profile?.code!=='JP'||t.highway.startsWith('motorway')||t.motorroad==='yes')?Q.highway:Q.local,
      label,highway:express(t)&&(profile?.code!=='JP'||t.highway.startsWith('motorway')||t.motorroad==='yes'),route:dir>0?fwRef||ref:bwRef||ref,
      secondary:text(t[dir>0?'destination:lang:en:forward':'destination:lang:en:backward']??(one?t['destination:lang:en']:'')),
      local:text(t[dir>0?'destination:forward':'destination:backward']??(one?t.destination:'')),side:Q.side,arrow:'ahead',sourceTag:fw||bw||fwRef||bwRef?'destination:direction':'destination',use:'destination'},120);
    }break;
   }
  }
  if(l!==0&&!deck||!Q.whiteDivider||t.lane_markings==='no'||t['lanes:conditional']||t.oneway==='reversible'||t.oneway==='alternating'||t['oneway:conditional']||t['lanes:both_ways']&&Number(t['lanes:both_ways'])>0||t.junction||
    !['motorway','trunk','primary','secondary','tertiary','unclassified','residential'].includes(t.highway))continue;
  if(t['lanes:forward:conditional']||t['lanes:backward:conditional']||t['lanes:both_ways:conditional']||
     t['turn:lanes:conditional']||t['turn:lanes:forward:conditional']||t['turn:lanes:backward:conditional']||t['turn:lanes:both_ways:conditional'])continue;
  const {count:lanes,forward:fCount,backward:rCount,centre}=directionalLaneEvidence(t,one<0?'-1':one?'yes':t.oneway);
  if(lanes<2||lanes>9||centre>0)continue;
  const splitDerived=!one&&fCount>0&&rCount>0&&Number(t.lanes)!==lanes;
  // Ordinary unseparated OSM roads use two-way by default; for trunk
  // and motorways with express-only tags require explicit two-way evidence.
  const defaultTwoWay=t.oneway==null&&!['yes','true','1'].includes(String(t.motorroad))&&['trunk','primary','secondary','tertiary','unclassified','residential'].includes(t.highway);
  const explicitTwoWay=['no','false','0'].includes(String(t.oneway));
  const balanced=inferBalancedOpposing(lanes,fCount,rCount,!one&&
    (explicitTwoWay||defaultTwoWay)&&!['yes','true','1'].includes(String(t.dual_carriageway)),false);
  const forward=one?0:fCount||balanced?.forward||0,reverse=one?0:rCount||balanced?.backward||0;
  if(!one&&(forward<1||reverse<1||forward+reverse!==lanes))continue;
  // Opposing traffic gets a distinct color; mapped paint still takes priority.
  const centerBoundary=Q.side==='left'?reverse:forward;
  const width=sectionWidth({class:t.highway,oneway:!!one,mappedLanes:lanes,mappedWidth:mappedCarriagewayWidth(t)});
  const made=(shape,j,k,i,opposing)=>{
   // A surveyed divider owns just its own stripe, never the whole road.
   const dx=(shape[1][0]-shape[0][0])*M.m[0],dy=(shape[1][1]-shape[0][1])*M.m[1],L=Math.hypot(dx,dy);
   if(L<(opposing ? .035 : 4.99))return;
   const occupied=existingMarks.some(x=>x.kind.includes('lane')&&x.shape.some((v,k)=>{
    if(!k||!good(v)||!good(x.shape[k-1]))return false;
    const u=x.shape[k-1],vx=(v[0]-u[0])*M.m[0],vy=(v[1]-u[1])*M.m[1],vl=Math.hypot(vx,vy);
    if(vl<.4||Math.abs((vx*dx+vy*dy)/(vl*L))<.90)return false;
    return nearPoint(lerp(u,v,.5),shape[0],shape[1],M.m)<.75||nearPoint(lerp(shape[0],shape[1],.5),u,v,M.m)<.75;
   }));
   if(occupied)return;
   add(marks,{id:'osm:w'+id+':lane-layout:'+j+':'+k+':'+i,kind:opposing?(deck?'orange-opposing-deck-layout':'orange-opposing-lane-layout'):'white-lane-layout',shape,...(deck?{grade:l,deckWay:id}:{}),sourceTag:opposing?('lanes=mapped;position=even-model;boundary=opposing'+(deck?';surface=verified-deck':'')):splitDerived?'lanes=mapped;position=even-model;total=direction-counts':'lanes=mapped;position=even-model'},96);
  };
  if(!one){
   // Project the opposing stripe first, join adjacent parts, then clip;
   // unlike a white dash, an orange strip must reach both valid clip endpoints.
   const origin=p[0],offset=(centerBoundary/lanes-.5)*width;
   let joined=p;
   if(offset!==0){
    try {joined=joinedOffsets(p.map(q=>[(q[0]-origin[0])*M.m[0],(q[1]-origin[1])*M.m[1]]),offset)
       .map(q=>[origin[0]+q[0]/M.m[0],origin[1]+q[1]/M.m[1]]);}
    catch {joined=[];}
   }
   segmentRows(joined,box,M,20,(shape,j,k)=>{
    if(belongs(lerp(shape[0],shape[1],.5),box))made(shape,j,k,centerBoundary,true);
   });
  }
  if(deck)continue;
  segmentRows(p,box,M,20,(s,j,k)=>{
   const dx=(s[1][0]-s[0][0])*M.m[0],dy=(s[1][1]-s[0][1])*M.m[1],L=Math.hypot(dx,dy);
   if(L<5)return;
   for(let i=1;i<lanes;i++){
    if(!one&&i===centerBoundary)continue;
    const off=(i/lanes-.5)*width,shift=[-dy/L*off/M.m[0],dx/L*off/M.m[1]];
    const shape=s.map(q=>round([q[0]+shift[0],q[1]+shift[1]]));if(!shape.every(q=>belongs(q,box)))continue;
    made(shape,j,k,i,false);
   }
  });
 }
 for(const mark of junctionTurnMarks(roads,features,M,box,profile,existingMarks))add(marks,mark);
 for(const area of access.grounds)for(const [i,r] of area.enters.entries()){
  const a=r.approach;if(!a?.every(good)||!r.geometry.length)continue;
  const pos=lerp(a[0],a[1],.55);if(!belongs(pos,box))continue;
  const label=text(area.nameEn||area.name),D=Math.round(r.geometry.reduce((n,q)=>n+M.d(...q),0)/25)*25;
  const entrance=r.geometry.find(seg=>M.d(...seg)>4);
  const approach=M.bearing(a[0],a[1]),diverge=entrance?((M.bearing(...entrance)-approach+540)%360-180):0;
  const arrow=Math.abs(diverge)>28&&Math.abs(diverge)<145?(diverge>0?'right':'left'):'ahead';
  if(label&&D>0)add(fixtures,{id:area.id+':board:'+i,kind:'guide-board',shape:[round(pos)],grade:r.approachGrade,bearing:(M.bearing(a[0],a[1])+180)%360,
   color:policy({},profile).highway,label,side:policy({},profile).side,arrow,distanceM:D,sourceTag:'directed-OSM-PA-route',use:'parking'},145);
 }
 for(const r of railRows){
  const {id,l,p,t}=r;
  // If a separately drawn track and a road co-run, require that the road
  // actually says embedded and that both endpoints and heading agree.
  const type=t.railway,gauge=Number(t.gauge);
  const g=Number.isInteger(gauge)&&gauge>=600&&gauge<=1800?gauge:1435;
  if(type==='monorail'&&l<=0)continue;
  const carry=['contact_line','overhead'].includes(t.electrified);
  const rawHeight=parse(t.height,3,34);
  const contactHeight=parse(t['railway:electrification:height'],3.1,9.5);
  // Split at physical rail/road intersections before the ordinary span
  // budget is applied. A crossing's approach remains ballasted; only the
  // portion through the mapped width is a drive-over crossing.
  const matched=l===0?cross.filter(c=>p.some(q=>M.d(q,c.p)<.24)):[];
  const boundary=(q)=>Math.abs(q[0]-box[0])<2e-8||Math.abs(q[0]-box[2])<2e-8||Math.abs(q[1]-box[1])<2e-8||Math.abs(q[1]-box[3])<2e-8;
  const caps=matched.map(c=>{
   const streets=roads.filter(o=>o.l===0&&o.p.some(q=>M.d(q,c.p)<.24));
   const width=streets.reduce((n,o)=>Math.max(n,parse(o.t.width,2,30)||(Number(o.t.lanes)||2)*2.9),0);
   const angle=(line)=>{
      const i=line.findIndex(q=>M.d(q,c.p)<.24);
      return M.bearing(line[Math.max(0,i-1)],line[Math.min(line.length-1,i+1)]);
    };
    const sine=streets.length?Math.max(.26,...streets.map(o=>Math.abs(Math.sin((angle(o.p)-angle(p))*Math.PI/180)))):1;
    return {...c,half:Math.min(38,((width||6)*.5+1.2)/sine)};
  });
  segmentRows(p,box,M,19,(span,j,k)=>{
   const crosses=caps.filter(c=>nearPoint(c.p,...span,M.m)<c.half+.001);
   let pieces=[span];
   if(crosses.length){
    const L=M.d(...span),cuts=[0,1];
    for(const c of crosses){
     const dx=(span[1][0]-span[0][0])*M.m[0],dy=(span[1][1]-span[0][1])*M.m[1],dd=dx*dx+dy*dy;
     const v=((c.p[0]-span[0][0])*M.m[0]*dx+(c.p[1]-span[0][1])*M.m[1]*dy)/dd;
     for(const x of [v-c.half/L,v+c.half/L])if(x>.001&&x<.999)cuts.push(x);
    }
    const sorted=[...new Set(cuts)].sort((a,b)=>a-b);
    // Merge small slivers instead of discarding either end of a rail.
    const kept=[0];for(const t0 of sorted.slice(1,-1))if((t0-kept.at(-1))*L>.09&&(1-t0)*L>.09)kept.push(t0);
    kept.push(1);
    pieces=kept.slice(1).map((f,i)=>[round(lerp(...span,kept[i])),round(lerp(...span,f))]);
   }
   for(const [part,s] of pieces.entries()){
   const baseTag=!segregated(t)&&(['tram','yes','light_rail'].includes(t.embedded_rails)||t['railway:embedded']==='yes'||t.highway&&road(t));
   let sharedEvidence=baseTag?'explicit-track':'';
   if(!sharedEvidence&&!segregated(t)&&l===0&&(type==='tram'||type==='light_rail')){
    const mid=lerp(...s,.5),track=M.bearing(...s),hits=[];
    for(const q of [s[0],mid,s[1]]){
     const m=new Map();
     for(const o of roadBins.get(key(...bin(q)))??[]){
      const tol=o.explicit?Math.min(5.2,o.width*.5+.75):o.width*.5-.66;
      if(Math.abs(Math.cos((o.angle-track)*Math.PI/180))>.95&&nearPoint(q,o.a,o.b,M.m)<tol)m.set(o.id,o.explicit);
     }
     hits.push(m);
    }
    for(const [id,exact] of hits[0])if(hits[1].has(id)&&hits[2].has(id)){
     sharedEvidence=exact?'explicit-road':'inside-mapped-pavement';if(exact)break;
    }
   }
   const embedded=(type==='tram'||type==='light_rail')&&l===0&&Boolean(sharedEvidence);
   const center=lerp(...s,.5);
   const crossing=crosses.some(c=>M.d(c.p,center)<=c.half+.07);
   const nearbyCrossings=matched.filter(c=>nearPoint(c.p,...s,M.m)<47).map(c=>c.i);
   const edges=s.map(x=>x.map(n=>n.toFixed(8)).join(','));
   // Segment number alone collides with the other half in the next
   // tile. Include both endpoints, also for cuts that are far from a seam.
   const id0='osm:w'+id+':track:'+j+':'+k+(part?':'+part:'')+':'+edges.join('>');
   const distanceBelow=parse(t.depth??t['depth:rail'],2,120);
   const endCode=(q)=>bufferStops.some(c=>M.d(c,q)<.45);
   railLinks.push({id:id0,grade:l,a:edges[0],b:edges[1],seam:s.some(boundary),nearbyCrossings});
   add(fixtures,{id:id0,kind:type==='monorail'?'mono':embedded?'tram-flush':'railway',shape:s,grade:l,
    sourceWay:id,railTunnel:l<0,covered:t.covered==='yes'||t.tunnel==='building_passage',
    ...(distanceBelow?{depthM:distanceBelow}:{}),...(t.name||t.ref?{railName:text(t.name??t.ref)}:{}),
    ...(endCode(s[0])?{bufferA:true}:{}),...(endCode(s[1])?{bufferB:true}:{}),
    gaugeMM:g,gaugeEvidence:g===gauge,wire:carry&&type!=='monorail',crossing,nearbyCrossings,seam:s.some(boundary),
    ...(contactHeight?{wireHeightM:contactHeight}:{}),...(rawHeight&&l>0?{heightM:rawHeight}:{}),
    railKind:type,...(segregated(t)?{railSegregated:true}:{}),...(embedded?{embeddedEvidence:sharedEvidence}:{}),sourceTag:'railway='+type},3400);
   }
  });
 }
 for(const c of cross){
  const matches=railRows.filter(r=>r.l===0&&r.p.some(p=>M.d(p,c.p)<.24));
  if(!matches.length||!fixtures.some(x=>x.crossing&&x.nearbyCrossings?.includes(c.i)))continue;
  const touching=matches.map(r=>fixtures.filter(x=>x.id.startsWith('osm:w'+r.id+':track:')&&x.crossing&&x.nearbyCrossings?.includes(c.i)&&nearPoint(c.p,...x.shape,M.m)<2.5));
  if(touching.every(rows=>rows.length&&rows.every(x=>x.kind==='tram-flush')))continue;
  const r=matches[0],i=r.p.findIndex(p=>M.d(p,c.p)<.24);
  const j=i>0?i-1:i,k=i+1<r.p.length?i+1:i,L=M.d(r.p[j],r.p[k]);if(L<1.)continue;
  const roadMatches=roads.filter(r=>r.l===0&&r.p.some(p=>M.d(p,c.p)<.24));
  const roadTurn=roadMatches.find(o=>o.p.length>1);
  const idx=roadTurn?roadTurn.p.findIndex(p=>M.d(p,c.p)<.24):-1;
  const angle=idx<0?M.bearing(r.p[j],r.p[k])+90:M.bearing(roadTurn.p[Math.max(0,idx-1)],roadTurn.p[Math.min(roadTurn.p.length-1,idx+1)]);
  add(fixtures,{id:'osm:n'+c.i+':grade-cross',kind:'level-crossing',shape:[round(c.p)],grade:0,bearing:angle%360,
   barrier:['yes','full','half','double_half'].includes(c.t['crossing:barrier']),
   lights:c.t['crossing:light']==='yes'||c.t['crossing:lights']==='yes'||c.t['crossing:signals']==='yes',sourceTag:'same-node-rail-crossing'},3650);
 }
 appendStreetData({features:[...features,...streetContext],roads,M,box,profile,emit:r=>add(fixtures,r)});
 const seenStops=new Map(); // A platform in the neighbouring apron can be a destination, but is published by its owner.
 const shelters=features.filter(f=>f?.properties?.amenity==='shelter'&&f.geometry?.type==='Point'&&good(f.geometry.coordinates));
 // A stop_position on the running line and the nearby signed tram stop
 // describe the same boarding place. Preserve separately numbered platforms.
 const tramPlatforms=new Map();
 for(const r of stopRows)if(r.mode==='tram'&&r.t.public_transport!=='stop_position'){
  if(!tramPlatforms.has(r.label))tramPlatforms.set(r.label,[]);
  tramPlatforms.get(r.label).push(r);
 }
 for(let i=stopRows.length-1;i>=0;i--){
  const r=stopRows[i];if(r.mode!=='tram'||r.t.public_transport!=='stop_position')continue;
  const ref=r.t.local_ref??r.t.ref;
  if(tramPlatforms.get(r.label)?.some(p=>M.d(p.p,r.p)<12&&(!ref||ref===(p.t.local_ref??p.t.ref))))stopRows.splice(i,1);
 }
 const links=stopLinks(stopRows,roads,railRows,M,box,policy({},profile).side==='left');
 for(const s of stopRows){
  if(!belongs(s.p,box))continue;
  const names=seenStops.get(s.mode+':'+s.label)||[];
  if(names.some(p=>M.d(p,s.p)<(s.mode==='bus'||s.mode==='tram'?3.:10.)))continue;
  names.push(s.p);seenStops.set(s.mode+':'+s.label,names);
  const side=policy({},profile).side;
  const ref=text(s.t.local_ref??s.t.ref),route=text(s.t.route_ref);
  const sheltered=shelters.some(f=>M.d(f.geometry.coordinates,s.p)<9);
  const shelter=s.t.shelter==='no'?1:s.t.shelter==='yes'&&ref||s.t.public_transport==='station'||route.includes(' / ')?3:
    s.t.shelter==='yes'||s.t.bench==='yes'||sheltered?2:1;
  const stationGeom=stationRailGeometry(s,railRows,M);
  add(fixtures,{id:'osm:'+(s.id.startsWith('w')?s.id:'n'+s.id)+':transit-stop',kind:'guide-board',shape:[round(s.p)],grade:0,bearing:stationGeom?.bearing??links.get(s.id)?.axis??0,color:'blue',label:s.label,...(stationGeom?{stationGeom}:{}),
   stopSite:links.get(s.id),shelter,route,number:ref,secondary:text(s.t['name:en']),
   use:'transit:'+s.mode,side,sourceTag:s.tag+'=mapped-stop'},3720);
 }
 return {fixtures,marks,railLinks};
}



// Geometry used by the street builder is carried on the same spatial pages
// as the fixtures. It never consumes a render slot or represents a sign.
function appendStreetData({features,roads,M,box,profile,emit}){
 const stations=[],entries=[],junctions=new Map();
 const key=p=>round(p).join(',');
 const direction=t=>t.oneway==='-1'?-1:['yes','1','true'].includes(t.oneway)||t.highway==='motorway'&&t.oneway==null?1:0;
 const boundaries=streetEnclosures(features,box,M,parse);
 function line(id,points,use,widthM=0,edge=null){
  if(!Array.isArray(points)||!points.every(good))return;
  let chain=[],part=0;
  function flush(){
   if(chain.length>1)emit({kind:'street-context',use,id:id+':'+use+':'+part++,shape:chain,widthM,...edge});
   chain=[];
  }
  for(let i=1;i<points.length;i++){
   const s=clip(points[i-1],points[i],box);
   if(!s){flush();continue;}
   const spans=edge||use==='boundary'?boundaries.lengths(...s):[[0,1]];
   if(!spans.length){flush();continue;}
   for(const [lo,hi] of spans){
    const a=lo?round(lerp(...s,lo)):s[0],b=hi<1?round(lerp(...s,hi)):s[1];
    if(chain.length>=30||chain.length&&key(chain.at(-1))!==key(a))flush();
    if(!chain.length)chain.push(a);
    chain.push(b);
    if(hi<1)flush();
   }
  }
  flush();
 }
 for(const f of features){
  const t=f?.properties,g=f?.geometry,p=g?.coordinates;
  if(!t||!g||!clean({...t,location:''}))continue;
  if(g.type==='Point'&&good(p)&&pointId(f)){
   const id='osm:n'+pointId(f);
   if(t.highway==='motorway_junction')junctions.set(key(p),t);
   if(t.railway==='subway_entrance'&&!['private','no'].includes(t.access)&&t.entrance!=='no')entries.push({p,id,t});
   else if(t.station==='subway'||t.subway==='yes'&&stops(t)==='metro'||t.railway==='station'&&t.location==='underground')stations.push({p,id,t});
   continue;
  }
  const surfaceRiver=['river','stream','canal'].includes(t.waterway)&&
   (!t.covered||t.covered==='no')&&(!t.culvert||t.culvert==='no')&&(!t.tunnel||t.tunnel==='no')&&
   (!t.bridge||t.bridge==='no')&&!['pipeline','underground'].includes(t.location);
  if(!clean(t)||(!surfaceRiver&&grade(t)!==0))continue;
  const id=String(f.id??t.id??'').replace(/[^a-zA-Z0-9]/g,'').slice(0,48);
  if(!id)continue;
  const plant=t.barrier==='hedge'||['grassland','shrubbery','scrub'].includes(t.natural)||t.landuse==='grass';
  const edge=boundaries.profile(t);
  const excluded=t.access==='private'||!!edge;
  if(g.type==='LineString'){
   if(surfaceRiver){
    const width=parse(t.width??t['width:est'],.4,240);
    line(id,p,'river',width||({river:10,stream:1.8,canal:5})[t.waterway]);
   }else if(plant||excluded){
    // Private access along a driveway is not a physical fence.
    if(!t.highway&&!t.railway)line(id,p,edge?.use??(plant?'green':'boundary'),0,edge??(plant?{finish:'grass'}:null));
   }
  }else if((plant||excluded)&&(g.type==='Polygon'||g.type==='MultiPolygon')){
   const polys=g.type==='Polygon'?[p]:p;
   for(const [i,rings] of polys.entries()){
    const ring=rings?.[0];if(!Array.isArray(ring)||ring.length<4||!ring.every(good))continue;
    const pid=id+'-'+i;
    // Keep the exact area for exclusion. Its perimeter is a separate
    // path with real openings, never an uncut copy of the same wall.
    if(ring.length<=128&&rings.length===1&&ring.every(v=>belongs(v,box)))
     emit({kind:'street-context',id:pid+':area',use:plant?'planted-area':'private-area',shape:ring.map(round),finish:'mask'});
    line(pid,ring,edge?.use??(plant?'green':'boundary'),0,edge??(plant?{finish:'grass'}:null));
   }
  }
 }
 // Entrance nodes are the authoritative anchors. Do not convert ticket
 // halls or platforms into a row of surface signs. Keep exit references.
 const represented=new Set();
 for(const e of entries){
  const {p,t,id}=e;
  const named=text(t['station:name']??t.name);
  const near=stations.map(s=>({s,d:M.d(p,s.p)})).filter(v=>v.d<=220).sort((a,b)=>a.d-b.d);
  const match=near.find(v=>named&&v.s.t.name&&named.includes(v.s.t.name))??near[0];
  const unique=match&&(near.length===1||near[1].d>match.d+50||named.includes(match.s.t.name));
  if(match)represented.add(match.s.id);
  if(!belongs(p,box))continue;
  const label=named||text(unique?match.s.t.name:'')||(profile?.code==='JP'?'地下鉄':'Metro');
  emit({kind:'guide-board',id:id+':entrance',use:'transit:entrance',shape:[round(p)],grade:0,
   bearing:parse(t.direction,0,360)||(match?M.bearing(match.s.p,p):0),
   ...(unique?{stationCenter:round(match.s.p),stationKey:match.s.id,stationLevel:Math.min(-1,railLayer(match.s.t))}:{}),
   label,route:text(t.ref??t.local_ref),secondary:text(t['name:en']??(unique?match.s.t['name:en']:'')),
   sourceTag:'railway=subway_entrance',side:policy(t,profile).side,color:'blue'});
 }
 for(const {p,t,id} of stations){
  const label=text(t.name??t['name:en']);
  // An underground centroid locates the station, not an above-ground sign.
  if(!label||!belongs(p,box))continue;
  emit({kind:'guide-board',id:id+':station',use:'transit:metro',shape:[round(p)],grade:0,bearing:0,label,
   stationKey:id,stationLevel:Math.min(-1,railLayer(t)),undergroundOnly:represented.has(id)||t.location==='underground',
   sourceTag:'station=subway',side:policy(t,profile).side,color:'blue'});
 }
 // Directed edges share a node only at an actual vertex on the same
 // level. A ramp crossing below a motorway creates no turn instruction.
 const nodes=new Map(),restrictions=new Map(),uncertain=new Set();
 for(const f of features){
  if(f?.properties?.type!=='restriction'||!Array.isArray(f.members))continue;
  const member=role=>f.members.find(m=>m.role===role);
  const from=member('from'),to=member('to'),via=member('via');
  if(!from||!to)continue;
  if(via?.type!=='node'||f.properties['restriction:conditional']){
   uncertain.add(String(from.ref));continue;
  }
  const code=String(from.ref)+'/'+String(via.ref);
  if(!restrictions.has(code))restrictions.set(code,[]);
  restrictions.get(code).push({only:String(f.properties.restriction).startsWith('only_'),to:String(to.ref)});
 }
 function allowed(a,b){
  if(uncertain.has(a.r.id))return false;
  const rules=restrictions.get(a.r.id+'/'+a.b.ref);
  return !rules||rules.every(v=>v.only===(v.to===b.r.id));
 }
 // Same OSM node IDs can join a ground ramp to a viaduct. An XY
 // coincidence alone is only admitted on the same vertical layer.
 function node(p,l,ref){
  const k=ref?'n'+ref:l+':'+key(p);
  if(!nodes.has(k))nodes.set(k,{p,ref,incoming:[],out:[],tag:junctions.get(key(p))});
  return nodes.get(k);
 }
 for(const r of roads){
  const {t,p,l,id}=r;
  if(!['motorway','motorway_link','trunk','trunk_link','primary','secondary','tertiary'].includes(t.highway)||
     ['private','no'].includes(t.access)||t.motor_vehicle==='no'||t.oneway==='reversible'||t['oneway:conditional'])continue;
  const one=direction(t);
  if(!l&&one)line('osm:w'+id,one>0?p:[...p].reverse(),'traffic');
  for(const dir of one?[one]:[1,-1]){
   const suffix=dir>0?':forward':':backward';
   const get=k=>text(t[k+suffix]??(one?t[k]:''));
   const label=get('destination'),en=get('destination:lang:en'),ref=get('destination:ref');
   const info=t['destination:conditional']?{}:{label:label||en||ref,en:label&&en!==label?en:'',ref};
   for(let i=1;i<p.length;i++){
    const first=dir>0?i-1:i,last=dir>0?i:i-1;
    const a=node(p[first],l,r.nodeIds?.[first]),b=node(p[last],l,r.nodeIds?.[last]);
    const d=M.d(a.p,b.p);if(d<.3)continue;
    const edge={r,a,b,info,d,bearing:M.bearing(a.p,b.p)};
    a.out.push(edge);b.incoming.push(edge);
   }
  }
 }

 const angle=(a,b)=>(b-a+540)%360-180;
 const link=e=>e.r.t.highway.endsWith('_link');
 function follow(first){
  let e=first,metres=0;
  while(metres<320){
   if(e.info.label)return e.info;
   metres+=e.d;
   const choices=e.b.out.filter(o=>o.b!==e.a&&allowed(e,o)&&link(o)===link(first));
   if(choices.length!==1||choices[0]===first||e.b.tag)break;
   e=choices[0];
  }
  return {};
 }
 function approach(first,target){
  let edge=first,dist=0;
  for(let i=0;i<64;i++){
   const k=Math.min(target-dist,edge.d*.98);
   const candidates=edge.a.incoming.filter(e=>e.a!==edge.b&&allowed(e,edge)&&!link(e)&&
    express(e.r.t)===express(first.r.t)&&Math.abs(angle(e.bearing,edge.bearing))<43);
   const others=edge.a.out.filter(e=>e.b!==edge.b&&e.b!==edge.a&&Math.abs(angle(edge.bearing,e.bearing))<140);
   if(dist+edge.d>=target||candidates.length!==1||edge.a.tag||others.length){
    if(dist+k<(express(first.r.t)?22:12))return;
    const pos=lerp(edge.b.p,edge.a.p,k/edge.d);
    if(belongs(pos,box))return {pos,grade:edge.r.l,bearing:(edge.bearing+180)%360,metres:dist+k};
    return;
   }
   dist+=edge.d;edge=candidates[0];
  }
 }
 for(const n of nodes.values()){
  if(n.out.length<2)continue;
  for(const arrival of n.incoming){
   const {t,l,id}=arrival.r;
   if(link(arrival)||t.junction==='roundabout'||t['destination:conditional'])continue;
   const highway=express(t)&&(profile?.code!=='JP'||t.highway==='motorway'||t.motorroad==='yes');
   const dirs=n.out.filter(e=>e.b!==arrival.a&&allowed(arrival,e)).map(e=>({e,turn:angle(arrival.bearing,e.bearing)}))
    .filter(v=>Math.abs(v.turn)<140).sort((a,b)=>Math.abs(a.turn)-Math.abs(b.turn));
   if(dirs.length<2)continue;
   const main=dirs.find(v=>!link(v.e)&&Math.abs(v.turn)<44);
   if(highway&&!main)continue;
   const through=main?follow(main.e):{};
   const branches=dirs.filter(v=>v!==main&&(!highway||link(v.e)||n.tag));
   const signs=[];
   for(const {e,turn} of branches){
    const delta=angle(main?.e.bearing??arrival.bearing,e.bearing);
    if(Math.abs(delta)<1.3)continue;
    const info=follow(e); 
    const number=highway?text(e.r.t['junction:ref']??(branches.length===1?n.tag?.ref:'')):'';
    const exit=highway&&branches.length===1?text(n.tag?.name):'';
    const label=info.label||exit||number; 
    if(!label||(!highway&&Math.abs(turn)<22))continue;
    signs.push({label,secondary:info.en,route:info.ref,number,exit,arrow:delta<0?'left':'right'});
   }
   if(!signs.length||signs.length>2||signs.length===2&&signs[0].arrow===signs[1].arrow)continue;
   const a=approach(arrival,highway?155:42);if(!a)continue;
   const Q=policy(t,profile);
   const other=signs[1];
   const extra=other?.label||through.label||'';
   emit({kind:'guide-board',id:'osm:w'+id+':fork:'+key(n.p)+':'+key(arrival.a.p),shape:[round(a.pos)],
    grade:a.grade,bearing:a.bearing,color:highway?Q.highway:Q.local,side:Q.side,highway,use:'fork',
    sourceTag:'directed-branch',...signs[0],extra,extraArrow:other?.arrow??'ahead',
    extraRoute:other?.route??through.ref,extraNumber:other?.number,extraSecondary:other?.secondary??through.en,
    straight:other?through.label:'',distanceM:Math.round(a.metres)});
  }
 }
}

