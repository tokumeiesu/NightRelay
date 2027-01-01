// A traffic_signals point often marks the intersection, not the actual
// mast. Retain its coordinates; model the oncoming approaches separately.
import {trafficJurisdiction} from './traffic-lanes.mjs';

const code=s=>/^[A-Z]{2}$/.test(s??'')?s:null;
const key=p=>p.slice(0,2).map(n=>Math.round(n*1e7)).join('/');
const turn=(a,b)=>Math.abs((a-b+540)%360-180);
const id=x=>String(x??'').replace(/^(?:osm:)?(?:node|way|n|w)[/:]?/i,'');
const good=p=>Array.isArray(p)&&p.length>=2&&Number.isFinite(p[0])&&Number.isFinite(p[1]);
const motor=new Set(['residential','unclassified','primary','secondary','tertiary','service','living_street',
 'trunk','trunk_link','primary_link','secondary_link','tertiary_link','motorway','motorway_link']);
function streetWidth(t){
 const metres=Number(String(t.width??'').replace(/\s*m$/,''));
 if(metres>=2&&metres<=30)return metres;
 const lanes=Number(t.lanes);
 if(Number.isInteger(lanes)&&lanes>0&&lanes<=10)return Math.min(30,3.14*lanes+.55);
 return ({trunk:11,primary:10,secondary:9,tertiary:8,service:4.4,motorway:12})[t.highway]??6;
}
function profile(t,p,region){
 const place=trafficJurisdiction(p);
 const country=code(t['addr:country'])??code(t['is_in:country_code'])??code(region)??code(place?.code)??'';
 const side=['left','right'].includes(t.driving_side)?t.driving_side:
   (place?.code===country?place.side:null)??(['JP','GB','IE','AU','NZ','IN','ZA','SG','TH','MY','HK','ID'].includes(country)?'left':place?.side??'right');
 const explicit=t['traffic_signals:layout']??t['traffic_signals:orientation'];
 const layout=['horizontal','vertical'].includes(explicit)?explicit:
    ['JP','KR','TW'].includes(country)?'horizontal':'vertical';
 const pedestrian=t.highway==='crossing'||t.crossing==='traffic_signals'||t['crossing:signals']==='yes'||
   ['pedestrian_crossing','pedestrian'].includes(t.traffic_signals);
 const button=t['button_operated']==='yes'||t['traffic_signals:button_operated']==='yes';
 const mounting=t['traffic_signals:mounting']??t.support;
 const arm=mounting==='pole'?false:mounting==='gantry'||mounting==='overhead'||['JP','KR','TW','US','CA','AU','NZ'].includes(country);
 return {country,layout,side,pedestrian,button,arm,layoutSource:layout===explicit?'tag':'regional'};
}
export function attachApproaches(fixtures,features,region){
 const points=new Map(),signals=new Map(),targets=new Set();
 for(const r of fixtures)if(r.kind==='signal'||r.kind==='level-crossing'){
  signals.set(id(r.id.split(':')[1]),r);targets.add(key(r.shape[0]));
 }
 if(!signals.size)return;
 const arms=new Map();
 for(const f of features){
  const t=f?.properties,g=f?.geometry;
  if(!t||!g)continue;
  if(g.type==='Point'){points.set(id(f.id??t.id),t);continue;}
  if(g.type!=='LineString'||!motor.has(t.highway)||t.layer&&Number(t.layer)!==0||
     t.bridge&&t.bridge!=='no'||t.tunnel&&t.tunnel!=='no'||t.location==='underground'||
     t.construction||t.disused==='yes'||t.access==='private'||t.motor_vehicle==='no'||t.oneway==='reversible')continue;
  const p=g.coordinates;
  if(!Array.isArray(p)||!p.every(good))continue;
  const one=t.oneway==='-1'?-1:['yes','1','true'].includes(t.oneway)||t.highway==='motorway'&&t.oneway==null?1:0;
  for(let i=0;i<p.length;i++){
   const k=key(p[i]);if(!targets.has(k))continue;
   const ref=f.nodeIds?.[i];
   if(!arms.has(k))arms.set(k,[]);
   for(const step of [-1,1]){
    let j=i+step;
    if(!p[j])continue;
    const scale=Math.cos(p[i][1]*Math.PI/180);
    const vec=q=>[(q[0]-p[i][0])*111195*scale,(q[1]-p[i][1])*111195];
    while(p[j+step]&&Math.hypot(...vec(p[j]))<3.5)j+=step;
    const [x,y]=vec(p[j]);if(Math.hypot(x,y)<.18)continue;
    arms.get(k).push({bearing:(Math.atan2(x,y)*180/Math.PI+360)%360,
      forward:step<0,incoming:!one||one===-step,width:streetWidth(t),ref,way:id(f.id)});
   }
  }
 }
 const more=[];
 for(const [node,r] of signals){
  const t=points.get(node)??{},p=r.shape[0];
  Object.assign(r,profile(t,p,region));
  const near=(arms.get(key(p))??[]).filter(a=>!a.ref||String(a.ref)===node);
  if(r.kind==='level-crossing'){
   const road=near.find(a=>a.incoming);
   if(road){r.bearing=road.bearing;r.roadWidth=road.width;}
   continue;
  }
  const direction=t['traffic_signals:direction']??t.direction;
  const candidates=near.filter(a=>a.incoming&&(direction!=='forward'||a.forward)&&
    (direction!=='backward'||!a.forward)&&(!Number.isFinite(r.bearing)||turn(a.bearing,r.bearing)<40));
  const chosen=[];
  for(const a of candidates.sort((a,b)=>b.width-a.width||a.bearing-b.bearing)){
   if(chosen.length===6||chosen.some(b=>turn(a.bearing,b.bearing)<23))continue;
   chosen.push(a);
  }
  const seed={...r};
  if(!chosen.length){
   r.placement=near.length?'unresolved':'mapped-post';
   continue;
  }
  for(const [index,a] of chosen.entries()){
   const crossingWidth=Math.max(0,...near.filter(b=>turn(a.bearing,b.bearing)>34&&turn(a.bearing,b.bearing)<146).map(b=>b.width));
   const copy=index?{...seed,id:seed.id+':arm:'+index}:r;
   Object.assign(copy,{bearing:seed.bearing??a.bearing,placement:'approach',sourceWay:a.way,
    setback:crossingWidth?Math.min(19,crossingWidth*.5+2.7):r.pedestrian?2.1:0,roadWidth:a.width});
   if(index)more.push(copy);
  }
 }
 fixtures.push(...more);
}


// Weld the two rail head offsets at the same physical track endpoint.
// Curved pieces agree on a miter irrespective of source way direction.
// Do not bridge switches, different gauges, or stacked track by proximity.
export function joinTrackEnds(rows){
 const endpoints=new Map(),queue=[];
 for(const row of rows){
  if(row.kind==='mono'||row.shape.length!==2)continue;
  for(let end=0;end<2;end++){
   const p=row.shape[end],q=row.shape[1-end],k=[row.grade,row.gaugeMM,p.map(x=>x.toFixed(8)).join('/')].join(':');
   const n=(q[1]-p[1])*111195,e=(q[0]-p[0])*111195*Math.cos(p[1]*Math.PI/180),d=Math.hypot(n,e);
   if(d<.02)continue;
   const a={row,end,d,x:n/d,y:e/d};
   if(!endpoints.has(k))endpoints.set(k,{links:[],run:Infinity});
   const v=endpoints.get(k);v.links.push(a);
   if(row.crossing||row.kind==='tram-flush'){if(v.run)queue.push(v);v.run=0;}
   row._ends??=[];row._ends[end]=v;
  }
 }
 for(let i=0;i<queue.length;i++){
  const v=queue[i];
  for(const {row,end,d} of v.links){
   const other=row._ends[1-end];
   if(other&&v.run+d<other.run&&v.run+d<8){other.run=v.run+d;queue.push(other);}
  }
 }
 for(const {links,run} of endpoints.values()){
  for(const {row,end} of links)if(Number.isFinite(run))row[end?'transitionB':'transitionA']=Math.round(run*1000)/1000;
  if(links.length!==2)continue;
  const [a,b]=links,den=1-(a.x*b.x+a.y*b.y);
  if(den<1.26)continue;
  for(const [u,v] of [[a,b],[b,a]]){
   const s=(u.end?-1:1)/den;
   u.row[u.end?'railRightB':'railRightA']=[(v.y-u.y)*s,(u.x-v.x)*s].map(x=>Math.round(x*1e6)/1e6);
  }
 }
 for(const row of rows)delete row._ends;
}
