import {signs,variants} from './jp-sign-sheets.mjs';
import {trafficJurisdiction} from './traffic-lanes.mjs';

const text=s=>String(s??'').normalize('NFKC').replace(/[\x00-\x1f\x7f-\x9f\u202a-\u202e\u2066-\u2069]/g,'').trim().slice(0,60);
const point=p=>Array.isArray(p)&&Number.isFinite(p[0])&&Number.isFinite(p[1])&&Math.abs(p[1])<85.06&&Math.abs(p[0])<=180;
const tagKey=p=>Math.round(p[0]*1e7)+'/'+Math.round(p[1]*1e7);
const az=(a,b)=>(360+Math.atan2((b[0]-a[0])*Math.cos(a[1]*Math.PI/180),b[1]-a[1])*180/Math.PI)%360;
const angle=(a,b)=>(b-a+540)%360-180;
const length=(a,b)=>111195*Math.hypot((b[0]-a[0])*Math.cos(a[1]*Math.PI/180),b[1]-a[1]);
const normalize=s=>text(s).toUpperCase().replace(/^JP:/,'').replace(/[‐‑–−の]/g,'-');
const exactAliases=new Map(Object.entries({
 '201-B':'201-B.R','207':'207-B','310-2':'310-2','314-2':'314','327-7-A':'327-7.A','327-7-B':'327-7.STRAIGHT',
 '327-7-C':'327-7.LEFT','327-7-D':'327-7.RIGHT','329':'329-B','330':'330-B','406-2':'406-2','407':'407-A',
 '118-3':'118-3.E1','119':'119-A','120':'120-A','326':'326-B','327-4':'327-4','502':'502.8-20',
 'NO_ENTRY':'303','STOP':'330-B','BUMP':'209-3','SCHOOL':'208','CROSSING':'407-A','PEDESTRIAN_CROSSING':'407-A',
 'STOP-LINE-SIGN-JP':'406-2','STOP-JP-B':'330-B','SLOW-JP-B':'329-B','NO-ENTRY':'303','PARKING':'403',
 'CROSSWALK':'407-A','RAIL':'207-B','CYCLE':'325-2','SLOW':'329-B'
}));
const defaults={'201-B':'R','202':'R','203':'R','204':'R','205':'R','206':'R','209-2':'L','210':'L','211':'L',
 '311-D':'R','311-F':'DL','326-A':'L','326-2-A':'L'};
const pictograms={'bus':'BUS','psv':'BUS','taxi':'TAXI','hgv':'HGV','goods':'HGV','truck':'HGV','bus;taxi':'BUS-TAXI'};
const specialHeaders={'103':'入口','104':'入口','107':'本線','109':'出口','110':'出口','111':'出口','112':'出口',
 '113':'出口','114':'','115':'料金所','116':'P','117':'P','118':'','119':'','120':'まわり道',
 'SMART':'ETC専用','FREE':'無料区間','TOLL':'有料区間','RADIO':'道路情報ラジオ','RAIN':'','EXIT':'出口'};
function plateFor(raw,t,extra=false){
 const m=normalize(raw).match(/^([A-Z0-9._:-]+)(?:\[(.{1,35})\])?$/);if(!m)return;
 let k=m[1],arg=text(m[2]);
 const shape=normalize(t['traffic_sign:variant']||t['traffic_sign:orientation']).replace(/^LEFT$/,'L').replace(/^RIGHT$/,'R');
 if(!extra&&shape&&signs.has(k+'.'+shape))k+='.'+shape;
 if(arg&&signs.has(k+'.'+arg))k+='.'+arg;
 if(defaults[k])k+='.'+defaults[k];
 const field={'323':'maxspeed','324':'minspeed','320':'maxweight','321':'maxheight','322':'maxwidth','212-3':'incline','212-4':'incline'}[k];
 if(field){
  const value=arg||text(t[field]),v=value.match(/^[+-]?(\d{1,3}(?:\.\d{1,2})?)\s*(?:M|T|KM\/H|%)?$/i);
  if(!v||Number(v[1])<=0||Number(v[1])>200)return;
  const n=Number(v[1]),unit=k==='320'?'t':['321','322'].includes(k)?'m':field==='incline'?'%':'';
  const match=signs.get(k+'.'+n);
  if(match)return {key:match.key,face:match.face};
  return {key:k,legend:n+unit,layout:'limit'};
 }
 if(k==='315'||k==='316'){
  const hours=arg||text(t.opening_hours);
  if(!/^(08|8)(:00)?-20(:00)?$/.test(hours))return {key:k,layout:'parking',legend:hours.slice(0,11)};
  k+='.8-20';
 }
 if(k==='327'||k==='503-B'){
  const type=pictograms[String(arg||t.vehicle||t['traffic_sign:vehicle']).toLowerCase()];
  if(!type)return;
  k+='.'+type;
 }
 if(k==='501'||k==='502'||k==='503-A'||k==='503-C'||k==='510'||k==='510-2'||k==='512'){
  const legend=arg||text(t['traffic_sign:description']||t.inscription);
  if(!legend)return;
  const fixed={'8-20':'502.8-20','通学路':'508','市内全域':'501.CITY','区内全域':'501.WARD','この先100m':'501.AHEAD100','ここから50m':'501.FROM50',
  '大貨':'503-A.HGV','原付を除く':'503-A.EXCEPT-MOPED','路肩弱し':'510.SHOULDER','歩行者横断多し':'510.PEOPLE','対向車多し':'510.ONCOMING','騒音防止区間':'510.NOISE','積3t':'503-C.3'}[legend.replace(/\s/g,'')];
  if(!fixed)return {key:k,layout:'supplement',legend};
  k=fixed;
 }
 if(!signs.has(k))k=exactAliases.get(k)||variants.get(k)?.[0]?.key||k;
 const plate=signs.get(k);if(!plate)return;
 if(plate.sample){
  const root=k.split(/[.-]/)[0],route=text(t['destination:ref']||t.ref);
  const legend=text(arg||t.destination||t['name:ja']||t.name||t.inscription||route||t.distance);
  // Do not transfer a sample town, distance, speed or exit to an arbitrary site.
  // A static face with a changing legend is allowed only for a matching full
  // inscription (or an explicit exact-face override in a local map source).
  if(t['nightrelay:face']!==plate.key&&!(text(t.inscription)===plate.sample&&/^11[89]-/.test(k))){
   if(!legend)return;
   const style=root==='118'?'shield':/^(101|102|114|119)$/.test(root)?'name':root==='RAIN'?'message':'guide';
   return {key:k,layout:style,legend,translation:text(t['destination:en']||t['name:en']),route,
     sub:text(t['destination:distance']||t.distance||t['junction:ref']||specialHeaders[root]),tone:!/^10[12]-A/.test(k)&&(/^(10[34]|106-[BC]|107|108-2-[CDE]|109|11[0-3]|114-C|115|116|117-2|118-3|119-D|102-B|SMART|FREE|TOLL|RADIO|EXIT)/.test(k))?'green':'blue',
     direction:text(t['destination:direction']||t['traffic_sign:arrow'])};
  }
 }
 return {key:plate.key,face:plate.face};
}
export function japanPlates(t,raw=t.traffic_sign,withSupplements=true){
 const extra=withSupplements?[t['traffic_sign:2'],t['traffic_sign:3'],t['traffic_sign:supplementary'],t['traffic_sign:additional']].filter(v=>typeof v==='string'&&v.length<100):[];
 const parts=String(withSupplements&&t['nightrelay:face']||[raw,...extra].filter(Boolean).join(',')).normalize('NFKC').slice(0,240).split(/[,;+](?![^\[]*\])/).slice(0,6);
 const result=[],used=new Set();
 for(const entry of parts){
  const p=plateFor(entry,t,result.length>0);if(!p||used.has(p.key))continue;
  used.add(p.key);result.push(p);if(result.length===3)break;
 }
 return result;
}
function facilityPlate(t){
 if(t.access==='no'||t.access==='private'||t.disused==='yes'||t.indoor==='yes'||t.location==='underground'||t.construction)return;
 if(t.highway==='emergency_bay')return '116-6';
 if(t.highway==='passing_place')return '116-5.BLUE';
 if(t.emergency==='phone')return '116-4';
 if(t.amenity==='parking_entrance'||t.amenity==='parking')return '117-A';
 if(t.amenity==='toilets')return '126-C';
 if(t.highway==='elevator')return '121-C';
 if(t.highway==='bus_stop')return '124-C';
 if(t.railway==='tram_stop')return '125-C';
 if(t.highway==='services'||t.highway==='rest_area')return t.name?'116-3-A':'117-A';
}
function facilityReach(k){
 return k==='116-4'||k==='116-5.BLUE'||k==='116-6'?13:k==='116-3-A'?55:23;
}
// A point recorded at a support post or a facility door often has no
// shared road node. Find an actual approach, respecting carriageway direction.
function approachLocator(ways,scale,inside){
 const bank=new Map(),dx=scale,dy=111195;
 const xy=p=>[p[0]*dx,p[1]*dy];
 let total=0;
 for(const {l,one,t} of ways)for(let i=1;i<l.length&&total<100000;i++){
  const a=xy(l[i-1]),b=xy(l[i]),vx=b[0]-a[0],vy=b[1]-a[1],len=Math.hypot(vx,vy);
  if(len<.4||len>3400)continue;
  const edge={a,b,vx,vy,len,one,t};
  let before='';
  for(let j=0,n=Math.ceil(len/16);j<=n;j++){
   const x=Math.floor((a[0]+vx*j/n)/32),y=Math.floor((a[1]+vy*j/n)/32),key=x+':'+y;
   if(key===before)continue;before=key;
   if(!bank.has(key))bank.set(key,[]);
   bank.get(key).push(edge);total++;
  }
 }
 return (p,max,travel=0)=>{
  const [x,y]=xy(p),qx=Math.floor(x/32),qy=Math.floor(y/32),r=Math.ceil((max+10)/32);
  let best;
  for(let i=qx-r;i<=qx+r;i++)for(let j=qy-r;j<=qy+r;j++)for(const edge of bank.get(i+':'+j)??[]){
   const {a,vx,vy,len,one}=edge;
   const f=Math.min(1,Math.max(0,((x-a[0])*vx+(y-a[1])*vy)/(len*len)));
   const cx=a[0]+f*vx,cy=a[1]+f*vy,gap=Math.hypot(cx-x,cy-y);
   if(gap>max||best&&gap>=best.gap)continue;
   const dir=travel||one||(vx*(y-cy)-vy*(x-cx)>=0?1:-1);
   const at=[cx/dx,cy/dy];if(!inside(at))continue;
   best={at,gap,t:edge.t,heading:(360+Math.atan2(-dir*vx,-dir*vy)*180/Math.PI)%360};
  }
  return best;
 };
}
function approach(line,i,dir,back){
 for(let j=i;point(line[j-dir])&&Math.abs(j-i)<=50;j-=dir){
  const a=line[j],b=line[j-dir],d=length(a,b);
  if(d<.25)continue;
  if(back>d){back-=d;continue;}
  return {pos:a.slice(0,2).map((v,k)=>v+(b[k]-v)*back/d),bearing:az(a,b)};
 }
}
// Exact posts win. Missing warning posts are tied to geometric or mapped events on
// that specific approach, never to a random interval or a list of sample towns.
export function placeJapanSigns(features,box,region,rows){
 const inside=p=>point(p)&&p[0]>=box[0]&&p[0]<box[2]&&p[1]>box[1]&&p[1]<=box[3];
 const local=(p,t)=>/^JP:/i.test(t.traffic_sign||t['traffic_sign:forward']||t['traffic_sign:backward'])||String(t['addr:country']||region||trafficJurisdiction(p)?.code).toUpperCase()==='JP';
 const anchors=new Map(),ways=[],nodes=new Map(),occupied=new Map(),added=[];
 const xScale=111195*Math.cos((box[3]+box[1])*Math.PI/360);
 const cell=p=>[Math.floor(p[0]*xScale/18),Math.floor(p[1]*111195/18)];
 const lineGrades=new Map();
 const grade=t=>{
  const n=Number(t?.layer);
  if(Number.isInteger(n)&&n>=-5&&n<=5&&n!==0)return n;
  return t?.bridge&&!['no','false','0'].includes(t.bridge)?1:0;
 };
 const identity=p=>p.key+(p.legend?'['+p.legend+']':'');
 const family=p=>p.key.split('.')[0];
 const combinable=p=>/^(30[1-9]|31[0-69]|32[0-4]|331|332)$/.test(family(p));
 function samePole(p,c){
  if(!Number.isFinite(c.bearing)||!c.plates.every(combinable))return false;
  const [x,y]=cell(p);
  for(let u=x-1;u<=x+1;u++)for(let v=y-1;v<=y+1;v++)
   for(const other of occupied.get(u+'/'+v)??[]){
    const row=other.row;
    if(!row||row.kind!=='sign'||!row.plates?.length||!row.plates.every(combinable)||
       other.layer!==c.layer||!Number.isFinite(other.dir)||Math.abs(angle(other.dir,c.bearing))>13)continue;
    const related=row.id.split(/:forward:|:backward:/)[0]===c.id.split(/:forward:|:backward:/)[0];
    if(length(other.p,p)>(related?3.3:.9))continue;
    const fresh=c.plates.filter(a=>!row.plates.some(b=>identity(a)===identity(b)));
    if(!fresh.length)return true;
    if(fresh.some(a=>row.plates.some(b=>family(a)===family(b)))||fresh.length+row.plates.length>3)continue;
    if([...row.plates,...fresh].some(a=>family(a)==='315')&&[...row.plates,...fresh].some(a=>family(a)==='316'))continue;
    row.plates.push(...fresh);
    return true;
   }
  return false;
 }
 function reserve(p,dir,k,space,force=false,layer=0,row=null){
  const [x,y]=cell(p);
  if(!force)for(let u=x-2;u<=x+2;u++)for(let v=y-2;v<=y+2;v++)for(const other of occupied.get(u+'/'+v)??[]){
   if(other.layer!==layer)continue;
   if(Number.isFinite(dir)&&Number.isFinite(other.dir)&&Math.abs(angle(dir,other.dir))>48)continue;
   const duplicate=other.k===k||other.row?.plates?.some(a=>identity(a)===k);
   // A different explicitly surveyed sign may share a signal location.
   // The scene solver will put its support on the free shoulder.
   if(!duplicate&&row?.priority===0)continue;
   if(length(p,other.p)<(duplicate?Math.max(space,row?.priority===0?2.6:31):space))return false;
  }
  const c=x+'/'+y;if(!occupied.has(c))occupied.set(c,[]);
  occupied.get(c).push({p,dir,k,layer,row});return true;
 }
 for(const f of features){
  const t=f?.properties??{},l=f?.geometry?.coordinates;
  if(f?.geometry?.type==='Point'&&point(l)&&inside(l)){
   if(t.traffic_calming||t.traffic_sign||t['traffic_sign:forward']||t['traffic_sign:backward']||t.highway||t.railway||t.amenity||t.hazard||t.emergency||t['nightrelay:face']){
    const before=anchors.get(tagKey(l));
    if(!before||t.traffic_sign||t['nightrelay:face']||(!before.t.traffic_sign&&!before.t['nightrelay:face']))anchors.set(tagKey(l),{p:l,t:{...before?.t,...t},f});
   }
   continue;
  }
  if(f?.geometry?.type!=='LineString'||!Array.isArray(l)||l.length<2||l.length>4096||!l.every(point)||!local(l[0],t)||
     !/^(primary|secondary|tertiary|trunk|motorway|unclassified|residential|living_street|road|service)(_link)?$/.test(t.highway)||
     (t.layer&&Number(t.layer)!==0&&(!t.bridge||t.bridge==='no'))||t.tunnel&&t.tunnel!=='no'||
     t.access==='private'||t.access==='no'||t.service==='parking_aisle'||t.service==='driveway')continue;
  const one=t.oneway==='-1'?-1:['1','yes','true'].includes(t.oneway)||t.highway==='motorway'||t.junction==='roundabout'?1:0;
  const way={f,t,l,one};ways.push(way);lineGrades.set(l,grade(t));
  for(let i=0;i<l.length;i++){
   const key=tagKey(l[i]);if(!nodes.has(key))nodes.set(key,[]);
   nodes.get(key).push({way,i});
  }
 }
 for(const row of rows){
  const p=row.shape?.[0];if(!point(p)||!['sign','guide-board','signal'].includes(row.kind)||/^paint:|^street:|^retail:/.test(row.use??''))continue;
  const source=anchors.get(tagKey(p)),t=source?.t??{};
  if(!local(p,t))continue;
  if(row.kind==='sign'){
   const plates=japanPlates(t,t.traffic_sign|| (row.type==='speed-round'?'JP:323['+row.speed+']':row.type));
   if(plates.length){row.plates=plates;row.country='JP';row.side='left';}
   if(source&&plates.length)source.used=true;
  }
  const connected=nodes.get(tagKey(p))??[];
  if(row.layer==null){
   if(t.layer!=null||t.bridge)row.layer=grade(t);
   else if(connected.length&&connected.every(x=>grade(x.way.t)===grade(connected[0].way.t)))row.layer=grade(connected[0].way.t);
  }
  reserve(p,row.bearing,row.plates?.length?identity(row.plates[0]):row.kind,0,true,Number(row.layer)||0,row);
 }
 // A sign may stand on the next OSM segment of the same road. Follow
 // continuous, direction-compatible approaches without cutting across a
 // parallel carriageway, a level change or a sharp turn at an intersection.
 function locate(line,index,dir,back,reverse=false){
  const fastSite=approach(line,index,dir,back);
  if(fastSite)return {...fastSite,layer:lineGrades.get(line)};
  let at=index,step=-dir,remaining=back,prev,tail;
  const visited=new Set();
  for(let links=0;links<14&&remaining>0;links++){
   let walk=0;
   while(point(line[at+step])&&walk++<80){
    const a=line[at],b=line[at+step],d=length(a,b);
    at+=step;
    if(d<.08)continue;
    prev=az(a,b);
    if(remaining<=d)return {pos:a.slice(0,2).map((x,k)=>x+(b[k]-x)*remaining/d),bearing:prev,layer:lineGrades.get(line)};
    remaining-=d;
    if(back-remaining>Math.min(9,back*.42))tail={pos:b.slice(0,2),bearing:prev,layer:lineGrades.get(line)};
   }
   if(!Number.isFinite(prev)||!point(line[at]))break;
   const key=tagKey(line[at]);if(visited.has(key))break;visited.add(key);
   const list=nodes.get(key)??[],original=list.find(x=>x.way.l===line)?.way;
   if(!original)break;
   let best,second=Infinity;
   for(const {way,i} of list)for(const next of [1,-1]){
    if(way===original||!way.l[i+next]||way.one&&way.one!==(reverse?next:-next))continue;
    const delta=Math.abs(angle(prev,az(way.l[i],way.l[i+next])));
    const sameRoute=original.t.ref&&way.t.ref===original.t.ref||original.t.name&&way.t.name===original.t.name;
    if(delta>(sameRoute?53:29))continue;
    if(!sameRoute&&way.t.highway!==original.t.highway&&list.length>2)continue;
    if(grade(original.t)!==grade(way.t)&&!sameRoute)continue;
    const cost=delta+(sameRoute?0:13)+(way.t.highway===original.t.highway?0:6);
    if(!best||cost<best.cost){second=best?.cost??second;best={cost,way,i,next};}else second=Math.min(second,cost);
   }
   if(!best||second-best.cost<7)break;
   line=best.way.l;at=best.i;step=best.next;
  }
  return tail;
 }
 const candidates=[];
 function propose(id,p,bearing,plates,priority,basis,layer){
  if(!inside(p)||!plates.length||(!Number.isFinite(bearing)&&basis!=='mapped-point')||candidates.length>=5400)return;
  // Do not discard a long inscription by exceeding the 160-char runtime id.
  const key=String(id).replace(/[\r\n]/g,'').slice(0,118);
  const suffix=String(id).length>118?':'+plates.map(a=>a.key).join(',').slice(0,34):'';
  candidates.push({id:'jp:'+key+suffix,kind:'sign',type:'jp-face',country:'JP',side:'left',
   shape:[p.slice(0,2)],bearing,plates,priority,basis,layer,control:priority===0});
 }
 // Only a complete mapped lane group qualifies for an information
 // panel. Its left-to-right masks are the same ones sent to the paint pass.
 for(const r of rows){
  if(r.use!=='paint:turn'||r.method!=='turn:lanes'||!point(r.shape?.[0])||
     !local(r.shape[0],r)||!Number.isFinite(r.bearing)||!/^[1-7]{2,6}$/.test(r.label??'')||
     /^2+$/.test(r.label)||new Set(r.label).size<2)continue;
  const plates=r.label==='324'?japanPlates({},'327-7.A'):
    [{key:'327-7.LANES',layout:'lanes',legend:r.label}];
  propose('lane-panel:'+r.id,r.shape[0],r.bearing,plates,3,'mapped-turn-lanes',Number(r.grade)||0);
 }
 const nearest=approachLocator(ways,xScale,inside);
 for(const a of anchors.values()){
  if(a.used||!local(a.p,a.t))continue;
  const n=nodes.get(tagKey(a.p))??[],t=a.t;
  let id=t['nightrelay:face']||t.traffic_sign||t['traffic_sign:forward']||t['traffic_sign:backward'];
  const attached=!!id;
  if(!id)id=facilityPlate(t);
  if(!id&&t.highway==='milestone'&&t.ref)id=/^[EC]\d/i.test(t.ref)?'118-3':'118-A';
  if(!id)continue;
  const plates=japanPlates(t,id);
  const d=t['traffic_sign:direction']??t.direction??(t['traffic_sign:forward']?'forward':t['traffic_sign:backward']?'backward':'');
  const travel=d==='forward'?1:d==='backward'?-1:0;
  let aim=/^\d{1,3}(\.\d+)?$/.test(d??'')?Number(d)%360:undefined;
  if(aim===undefined)for(const {way,i} of n){
   const direction=travel||way.one||1;
   const q=way.l[i-direction],other=way.l[i+direction];
   if(q&&length(a.p,q)>.25){aim=az(a.p,q);break;}
   if(other&&length(a.p,other)>.25){aim=az(other,a.p);break;}
  }
  const nearby=nearest(a.p,attached?19:facilityReach(id),travel);
  if(!Number.isFinite(aim)&&nearby)aim=nearby.heading;
  const site=nearby&&(nearby.gap>6||!attached)?nearby.at:a.p;
  const level=grade(t.layer!=null||t.bridge?t:(n.length===1?n[0].way.t:nearby?.t));
  if(attached||nearby)propose('post:'+a.f.id,site,aim,plates,attached?0:3,attached?'mapped-point':'signed-facility',level);
  if(t['traffic_sign:forward']&&t['traffic_sign:backward']&&Number.isFinite(aim))
   propose('post:'+a.f.id+':back',site,(aim+180)%360,japanPlates(t,t['traffic_sign:backward']),0,'mapped-point',level);
 }
 for(const {l,t,one,f} of ways){
  const fast=/^(motorway|trunk)/.test(t.highway),main=fast||/^(primary|secondary|tertiary)/.test(t.highway);
  for(const dir of [1,-1]){
   if(one&&one!==dir)continue;
   const direction=dir>0?'forward':'backward',start=dir>0?0:l.length-1;
   function post(i,back,raw,priority,attrs=t,basis='road-geometry'){
    const site=locate(l,i,dir,back);if(!site)return;
    propose(f.id+':'+direction+':'+i+':'+raw,site.pos,site.bearing,japanPlates(attrs,raw,priority===0),priority,basis,site.layer??grade(t));
   }
   function along(at,raw,priority,attrs=t){
    const site=locate(l,start,-dir,at,true);if(site)propose(f.id+':'+direction+':start:'+Math.round(at)+':'+raw,site.pos,(site.bearing+180)%360,japanPlates(attrs,raw,priority===0),priority,'mapped-way',site.layer??grade(t));
   }
   const explicit=t['traffic_sign:'+direction]??((one||dir>0)?t.traffic_sign:null);
   const explicitKeys=new Set(explicit?japanPlates(t,explicit).map(family):[]);
   if(explicit)along(3,explicit,0);
   const speed=String(t['maxspeed:'+direction]??t.maxspeed??'').trim();
   if(!explicitKeys.has('323')&&!t['maxspeed:conditional']&&!t['maxspeed:'+direction+':conditional']&&
      /^[1-9][0-9]{1,2}$/.test(speed)&&+speed<=130){
    const feeds=(nodes.get(tagKey(l[start]))??[]).filter(({way})=>way.f!==f&&
     (way.t.highway===t.highway||t.ref&&way.t.ref===t.ref||t.name&&way.t.name===t.name));
    const continued=feeds.some(({way})=>[way.t.maxspeed,way.t['maxspeed:forward'],way.t['maxspeed:backward']].includes(speed));
    if(!continued)along(main?12:7,'323['+speed+']',2,t);
   }
   // A one-way-only entrance has a prohibited reverse approach. Require a
   // connected non-private exit rather than signing every fragment of it.
   if(one&&!fast&&t.junction!=='roundabout'&&t.highway!=='service'){
    const end=dir>0?l.length-1:0;
    const near=nodes.get(tagKey(l[end]))??[];
    const next=near.some(({way,i})=>way.f!==f&&way.one&&way.l[i+way.one]&&
     Math.abs(angle(az(l[end-dir],l[end]),az(l[end],way.l[i+way.one])))<37);
    if(!next&&near.some(e=>e.way.f!==f)&&!t['oneway:conditional']){
     const where=locate(l,end,dir,2.2);
     if(where)propose(f.id+':reverse',where.pos,(where.bearing+180)%360,japanPlates(t,'303'),2,'one-way-end',where.layer??grade(t));
    }
   }
   if(!t['access:conditional']){
    for(const [tag,id] of [['maxheight','321'],['maxwidth','322'],['maxweight','320'],['minspeed','324']]){
     const v=t[tag+':'+direction]??t[tag];if(!v||explicitKeys.has(id)||t[tag+':conditional']||t[tag+':'+direction+':conditional'])continue;
     const before=nodes.get(tagKey(l[start]))??[];
     if(before.some(a=>a.way.f!==f&&a.way.t[tag]!==v))along(4,id+'['+v+']',1);
    }
    if(!explicitKeys.has('319')&&t.hazmat==='no'&&!t['hazmat:conditional']&&nodes.get(tagKey(l[start]))?.some(a=>a.way.f!==f&&a.way.t.hazmat!=='no'))along(5,'319',1);
   }
   if(!explicit&&one&&!fast&&t.highway!=='service'&&!t.junction&&!t['oneway:conditional']){
    const joins=nodes.get(tagKey(l[start]))??[];
    const entering=joins.filter(a=>a.way.f!==f);
    // Signed entrance of a one-way street, not every subdivision of it.
    if(entering.length&&entering.every(({way})=>!way.one)&&entering.some(({way})=>
       way.t.highway!=='service'&&grade(way.t)===grade(t)))along(4,'326-B',3);
   }
   if(!explicit&&main){
    const previous=(nodes.get(tagKey(l[start]))??[]).filter(a=>a.way.f!==f);
    const byLane='bus:lanes:'+direction,psv='psv:lanes:'+direction;
    const field=[byLane,psv,...(one?['bus:lanes','psv:lanes']:[])].find(k=>t[k]);
    if(field&&(field.startsWith('bus:')||Number(t['lanes:bus'])>0||t.busway==='lane')&&!t[field+':conditional']&&!t['bus:conditional']&&!t['psv:conditional']&&previous.length&&
       previous.every(({way})=>way.t[field]!==t[field])){
     const bus=String(t[field]).split('|');
     if(bus.length>1&&bus[0]==='designated'&&bus.slice(1).every(v=>v!=='designated'))along(7,'327-4',3);
    }
    const different=(field)=>previous.length&&previous.every(a=>a.way.t[field]!==t[field]);
    // Regulatory pictograms require a mapped change. Do not put a second
    // restriction on every short segment of a continuous regulation.
    const restrictions=[['hgv','305'],['bus','306'],['motorcycle','307'],['bicycle','309'],['motor_vehicle','310'],['foot','331']];
    if(previous.length&&!t['access:conditional']){
     const posted=restrictions.filter(([field])=>t[field]==='no'&&different(field)&&!t[field+':conditional']);
     if(posted.length)along(5.5,posted.slice(0,2).map(p=>p[1]).join(','),2);
    }
    if(t.overtaking==='no'&&different('overtaking')&&!t['overtaking:conditional'])along(10,'314,508-2',2);
    const curb=dir===1?'left':'right',restriction='parking:'+curb+':restriction';
    if(different(restriction)&&!t[restriction+':conditional']){
     if(t[restriction]==='no_stopping')along(11,'315',3);
     if(t[restriction]==='no_parking')along(11,'316',3);
    }
    const mode=t['parking:'+curb+':orientation'];
    if(mode&&different('parking:'+curb+':orientation')&&t['parking:'+curb]==='lane'){
     const sign={parallel:'327-11',perpendicular:'327-12',diagonal:'327-13'}[mode];if(sign)along(10,sign,3);
    }
    const slope=/^([+-]?\d{1,2}(?:\.\d+)?)%$/.exec(t.incline??'');
    if(slope&&Math.abs(+slope[1])>=6&&different('incline')){
     const s=dir*Number(slope[1]);along(3,(s>0?'212-3':'212-4')+'['+Math.abs(s)+']',3);
    }
    if(t.junction==='roundabout'&&different('junction'))along(2.5,'327-10',3);
    if(t.name&&different('name')&&length(l[0],l.at(-1))>175&&/通り|街道|道路|大通|バイパス/.test(t.name))
     along(32,fast?'119-D':'119-A',6,{name:t.name,'name:en':t['name:en'],ref:t.ref});
    const isEtc=t['payment:etc']==='only'||t['toll:payment']==='electronic_only';
    if(t.highway==='motorway_link'&&(t.destination||t['destination:ref'])&&isEtc)
     along(14,'SMART.EXIT',1,{...t,'destination:direction':'slight_left'});
    if(one&&t.toll&&!t['toll:conditional']&&previous.some(a=>a.way.t.toll&&a.way.t.toll!==t.toll)&&fast&&t.name)
     along(21,t.toll==='yes'?'TOLL':'FREE',3,t);
   }
   if(main&&t.ref&&length(l[0],l.at(-1))>32){
    const ref=text(t.ref).split(';')[0];
    const k=/^(E|C)\d/i.test(ref)?'118-3':/^(secondary|tertiary)/.test(t.highway)||/prefect/i.test(t.network??'')?'118-2-A':'118-A';
    if(/^[A-Z]?\d{1,4}[A-Z]?$/i.test(ref)){
     const sectionLength=l.slice(1).reduce((sum,p,i)=>sum+length(l[i],p),0);
     for(let meter=Math.min(44,sectionLength*.55);meter<sectionLength&&meter<5200;meter+=455)
      along(meter,k+'['+ref+']',5,{ref});
    }
   }
   for(let i=start+dir;l[i];i+=dir){
    if(!inside(l[i]))continue;
    const key=tagKey(l[i]),junction=nodes.get(key),a=anchors.get(key)?.t;
    if(a?.highway==='crossing'&&a.crossing!=='no'&&a['crossing:markings']!=='no'&&a.crossing!=='unmarked'&&!fast){
     post(i,2.3,a.bicycle==='yes'?'407-3':a.school==='yes'?'407-B':'407-A',2,t,'mapped-crossing');
    }
    if(a?.railway==='level_crossing')post(i,fast?65:31,'207-B,509-2',1,t,'mapped-rail-crossing');
    if(a?.highway==='traffic_signals'&&fast)post(i,59,'208-2',4,t,'mapped-signal');
    const hazard=a?.hazard||t.hazard;
    if(hazard&&(a?.hazard||i===start+dir)){
     const code={falling_rocks:'209-2',slippery:'209',wild_animals:'214-2',crosswinds:'214',dangerous_junction:'215',children:'208',uneven_road:'209-3'}[hazard];
     if(code)post(i,28,code,2,t,'mapped-hazard');
    }
    if(a?.highway==='stop'&&!a.traffic_sign&&!anchors.get(key)?.used&&
      (!a.direction||a.direction===direction||a.stop==='all'))post(i,2.1,'330-B',0,t,'mapped-stop');
    if(a?.highway==='traffic_signals'&&main&&!fast&&(Number(t.lanes)>=3||Number(t.maxspeed)>=50))
     post(i,42,'208-2',5,t,'mapped-signal');
    if(a?.traffic_calming&&['hump','bump','dip','table'].includes(a.traffic_calming))post(i,21,'209-3',3,t,'mapped-calming');
    if(!main&&t.highway!=='unclassified'&&t.highway!=='residential')continue;
    if(junction.length>=2&&junction.length<9){
     const entry=az(l[i-dir],l[i]),turns=[];
     for(const {way,i:j} of junction)for(const d of [1,-1]){
      if(way.f===f&&d===-dir||!way.l[j+d])continue;
      const delta=angle(entry,az(l[i],way.l[j+d]));
      if(Math.abs(delta)<163&&!turns.some(x=>Math.abs(angle(delta,x))<13))turns.push(delta);
     }
     const left=turns.some(d=>d<-36),right=turns.some(d=>d>36),ahead=turns.some(d=>Math.abs(d)<36);
     const round=junction.some(x=>x.way.t.junction==='roundabout');
     const merge=junction.some(x=>x.way.f!==f&&/_link$/.test(x.way.t.highway))&&one;
     const code=round?'201-2':merge?(left?'210.L':'210.R'):left&&right?(ahead?'201-A':turns.every(d=>Math.abs(d)<71)?'201-D':'201-C'):ahead&&(left||right)?(left?'201-B.L':'201-B.R'):null;
     if(code&&(!a||!a.highway)&&!fast&&(main||turns.length>=3))post(i,main?32:18,code,7);
     if(code&&merge)post(i,64,code,4);
     continue;
    }
    if(!l[i+dir])continue;
    const before=approach(l,i,dir,17),after=approach(l,i,-dir,17);
    if(!before||!after)continue;
    const delta=angle((before.bearing+180)%360,after.bearing);
    if(Math.abs(delta)<39)continue;
    const exit=approach(l,i,-dir,46);
    const second=exit?angle(after.bearing,exit.bearing):0;
    const reverse=second*delta<0&&Math.abs(second)>35;
    const sign=reverse?(Math.abs(delta)>72?'205':'204'):(Math.abs(delta)>76?'203':'202');
    post(i,fast?65:30,sign+(delta<0?'.L':'.R'),5);
   }
  }
 }
 candidates.sort((a,b)=>a.priority-b.priority||a.id.localeCompare(b.id));
 const routeSites=new Map();
 for(const c of candidates){
  const p=c.shape[0],pl=c.plates[0];
  if(pl.layout==='shield'){
   const group=c.layer+":"+pl.legend,sites=routeSites.get(group)||[];
   if(sites.some(s=>length(s.p,p)<345&&Math.abs(angle(s.bearing,c.bearing))<57))continue;
   sites.push({p,bearing:c.bearing});routeSites.set(group,sites);
  }
  if(samePole(p,c))continue;
  if(!reserve(p,c.bearing,identity(pl),c.priority<2?2.6:c.priority<5?6.5:14,false,c.layer,c))continue;
  delete c.priority;added.push(c);
  if(added.length>=1250)break;
 }
 return added;
}
