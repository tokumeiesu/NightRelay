// Trusted OSM geometry, not sale/payment integration. Legal turn control is
// never inferred from geometry; motorway facilities are route candidates only.
import {readFileSync} from 'node:fs';
const operator=JSON.parse(readFileSync(new URL('./road-operator-evidence.json',import.meta.url),'utf8')).records;
const N=16384;
const pt=p=>Array.isArray(p)&&p.length>=2&&Number.isFinite(p[0])&&Number.isFinite(p[1])&&Math.abs(p[0])<=180&&Math.abs(p[1])<=85.05;
const xy=p=>p.slice(0,2);
const key=p=>xy(p).map(n=>n.toFixed(7)).join(',');
const dist=(a,b)=>Math.hypot((a[0]-b[0])*111195*Math.cos((a[1]+b[1])*Math.PI/360),(a[1]-b[1])*111195);
const defined=(x,d)=>x===undefined?d:x;
const clean=t=>!['yes','true'].includes(t.abandoned)&&!['yes','true'].includes(t.disused)&&!t.construction&&t.location!=='underground';
const denied=t=>[t.motorcar??t.motor_vehicle??t.vehicle??t.access,t['motorcar:conditional'],t['motor_vehicle:conditional'],t['vehicle:conditional'],t['access:conditional'],t['oneway:conditional']].some(x=>x!==undefined&&!['yes','designated','permissive','destination','customers'].includes(x));
const wayid=r=>/^(?:way[/:]?|w)?(\d{1,16})$/i.exec(String(r.id??''))?.[1];
const nodeid=r=>/^(?:node[/:]?|n)?(\d{1,16})$/i.exec(String(r.id??''))?.[1];
const name=t=>(typeof t.name==='string'?t.name:'').replace(/[\u0000-\u001f\u007f\u202a-\u202e\u2066-\u2069]/g,'').trim().slice(0,72);
const grade=t=>{
 const b=defined(t.bridge,'no')!=='no',u=defined(t.tunnel,'no')!=='no',l=defined(t.layer,b?'1':u?'-1':'0');
 if(!/^-?[012345]$/.test(String(l))||b&&u||b&&Number(l)<=0||u&&Number(l)>=0||!b&&!u&&Number(l)!==0)return null;
 return b||u?Number(l):0;
};
function belongs(p,t){
 const x=(p[0]+180)*N/360;
 const y=(1-Math.asinh(Math.tan(p[1]*Math.PI/180))/Math.PI)*N*.5;
 return x>=t.x&&x<t.x+1&&y>=t.y&&y<t.y+1;
}
function inside(q,poly){
 let v=false;for(let i=0,j=poly.length-1;i<poly.length;j=i++){
  const [x,y]=poly[i],[u,w]=poly[j];
  if((y>q[1])!==(w>q[1])&&q[0]<(u-x)*(q[1]-y)/(w-y)+x)v=!v;
 }return v;
}
function payment(t){
 const osp=t['payment:electronic_toll_collection']??t['payment:etc'];
 // Gantries may measure distance without collecting here. Do not label them
 // ETC unless specific payment evidence accompanies the mapped feature.
 if(osp!=='yes'&&osp!=='only')return 'unknown';
 return osp==='only'||t['payment:cash']==='no'&&t['payment:credit_cards']==='no'?'electronic-only':'electronic';
}
export function highwayCorridors(tile,features){
 const graph=new Map(),byCoord=new Map(),starts=[],ends=[],grounds=[],tolls=[],counts=[],banned=new Set();
 const get=(p,l,ref)=>{
  const k=ref?'n'+ref:'p'+key(p)+':'+l;
  if(!graph.has(k)){const v={key:k,p:xy(p),in:[],out:[],grades:new Set()};graph.set(k,v);
   const kk=key(p);if(!byCoord.has(kk))byCoord.set(kk,[]);byCoord.get(kk).push(v);
  }const row=graph.get(k);row.grades.add(l);return row;
 };
 const ref=(r,i)=>Array.isArray(r.nodeIds)&&/^-?[0-9]{1,16}$/.test(String(r.nodeIds[i]??''))?String(r.nodeIds[i]):'';
 // Store explicit restrictions as blocked ordered way transitions. Via-way
 // restrictions cannot be resolved here; paths touching those ways are held.
 const withheld=new Set();
 for(const feature of features)if(feature?.properties?.type==='restriction'&&Array.isArray(feature.members)){
   const m=feature.members,from=m.find(x=>x.role==='from'&&x.type==='way'),to=m.find(x=>x.role==='to'&&x.type==='way'),via=m.find(x=>x.role==='via');
   if(!from||!to||!via)continue;
   const restriction=String(feature.properties.restriction??'');
   if(restriction.startsWith('only_')||via.type!=='node')withheld.add(String(from.ref));
   else if(restriction.startsWith('no_'))banned.add(String(from.ref)+'|'+String(to.ref)+'|n'+String(via.ref));
 }
 for(const r of features){
  const t=r?.properties,p=r?.geometry?.coordinates,id=wayid(r);
  if(!id||!t||!clean(t)||r.geometry?.type!=='LineString'||!Array.isArray(p)||p.length<2||p.length>2200||!p.every(pt)||denied(t))continue;
  const l=grade(t),d=t.oneway;
  if(l===null||l<0||withheld.has(id)||d!==undefined&&!['yes','no','1','-1','true','false'].includes(String(d)))continue;
  // Motorway direction is explicit/implied by facility class; connectors
  // without direction are held because junction conventions differ.
  const highwayGraph=['motorway','motorway_link','service'].includes(t.highway);
  const gateRoad=['trunk','trunk_link','primary','secondary'].includes(t.highway);
  if(t.highway==='motorway_link'&&d===undefined)continue;
  const one=d==='-1'?-1:['yes','1','true'].includes(d)||d===undefined&&t.highway==='motorway'?1:0;

  const lanes=/^[1-9]\d?$/.test(String(t.lanes??''))?Number(t.lanes):null;
  if(lanes&&lanes<=16&&counts.length<85&&p.some(q=>belongs(q,tile)))counts.push({id:'osm:w'+id,lanes,grade:l,direction:one,explicit:true});
  if(!highwayGraph&&!gateRoad)continue;
  const v=p.map((q,i)=>get(q,l,ref(r,i)));
  for(let i=1;i<v.length;i++){
   if(dist(v[i-1].p,v[i].p)<.2||dist(v[i-1].p,v[i].p)>750)continue;
   for(const [a,b] of (one===1?[[v[i-1],v[i]]]:one===-1?[[v[i],v[i-1]]]:[[v[i-1],v[i]],[v[i],v[i-1]]])){
    const e={a,b,id,grade:l,main:t.highway==='motorway',gateRoad,kind:t.highway,service:t.service??'',one,lanes,ref:t.ref??''};
    a.out.push(e);b.in.push(e);
   }
  }
 }
 for(const v of graph.values()){
  for(const e of v.in)if(e.main&&v.out.some(k=>!k.main&&!k.gateRoad))starts.push(e);
  for(const e of v.out)if(e.main&&v.in.some(k=>!k.main&&!k.gateRoad))ends.push(e);
 }
 for(const r of features){
  const t=r?.properties,p=r?.geometry?.coordinates,id=nodeid(r);
  if(!id||!t||!clean(t)||r.geometry?.type!=='Point'||!pt(p)||!belongs(p,tile))continue;
  if(t.barrier!=='toll_booth'&&t.highway!=='toll_gantry')continue;
  const n=graph.get('n'+id),v=n?[n]:byCoord.get(key(p))??[];
  if(v.length!==1)continue;
  const attached=[...v[0].in,...v[0].out], ids=new Set(attached.map(x=>x.id)),levels=new Set(attached.map(x=>x.grade));
  if(levels.size!==1||!attached.length)continue;
  if(ids.size!==1){
   // A toll booth can be the point at which two consecutive one-way
   // segments were split. Never guess a carrier at a fork or a merge.
   if(v[0].in.length!==1||v[0].out.length!==1||!attached.every(x=>x.one))continue;
   const [before,after]=[v[0].in[0],v[0].out[0]];
   const u=dist(before.a.p,p),w=dist(after.b.p,p),c=dist(before.a.p,after.b.p);
   if(c*c<u*u+w*w+1.72*u*w)continue;
  }
  const e=attached.find(x=>x.a.key===v[0].key)??attached[0];
  let bearing=(Math.atan2((e.b.p[0]-e.a.p[0])*Math.cos(p[1]*Math.PI/180),e.b.p[1]-e.a.p[1])*180/Math.PI+360)%360;
  // Render toward the actual approach, not toward departing traffic.
  bearing=(bearing+180)%360;
  const witness=e.one&&t.barrier==='toll_booth'?operator.find(r=>r.id==='osm:n'+id&&r.roadId==='osm:w'+e.id&&
   r.grade===e.grade&&pt(r.point)&&dist(r.point,p)<4&&r.mode==='electronic-only'&&/^https:\/\//.test(r.source)):null;
  tolls.push({id:'osm:n'+id,kind:'toll',type:t.barrier==='toll_booth'?'booth':'gantry',shape:[xy(p)],grade:e.grade,
   ...(e.one?{bearing}:{axisBearing:bearing}),lanes:e.lanes??0,payment:witness?.mode??payment(t),name:witness?.name??name(t),...(witness?{operatorSource:witness.source,evidenceDate:witness.checked}:{}),roadId:'osm:w'+e.id});
 }
 const route=(first,targets,reverse)=>{
  const q=[{v:first,vias:[],d:0}],seen=new Set([first.a.key+'|'+first.b.key+'|'+first.id]);
  for(let i=0;i<q.length&&i<1800;i++){
   const s=q[i],node=reverse?s.v.a:s.v.b;
   if(s.vias.length&&targets.has(node.key))return {way:q[i].vias,terminal:first};
   if(s.vias.length>=84||s.d>2100)continue;
   for(const e of reverse?node.in:node.out){
    if(e.main||e.gateRoad)continue;
    const next=reverse?e.a:e.b;
    if(next.key===(reverse?s.v.b:s.v.a).key||s.vias.some(k=>(reverse?k.b:k.a).key===next.key))continue;
    const [incoming,outgoing]=reverse?[e,s.v]:[s.v,e];
    if(banned.has(incoming.id+'|'+outgoing.id+'|'+node.key))continue;
    if(e.grade!==s.v.grade&&!node.key.startsWith('n'))continue;
    const k=e.a.key+'|'+e.b.key+'|'+e.id;if(seen.has(k))continue;
    seen.add(k);q.push({v:e,d:s.d+dist(e.a.p,e.b.p),vias:[...s.vias,e]});
   }
  }return null;
 };
 const onsite=(start,goal,poly,before,after)=>{
  const todo=[{node:start,path:[],incoming:before,dist:0,bay:null}];const visited=new Set();
  for(let i=0;i<todo.length&&i<1100;++i){
   const q=todo[i];
   if(q.node.key===goal.key&&q.bay&&!banned.has(q.incoming.id+'|'+after.id+'|'+goal.key)&&q.incoming.grade===after.grade)
     return {edges:q.path,bay:q.bay};
   if(q.path.length>=75||q.dist>390)continue;
   for(const e of q.node.out){
    if(e.kind!=='service'||e.grade!==0||(!inside(e.b.p,poly)&&e.b.key!==goal.key)||
       e.b.key===q.incoming.a.key||banned.has(q.incoming.id+'|'+e.id+'|'+q.node.key))continue;
    const len=dist(e.a.p,e.b.p),mid=e.a.p.map((p,k)=>(p+e.b.p[k])*.5);
    const bay=q.bay??(e.service==='parking_aisle'&&len>=6&&inside(mid,poly)?mid:null);
    const k=e.id+'|'+e.b.key+'|'+(bay?'1':'0');if(visited.has(k))continue;visited.add(k);
    todo.push({node:e.b,path:[...q.path,e],incoming:e,dist:q.dist+len,bay});
   }
  }
  return null;
 };
 const routeData=(res,reverse)=>{
  if(!res)return null;const ww=reverse?res.way.slice().reverse():res.way;
  return {approach:[res.terminal.a.p,res.terminal.b.p],approachGrade:res.terminal.grade,terminal:'osm:w'+res.terminal.id,ref:res.terminal.ref,geometry:[[ww[0].a.p,ww[0].b.p],...ww.slice(1).map(e=>[e.a.p,e.b.p])],
   segments:ww.map(e=>({road:'osm:w'+e.id,grade:e.grade,kind:e.kind,oneway:e.one}))};
 };
 for(const r of features){
  const t=r?.properties,p=r?.geometry?.coordinates,id=r?.geometry?.type==='Point'?nodeid(r):wayid(r);
  if(!id||!t||!clean(t)||!['services','rest_area'].includes(t.highway))continue;
  const point=r.geometry.type==='Point'&&pt(p)?xy(p):null;
  const poly=r.geometry.type==='Polygon'&&p.length===1&&p[0].length>=4&&p[0].length<=500&&p[0].every(pt)?p[0]:null;
  if(!point&&!poly)continue;
  const center=point??poly.slice(1).reduce((a,q)=>[a[0]+q[0]/(poly.length-1),a[1]+q[1]/(poly.length-1)],[0,0]);
  const centerOwned=belongs(center,tile);
  const CX=(center[0]+180)*N/360,CY=(1-Math.asinh(Math.tan(center[1]*Math.PI/180))/Math.PI)*N*.5;
  const DX=((CX-tile.x-.5+N/2)%N+N)%N-N/2;
  if(!centerOwned&&(Math.abs(DX)>.84||Math.abs(CY-tile.y-.5)>.84))continue;
  const insideKeys=new Set();
  for(const [k,v] of graph)if((poly?inside(v.p,poly):dist(v.p,point)<8.)&&[...v.in,...v.out].some(e=>e.kind==='service'))insideKeys.add(k);
  const access=starts.filter(e=>dist(e.b.p,center)<1000).map(e=>route(e,insideKeys,false)).filter(Boolean);
  const rejoin=ends.filter(e=>dist(e.a.p,center)<1000).map(e=>route(e,insideKeys,true)).filter(Boolean);
  const visits=[];
  if(poly&&name(t)){
   for(const ent of access)for(const ret of rejoin){
    const incoming=ent.way.at(-1),outgoing=ret.way.at(-1);
    if(!incoming||!outgoing||incoming.grade!==0||outgoing.grade!==0)continue;
    const finish=onsite(incoming.b,outgoing.a,poly,incoming,outgoing);
    if(!finish)continue;
    const edges=[ent.terminal,...ent.way,...finish.edges,...ret.way.slice().reverse(),ret.terminal];
    const found=edges.findIndex(e=>e.service==='parking_aisle'&&dist(e.a.p.map((p,k)=>(p+e.b.p[k])*.5),finish.bay)<.1);
    if(found<1||found>=edges.length-1||edges.length>200)continue;
    const path=edges.map(e=>[...e.a.p,e.grade]);path.push([...edges.at(-1).b.p,edges.at(-1).grade]);path.splice(found+1,0,[...finish.bay,0]);
    // Include the complete signed geometry and stop index. This is map evidence,
    // not a claim of live legal turning conditions, public hours or a free bay.
    const row={id:'osm:w'+id+':'+ent.terminal.id+':'+ret.terminal.id,name:name(t),geometry:path,bay:found+1,stop:finish.bay,
      sourceWay:edges[found].id,method:'mapped-parking-aisle-v1'};
    if(!visits.some(x=>x.id===row.id))visits.push(row);
    if(visits.length>=4)break;
   }
  }
  const enters=access.sort((a,b)=>a.way.length-b.way.length).slice(0,3).map(x=>routeData(x,false));
  const returns=rejoin.sort((a,b)=>a.way.length-b.way.length).slice(0,3).map(x=>routeData(x,true));
  const touches=[...enters,...returns].some(r=>r.geometry.some(seg=>seg.some(q=>belongs(q,tile))));
  // A facility's polygon may lie on one tile while its driveways lie in the
  // next. The neighbor emits only its own segments, never the whole route.
  if(!centerOwned&&!touches)continue;
  if(!name(t)&&!enters.length&&!returns.length)continue;
  grounds.push({nameEn:typeof t["name:en"]==="string"?name({name:t["name:en"]}):"",id:'osm:'+(point?'n':'w')+id,name:name(t),shape:[center],enters,returns,visits,knowledge:'mapped-connectivity-not-turn-clearance'});
 }
 return {tolls:tolls.slice(0,160),grounds:grounds.slice(0,8),laneCounts:counts};
}

// Street facilities differ from motorway rest areas. Require a surface lot,
// a signed access state, actual on-site aisle geometry and directed road links.
// Shared mapped node IDs, explicit vehicle exclusions and turn relations win.
export function urbanParkingCorridors(tile,features){
 const graph=new Map(),forbidden=new Set(),closed=new Set(),areas=[];
 const main=new Set(['primary','secondary','tertiary','unclassified','residential','living_street']);
 const permit=new Set(['yes','public','permissive','designated','customers']);
 const nd=(id,p)=>{if(!graph.has(id))graph.set(id,{id,p:xy(p),out:[],in:[]});return graph.get(id)};
 for(const f of features){
  const g=f?.geometry,t=f?.properties;if(!t||!clean(t))continue;
  const id=wayid(f);
  if(t.type==='restriction'&&Array.isArray(f.members)){
   const a=f.members.find(m=>m.role==='from'&&m.type==='way'),b=f.members.find(m=>m.role==='to'&&m.type==='way'),v=f.members.find(m=>m.role==='via');
   if(!a||!b||!v)continue;
   const x=String(t.restriction??t['restriction:motorcar']??'');
   if(v.type!=='node'||!x.startsWith('no_')||t['restriction:conditional']||t.except)closed.add(String(a.ref));
   else forbidden.add(String(a.ref)+'|'+String(b.ref)+'|'+String(v.ref));
  }else if(id&&g?.type==='Polygon'&&t.amenity==='parking'&&t.parking==='surface'&&
      permit.has(t.motorcar??t.motor_vehicle??t.vehicle??t.access)&&!denied(t)&&g.coordinates?.length===1){
   const poly=g.coordinates[0];if(!Array.isArray(poly)||poly.length<4||poly.length>180||!poly.every(pt))continue;
   const center=poly.slice(1).reduce((a,p)=>[a[0]+p[0]/(poly.length-1),a[1]+p[1]/(poly.length-1)],[0,0]);
   if(belongs(center,tile))areas.push({id,poly,center,t});
  }
 }
 if(!areas.length)return [];
 for(const f of features){
  const id=wayid(f),t=f?.properties,p=f?.geometry?.coordinates,ids=f?.nodeIds;
  if(!id||!t||!clean(t)||t['disused:highway']||t['construction:highway']||closed.has(id)||denied(t)||grade(t)!==0||f.geometry?.type!=='LineString'||
     !Array.isArray(ids)||ids.length!==p?.length||p.length<2||p.length>600||!p.every(pt)||
     (!main.has(t.highway)&&t.highway!=='service')||['drive-through','emergency_access'].includes(t.service)||
     t.area==='yes'||t.junction==='roundabout')continue;
  if(ids.some(x=>!/^-?\d{1,16}$/.test(String(x))))continue;
  const raw=t.oneway??'no';if(!['yes','no','-1','1','true','false'].includes(raw))continue;
  const d=raw==='-1'?-1:['yes','1','true'].includes(raw)?1:0;
  for(let i=1;i<p.length;i++){
   const a=nd(String(ids[i-1]),p[i-1]),b=nd(String(ids[i]),p[i]),len=dist(a.p,b.p);
   if(len<.2||len>300)continue;
   for(const [u,v] of (d===1?[[a,b]]:d===-1?[[b,a]]:[[a,b],[b,a]])){
    const e={a:u,b:v,id,len,main:main.has(t.highway),aisle:t.service==='parking_aisle'};
    u.out.push(e);v.in.push(e);
   }
  }
 }
 const allowed=(a,b)=>a.a.id!==b.b.id&&!forbidden.has(a.id+'|'+b.id+'|'+b.a.id);
 const result=[];
 for(const area of areas.slice(0,36)){
  const start=[];for(const node of graph.values()){
   if(dist(node.p,area.center)>170||!node.out.some(e=>!e.main))continue;
   for(const e of node.in)if(e.main&&node.out.some(q=>!q.main&&allowed(e,q)))start.push(e);
  }
  let best=null;
  for(const begin of start.slice(0,45)){
   const todo=[{edges:[begin],node:begin.b,bay:null,d:0}],seen=new Set();
   for(let i=0;i<todo.length&&i<1100;i++){
    const q=todo[i],last=q.edges.at(-1);
    if(q.d>330||q.edges.length>64)continue;
    for(const e of q.node.out){
     if(!allowed(last,e)||dist(e.b.p,area.center)>235)continue;
     if(e.main){
      if(q.bay&&q.edges.length>=3&&e.b.id!==begin.a.id&&(!best||q.d<best.d))best={...q,edges:[...q.edges,e]};
      continue;
     }
     if(q.edges.some(p=>p.a.id===e.b.id))continue;
     const mid=e.a.p.map((v,k)=>(v+e.b.p[k])*.5),bay=q.bay??(e.aisle&&e.len>=6&&inside(mid,area.poly)?{point:mid,index:q.edges.length,way:e.id}:null);
     const key=e.id+'|'+e.b.id+'|'+(bay?'1':'0');
     if(seen.has(key))continue;seen.add(key);
     todo.push({edges:[...q.edges,e],node:e.b,bay,d:q.d+e.len});
    }
   }
  }
  if(!best)continue;
  const e=best.edges,b=best.bay,cap=area.t.motorcar??area.t.motor_vehicle??area.t.vehicle??area.t.access;
  const n=name(area.t)||name({name:area.t.operator})||'Mapped surface parking',title=cap==='customers'?(n+' (customer parking)').slice(0,72):n;
  const path=e.map(x=>[...x.a.p,0]);path.push([...e.at(-1).b.p,0]);path.splice(b.index+1,0,[...b.point,0]);
  result.push({id:'osm:w'+area.id,name:title,nameEn:'',shape:[area.center],enters:[],returns:[],visits:[{id:'osm:w'+area.id+':'+e[0].id+':'+e.at(-1).id,name:title,
    geometry:path,bay:b.index+1,stop:b.point,sourceWay:b.way,method:'mapped-parking-aisle-v1'}],knowledge:'mapped-connectivity-not-turn-clearance'});
  if(result.length>=5)break;
 }
 return result;
}


