import {directionalLaneEvidence,mappedCarriagewayWidth,sectionWidth} from './carriageways.mjs';
// Direction masks in the driver's left-to-right order, including unmarked slots.
const turns={left:1,sharp_left:1,slight_left:1,through:2,right:4,sharp_right:4,slight_right:4};
const motor=t=>/^(trunk|primary|secondary|tertiary|motorway)(_link)?$/.test(t.highway);
const key=p=>Math.round(p[0]*1e7)+':'+Math.round(p[1]*1e7);
const uid=f=>String(f.id??f.properties?.id??key(f.geometry.coordinates[0])).replace(/^(?:osm:)?(?:way\/|w)/,'').slice(0,62);
const angle=(a,b)=>((a-b+540)%360)-180;
const lerp=(a,b,k)=>[a[0]+k*(b[0]-a[0]),a[1]+k*(b[1]-a[1])];
const allowed=t=>!t.junction&&!t['oneway:conditional']&&!t['motor_vehicle:conditional']&&!t['access:conditional']&&
 !['private','no','delivery'].includes(t.motor_vehicle)&&t.lane_markings!=='no'&&!Object.keys(t).some(k=>/^(lanes|turn:lanes).*:conditional$/.test(k));
const unit=a=>[Math.sin(a*Math.PI/180),Math.cos(a*Math.PI/180)];

export function approachPaint({roads,features,box,marks,add,bearing,metric,trafficSide}){
 const forbidden=new Set(),links=new Map(),blocks=new Map(),slots=new Map();
 const scale=[111195*Math.cos((box[1]+box[3])*Math.PI/360),111195];
 const xy=p=>[(p[0]-box[0])*scale[0],(p[1]-box[1])*scale[1]];
 const geo=(p,u,m)=>[p[0]+u[0]*m/scale[0],p[1]+u[1]*m/scale[1]];
 const within=p=>p[0]>=box[0]&&p[0]<box[2]&&p[1]>box[1]&&p[1]<=box[3];
 const store=(map,p,entry)=>{const [x,y]=xy(p).map(a=>Math.floor(a/24)),k=x+','+y;
  if(!map.has(k))map.set(k,[]);map.get(k).push(entry);};
 function near(map,p,r,test){
  const [x,y]=xy(p).map(a=>Math.floor(a/24)),n=Math.ceil(r/24);
  for(let i=x-n;i<=x+n;i++)for(let j=y-n;j<=y+n;j++){
   const list=map.get(i+','+j);if(list?.some(test))return true;
  }
  return false;
 }
 for(const f of features)if(f?.properties?.type==='restriction'&&Array.isArray(f.members))
  for(const m of f.members)if(m.role==='from'&&m.type==='way')forbidden.add(String(m.ref));
 for(const m of marks){
  if(!/crossing|stop-line|gore|agency|arrow/.test(m.kind)||!m.shape?.length)continue;
  const a=m.shape[0],b=m.shape.at(-1);if(!a||!b)continue;
  const n=Math.max(1,Math.min(15,Math.ceil(metric(a,b)/2.5)));
  for(let j=0;j<=n;j++)store(blocks,lerp(a,b,j/n),{p:lerp(a,b,j/n),k:m.kind});
 }
 for(const r of roads){
  const t=r.f.properties;
  if(!allowed(t)||['service','living_street'].includes(t.highway))continue;
  for(let i=0;i<r.p.length;i++){
   const n=key(r.p[i]);if(!links.has(n))links.set(n,[]);
   const list=links.get(n);if(list.length>=16)continue;
   for(const d of [-1,1]){
    const q=r.p[i+d];if(!q||metric(r.p[i],q)<.15)continue;
    let j=i+d;
    while(r.p[j+d]&&Math.abs(j-i)<8&&metric(r.p[i],r.p[j])<5)j+=d;
    list.push({r,i,d,out:!r.one||d===r.one,heading:bearing(r.p[i],r.p[j])});
   }
  }
 }
 // Stop at any upstream intersection. Do not carry the same arrow through
 // another junction just because the source way has no break at that node.
 function at(r,i,d,back){
  for(let j=i;j>=0&&j<r.p.length&&Math.abs(i-j)<80;j-=d){
   const a=r.p[j],b=r.p[j-d];if(!b||j!==i&&links.get(key(a))?.length>=3)return;
   const len=metric(a,b);if(len<.01)continue;
   if(len>=back)return {p:lerp(a,b,back/len),rev:bearing(a,b)};
   back-=len;
  }
 }
 const work=[];
 for(const r of roads){
  const t=r.f.properties;if(!allowed(t))continue;
  const info=directionalLaneEvidence(t,r.one?String(r.one):'no');
  for(const d of [1,-1]){
   if(r.one&&r.one!==d)continue;
   const text=t[d===1?'turn:lanes:forward':'turn:lanes:backward']??(r.one?t['turn:lanes']:null);
   const raw=typeof text==='string'?text.split('|'):null;
   if(raw&&raw.length>7)continue;
   if(!raw&&(!motor(t)||info.centre||forbidden.has(uid(r.f))))continue;
   const from=d>0?r.p.length-1:0;
   for(let i=from;r.p[i-d];i-=d){
    const loc=r.p[i],list=links.get(key(loc))??[];
    if(raw&&i!==from&&list.length<3)continue;
    if(!raw&&list.length<3)continue;
    const node=list.find(e=>e.r===r&&e.d===-d&&e.i===i);
    const heading=node?(node.heading+180)%360:bearing(r.p[i-d],loc);
    const options=list.filter(e=>e.out&&e!==node).map(e=>({...e,delta:angle(e.heading,heading)})).filter(e=>Math.abs(e.delta)<144);
    const side=trafficSide(t,loc);
    const left=options.some(e=>e.delta<-32),right=options.some(e=>e.delta>32),through=options.some(e=>Math.abs(e.delta)<=27);
    const turn=raw?.map(s=>s.split(';').reduce((v,k)=>v|(turns[k.trim()]??0),0));
    if(turn&&!turn.some(Boolean))break;
    const inbound=turn?.length||(r.one?info.count:(d>0?info.forward:info.backward)||
     ((info.count>=2&&info.count%2===0)?info.count/2:0));
    const other=r.one?0:(d>0?info.backward:info.forward)||Math.max(0,info.count-inbound-info.centre)||inbound;
    const count=inbound+other+info.centre;
    const width=sectionWidth({class:t.highway,oneway:!!r.one,mappedLanes:count,mappedWidth:mappedCarriagewayWidth(t)});
    if(!turn&&node&&r.one&&options.length===2&&options.every(e=>e.r.one&&motor(e.r.f.properties))&&
       options.some(e=>/_link$/.test(e.r.f.properties.highway))&&options.every(e=>Math.abs(e.delta)<44)){
     const [a,b]=options.sort((x,y)=>x.delta-y.delta),spread=b.delta-a.delta;
     if(spread>=11&&spread<=38&&width>4.8){
      const center=heading+(a.delta+b.delta)/2,axis=unit(center);
      const len=Math.min(10,3.4/Math.tan(spread*Math.PI/360));
      const p=geo(loc,axis,2.4);
      const span=2*Math.max(.65,Math.min(1.55,(len+2.4)*Math.sin(spread*Math.PI/360)*.56));
      if(within(p)&&!near(blocks,p,20,e=>metric(e.p,p)<16)&&!near(slots,p,14,e=>metric(e.p,p)<12)){
       add('split:'+key(loc),p,t,'paint:gore','split',{bearing:(center+360)%360,splitM:len,spanM:span});
       store(slots,p,{p,rev:0,gore:true});
      }
     }
    }
    if(!inbound||inbound>7||count>14||!turn&&(inbound<2||!left&&!right||!through&&!(left&&right)||options.length>5))continue;
    const masks=turn??Array(inbound).fill(through?2:0);
    if(!turn){
     if(!through){
      if(inbound!==2)continue;
      masks[0]=1;masks[1]=4;
     }else{
      // Dedicate the inside lane only when an actual far-side arm exists.
      // Keep the curbside through movement on a shared near-side lane.
      if(left)masks[0]=side==='right'?1:3;
      if(right)masks[inbound-1]=side==='left'?4:6;
     }
    }
    const back=Math.max(14,Math.min(25,8+width*.68));
    const id='turn:'+r.f.id+':'+d+(i===from?'':':'+i);
    const tries=turn?[back,back+6,back+12,10,7]:[back,back+6,back+12];
    for(const dist of tries){
     const site=at(r,i,d,dist);
     if(!site||Math.abs(angle(site.rev,heading+180))>32)continue;
     const u=unit(site.rev);
     const blocked=near(blocks,site.p,width+6,e=>{
      const x=(e.p[0]-site.p[0])*scale[0],y=(e.p[1]-site.p[1])*scale[1];
      return Math.abs(u[0]*x+u[1]*y)<(/crossing/.test(e.k)?5.8:3.2)&&Math.abs(u[0]*y-u[1]*x)<width*.52+.6;
     });
     if(blocked)continue;
     work.push({id,t,...site,d,loc,source:uid(r.f),explicit:!!turn,m:masks.join(''),count,one:r.one});break;
    }
    if(turn)break;
   }
  }
 }
 work.sort((a,b)=>Number(b.explicit)-Number(a.explicit)||a.id.localeCompare(b.id));
 const written=new Set();
 for(const w of work){
  if(near(slots,w.p,16,e=>(e.gore||Math.abs(angle(w.rev,e.rev))<48)&&metric(e.p,w.p)<(e.gore?14:11)))continue;
  store(slots,w.p,w);
  if(!within(w.p))continue;
  add(w.id,w.p,w.t,'paint:turn',w.m,{bearing:w.rev,route:w.one?'one':'two',totalLanes:w.count,
    method:w.explicit?'turn:lanes':'junction-arms',sourceWay:w.source,approach:w.d});
  written.add(w.source+':'+w.d);
 }
 return written;
}
