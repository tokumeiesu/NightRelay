import {approachPaint} from './approach-paint.mjs';
import {trafficJurisdiction} from './traffic-lanes.mjs';
const clean=s=>typeof s==='string'?s.replace(/[\u0000-\u001f\u007f-\u009f\u202a-\u202e\u2066-\u2069]/g,'').trim().slice(0,56):'';
const pt=p=>Array.isArray(p)&&Number.isFinite(p[0])&&Number.isFinite(p[1])&&Math.abs(p[0])<=180&&Math.abs(p[1])<85;
const key=p=>p.slice(0,2).map(x=>Math.round(x*1e7)).join(':');
const inside=(p,b)=>pt(p)&&p[0]>=b[0]&&p[0]<b[2]&&p[1]>b[1]&&p[1]<=b[3];
const bearing=(a,b)=>(360+Math.atan2((b[0]-a[0])*Math.cos(a[1]*Math.PI/180),b[1]-a[1])*180/Math.PI)%360;
const motor=/^(primary|secondary|tertiary|unclassified|residential|service|living_street|trunk|motorway)(_link)?$/;
const codes=new Map([
 ['JP:327-A','oneway'],['JP:316','parking-ban'],['JP:317','parking-ban'],['JP:407-A','crosswalk'],['JP:407-B','crosswalk'],
 ['US:R6-1','oneway'],['US:R7-1','parking-ban'],['US:W11-2','crosswalk'],['US:W11-1','cycle'],['US:W10-1','rail'],
 ['DE:220','oneway'],['DE:283','parking-ban'],['DE:286','parking-ban'],['DE:350','crosswalk'],['DE:314','parking'],['DE:237','cycle'],
 ['GB:667','parking'],['GB:955','cycle'],['GB:652','oneway'],['PARKING','parking'],['NO_PARKING','parking-ban'],
 ['PEDESTRIAN_CROSSING','crosswalk'],['SCHOOL','school'],['BUMP','bump']
]);
function category(p){
 if(p.amenity==='telephone')return 'street:phone';
 if(p.amenity==='post_box')return 'street:post';
 if(p.amenity==='vending_machine')return 'street:vend';
 if(p.amenity==='fast_food')return 'retail:fast';
 if(['restaurant','cafe','food_court','ice_cream'].includes(p.amenity))return 'retail:food';
 if(p.amenity==='pharmacy'||['chemist','drugstore','pharmacy'].includes(p.shop))return 'retail:drug';
 if(['convenience','kiosk'].includes(p.shop))return 'retail:mart';
 if(['supermarket','grocery','greengrocer','department_store','wholesale'].includes(p.shop))return 'retail:market';
 if(['doityourself','hardware','garden_centre','building_materials'].includes(p.shop))return 'retail:home';
 if(['bakery','pastry','coffee','confectionery'].includes(p.shop))return 'retail:bakery';
 if(['books','clothes','shoes','electronics','sports','florist','mobile_phone','furniture'].includes(p.shop))return 'retail:'+p.shop;
 return '';
}
export function highStreet(features,box,region,fixtures,paint=[]){
 const rows=[],seen=new Set(),incoming=new Map(),targets=new Set();
 const code=(t,p)=>clean(t['addr:country']||t['is_in:country_code']||region||trafficJurisdiction(p)?.code).toUpperCase().slice(0,2);
 const junctions=new Map(),roads=[];
 const metric=(a,b)=>Math.hypot((b[0]-a[0])*Math.cos(a[1]*Math.PI/180),b[1]-a[1])*111195;
 const nodeKey=(f,i)=>f.nodeIds?.[i]?'n'+f.nodeIds[i]:key(f.geometry.coordinates[i]);
 const signRows=new Map(fixtures.filter(r=>r.kind==='sign').map(r=>[key(r.shape[0]),r]));
 const valid=t=>t&&(!t.layer||+t.layer===0)&&(!t.level||+t.level===0)&&!t.disused&&!t.construction&&t.access!=='private'&&t.access!=='no'&&t.location!=='underground'&&t.indoor!=='yes'&&(!t.tunnel||t.tunnel==='no')&&(!t.bridge||t.bridge==='no');
 const add=(id,p,t,use,label,attrs={})=>{
  if(!inside(p,box)||seen.has(id)||rows.length>=3600)return;
  seen.add(id);
  const country=code(t,p),side=t.driving_side??(['JP','GB','IE','AU','NZ','IN','TH','SG','ZA','HK','MY','ID'].includes(country)?'left':trafficJurisdiction(p)?.side??'right');
  rows.push({id,kind:'guide-board',use,shape:[p.slice(0,2)],grade:0,bearing:0,color:'blue',label,country,side,...attrs});
 };
 for(const f of features){
  const p=f?.geometry?.coordinates,t=f?.properties;
  if(valid(t)&&pt(p)&&(t.traffic_sign||t.highway==='stop'||t.highway==='give_way'))targets.add(key(p));
 }
 for(const f of features){
  const p=f?.geometry?.coordinates,t=f?.properties;
  if(!valid(t)||!motor.test(t.highway)||f.geometry?.type!=='LineString'||!Array.isArray(p)||p.length<2||!p.every(pt))continue;
  const one=t.oneway==='-1'?-1:['yes','1','true'].includes(String(t.oneway))||t.highway==='motorway'&&t.oneway==null?1:0;
  roads.push({f,p,one});
  for(let i=0;i<p.length;i++){
   const n=nodeKey(f,i);
   if(!junctions.has(n))junctions.set(n,{degree:0,ways:[]});
   const node=junctions.get(n);
   node.degree+=(i===0||i===p.length-1)?1:2;
   if(i===0||i===p.length-1)node.ways.push({t,i,one,enter:i===0?-1:1});
   const k=key(p[i]);if(!targets.has(k))continue;
   if(!incoming.has(k))incoming.set(k,[]);
   for(const dir of [1,-1])if(p[i-dir]&&(!one||dir===one))
    incoming.get(k).push({dir,f,i,bearing:bearing(p[i],p[i-dir]),priority:!!one||i===0||i===p.length-1,ref:f.nodeIds?.[i]});
  }
 }
 approachPaint({roads,features,box,marks:paint,add,bearing,metric,
  trafficSide:(t,p)=>t.driving_side??(['JP','GB','IE','AU','NZ','IN','TH','SG','ZA','HK','MY','ID'].includes(code(t,p))?'left':trafficJurisdiction(p)?.side??'right')});
 // A changed limit on a continuous way can provide a missing post.
 // Only compare a simple two-arm continuation with unambiguous units.
 const speeds=new Set();
 for(const {f,p,one} of roads){
  const t=f.properties;
  const parseLimit=s=>/^([1-9]\d{0,2})(?:\s*(mph|km\/h))?$/i.exec(String(s??'').trim());
  const speed=parseLimit(t.maxspeed);
  if(!speed||+speed[1]<5||+speed[1]>160||t['maxspeed:conditional']||t['maxspeed:forward']||t['maxspeed:backward'])continue;
  for(const dir of [1,-1]){
   if(one&&one!==dir)continue;
   const i=dir===1?0:p.length-1,j=nodeKey(f,i),node=junctions.get(j);
   if(!node||node.degree!==2||node.ways.length!==2||targets.has(key(p[i])))continue;
   const prev=node.ways.find(r=>r.t!==t&&r.t.highway===t.highway&&(!r.one||r.one===r.enter));
   const before=parseLimit(prev?.t.maxspeed);
   if(!before||before[1]===speed[1]||before[2]!==speed[2]||prev.t['maxspeed:conditional'])continue;
   const a=p[i],b=p[i+dir],span=metric(a,b);if(span<7)continue;
   const at=a.slice(0,2).map((v,k)=>v+(b[k]-v)*4.5/span);
   const country=code(t,at),mph=country==='US'||country==='GB';
   if(!country||mph!==((speed[2]??'').toLowerCase()==='mph')||!inside(at,box)||speeds.has(j+dir))continue;
   speeds.add(j+dir);
   rows.push({id:'limit:'+f.id+':'+dir,kind:'sign',type:country==='US'?'speed-us':'speed-round',
    speed:+speed[1],country,shape:[at],bearing:bearing(b,a),side:trafficJurisdiction(at)?.side??(['JP','GB','AU','NZ','IN'].includes(country)?'left':'right'),limitPost:true});
  }
 }
 for(const f of features){
  const g=f?.geometry,t=f?.properties;
  if(!g||!valid(t))continue;
  let p=g.coordinates;
  const use=category(t);
  if(g.type==='Polygon'&&use&&p?.[0]?.length>=4&&p[0].every(pt)){
   const ring=p[0].slice(0,-1);p=[0,1].map(i=>ring.reduce((s,v)=>s+v[i],0)/ring.length);
  }else if(g.type!=='Point')continue;
  if(!inside(p,box))continue;
  const id='map:'+clean(String(f.id??key(p))),country=code(t,p);
  if(use){
   const name=clean(t.name)||clean(t.brand)||clean(t.operator);
   if(name||!use.startsWith('retail:'))add(id+':poi',p,t,use,name||use.split(':')[1],{secondary:clean(t.brand),route:clean(t.vending??t.booth??t.post_box_type??t.cuisine??t.shop)});
  }
  if(!targets.has(key(p)))continue;
  const direction=t['traffic_sign:direction']??t.direction;
  let arr=(incoming.get(key(p))??[]).filter(r=>!r.ref||String(r.ref)===String(f.id).replace(/^node[/:]?|^n/,''));
  if(direction==='forward'||direction==='backward')arr=arr.filter(a=>a.dir===(direction==='forward'?1:-1));
  if(arr.length>1&&t.stop!=='all'&&direction==null){
   // Look for the approach leading to the nearest connected junction
   // instead of choosing between the two directions of a two-way street.
   for(const arm of arr){
    const line=arm.f.geometry.coordinates;let at=arm.i,d=0;
    arm.next=Infinity;
    for(let i=0;i<24&&line[at+arm.dir];i++){
     d+=metric(line[at],line[at+arm.dir]);at+=arm.dir;
     if(d>55.)break;
     if(junctions.get(nodeKey(arm.f,at))?.degree>=3){arm.next=d;break;}
    }
   }
   arr.sort((a,b)=>a.next-b.next);
   if(arr[0].next+4.<arr[1].next)arr=arr.slice(0,1);
  }
  const raw=clean(t.traffic_sign).toUpperCase().split(';')[0];
  const existing=signRows.get(key(p));
  const aimed=Number.isFinite(existing?.bearing)?existing.bearing:arr.length===1?arr[0].bearing:null;
  const profile={country,side:['JP','GB','IE','AU','NZ','IN','TH','MY','SG','ZA','ID'].includes(country)?'left':trafficJurisdiction(p)?.side??'right'};
  const intent=codes.get(raw)||(/^(stop|give_way)$/.test(t.highway)?t.highway==='stop'?'stop':'yield':'');
  if(existing){
   Object.assign(existing,profile);
   if(aimed!=null)existing.bearing=aimed;
   if(existing.type==='generic'&&intent)existing.type=intent;
   if(existing.type==='stop')existing.type=country==='JP'?'stop-jp-b':country==='US'||country==='CA'?'stop-us':'stop';
   continue;
  }
  if(!intent)continue;
  // A stop on a two-way road with no direction is a single roadside
  // control. Never assert both directions unless it is an all-way stop.
  const sides=aimed!=null?[aimed]:t.stop==='all'?arr.map(a=>a.bearing):arr.filter(a=>a.priority).map(a=>a.bearing);
  for(const [i,angle] of [...new Set(sides)].slice(0,6).entries()){
   const type=intent==='stop'?(country==='JP'?'stop-jp-b':['US','CA'].includes(country)?'stop-us':'stop'):intent;
   rows.push({id:id+':control:'+i,kind:'sign',type,shape:[p.slice(0,2)],bearing:angle,...profile,control:true});
  }
 }
 return rows;
}
