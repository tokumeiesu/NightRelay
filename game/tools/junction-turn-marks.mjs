import {directionalLaneEvidence,mappedCarriagewayWidth,sectionWidth} from './carriageways.mjs';
import {turnPocket} from './turn-pocket-policy.mjs';
import {joinedOffsets} from './lane-offset.mjs';
import {reservedSpan} from './reserved-span.mjs';
const bidirectional=t=>t.oneway==null||['no','0','false'].includes(String(t.oneway));
const along=t=>bidirectional(t)||['yes','1','true'].includes(String(t.oneway));
const against=t=>bidirectional(t)||String(t.oneway)==='-1';
const clear=t=>!t.junction&&!String(t.bridge??'').match(/^(?!no$).+/)&&!String(t.tunnel??'').match(/^(?!no$).+/)&&
 !t['oneway:conditional']&&!t['access:conditional']&&!t['motor_vehicle:conditional']&&
 !['no','private','destination'].includes(t.motor_vehicle)&&!['no','private','destination'].includes(t.access)&&!t.construction;
const major=t=>['trunk','primary','secondary','tertiary'].includes(t.highway);
const nodeKey=p=>p.slice(0,2).map(n=>Math.round(n*1e7)).join(':');
const numberId=s=>/^\d{1,16}$/.test(String(s??''))?String(s):null;
const point=(a,b,k)=>[a[0]+(b[0]-a[0])*k,a[1]+(b[1]-a[1])*k];
export function junctionTurnMarks(roads,features,M,box,profile,existing=[]){
 const links=new Map(),blocked=new Set();
 for(const road of roads){
  if(road.l!==0||!clear(road.t))continue;
  for(let i=0;i<road.p.length;i++){
   const node=road.p[i], id=numberId(road.nodeIds?.[i]), key=id??nodeKey(node);
   const push=(q)=>{
    if(!q||M.d(node,q)<1.2)return;
    if(!links.has(key))links.set(key,[]);
    const list=links.get(key);if(list.length<=20)list.push({q,id:road.id,node});
   };
   if(along(road.t))push(road.p[i+1]);
   if(against(road.t))push(road.p[i-1]);
  }
 }
 for(const r of features){
  if(r?.properties?.type!=='restriction'||!Array.isArray(r.members))continue;
  // A restriction on this incoming way, including a conditional or via-way
  // restriction, disables synthesised placement instead of assuming access.
  for(const m of r.members)if(m.role==='from'&&m.type==='way')blocked.add(String(m.ref));
 }
 const left=profile?.side==='left';
 if(!left&&profile?.side!=='right')return [];
 const out=[],near=(a,b)=>M.d(a,b);
 const bounds=p=>p[0]>=box[0]&&p[0]<box[2]&&p[1]>box[1]&&p[1]<=box[3];
 const vec=(a,b)=>[(b[0]-a[0])*M.m[0],(b[1]-a[1])*M.m[1]];
 const dist=(p,q)=>Math.hypot(p[0]-q[0],p[1]-q[1]);
 for(const r of roads){
  const t=r.t;
  if(r.l!==0||!major(t)||!clear(t)||!bounds(r.p[0])&&!bounds(r.p.at(-1))||
     t.lane_markings==='no'||
     Object.keys(t).some(k=>/^((lanes|turn:lanes)(:[^:]+)*):conditional$/.test(k)))continue;
  const {forward,backward,count,centre}=directionalLaneEvidence(t);
  const two=bidirectional(t);
  if(two&&(forward<1||backward<1||centre||forward+backward!==count||['yes','true','1'].includes(String(t.dual_carriageway))))continue;
  if(!two&&(count<2||(!along(t)&&!against(t))))continue;
  const mappedW=mappedCarriagewayWidth(t);
  const width=sectionWidth({class:t.highway,oneway:!two,mappedLanes:count,mappedWidth:mappedW});
  if(!Number.isFinite(width)||width/count<2.35)continue;
  for(const dir of [1,-1]){
   if(!two&&(dir>0?!along(t):!against(t)))continue;
   const inbound=!two?count:dir>0?forward:backward,opposite=!two?0:dir>0?backward:forward;
   const idx=dir>0?r.p.length-1:0, tip=r.p[idx],node=numberId(r.nodeIds?.[idx]);
   const path=dir>0?r.p:r.p.slice().reverse();
   if(!bounds(tip))continue;
   const around=(links.get(node??nodeKey(tip))??[]).filter(x=>x.id!==r.id);
   if(around.length>8||!around.length)continue;
   const prev=path.slice(0,-1).reverse().find(v=>near(v,tip)>2.);
   if(!prev)continue;
   const heading=vec(prev,tip),mag=Math.hypot(...heading);if(mag<2)continue;
   const options=around.map(x=>{
    const u=vec(tip,x.q);
    return Math.atan2(heading[0]*u[1]-heading[1]*u[0],heading[0]*u[0]+heading[1]*u[1])*180/Math.PI;
   });
   const preferred=options.filter(a=>left?a<=-30&&a>=-135:a>=30&&a<=135).length===1;
   const through=options.some(a=>Math.abs(a)<=27);
   const explicit=t[dir>0?'turn:lanes:forward':'turn:lanes:backward']??(!two?t['turn:lanes']:undefined);
   if(!two&&typeof explicit!=='string')continue;
   const lead=path.slice(1).reduce((sum,v,i)=>sum+near(path[i],v),0);
   // Without a mapped width or authoritative OSM node identity, explicit
   // lane data can still draw its indication; invented extra lanes cannot.
   const pick=turnPocket({trafficSide:profile.side,inbound,opposite,width:explicit==null?mappedW:width,lead,
    explicit:typeof explicit==='string'?explicit:null,topologyVerified:explicit!=null||Boolean(node&&through),
    preferredBranch:preferred,prohibited:blocked.has(r.id)});
   if(!pick)continue;
   const lane=width/count, leftEdge=left?width/2:-width/2+inbound*lane;
   const offset=leftEdge-(pick.laneIndex+.5)*lane;
   const dirXY=heading.map(v=>v/mag);
   const devices=[];
   for(const mark of existing){
    if(!(mark.kind.startsWith('crossing')||mark.kind==='stop-line')||mark.shape.length<2)continue;
    const a=mark.shape[0],b=mark.shape.at(-1),d=vec(a,b),l=Math.hypot(...d);
    if(l<2.2||Math.abs(d[0]*dirXY[0]+d[1]*dirXY[1])/l>.55)continue;
    const mid=vec(tip,point(a,b,.5)),along=-(dirXY[0]*mid[0]+dirXY[1]*mid[1]);
    const across=Math.abs(dirXY[0]*mid[1]-dirXY[1]*mid[0]);
    if(along>=0&&along<=55&&across<=width*.52){
     const crossingHalf=mark.kind==='crossing-zebra'&&mark.paintProfile==='JP-201'&&Number.isFinite(mark.crosswalkWidthM)?mark.crosswalkWidthM*.5:0;
     devices.push(along+crossingHalf);
    }
   }
   const span=reservedSpan(lead,devices);
   if(!span)continue;
   const boundary=leftEdge-(pick.laneIndex+(pick.direction==='left'?1:0))*lane;
   const pts=path.map(a=>vec(tip,a));
   let offsetPoints=[];
   if(inbound>=2)try{offsetPoints=joinedOffsets(pts,boundary);}catch{}
   const locate=(back)=>{
    let remain=back;
    for(let i=path.length-1;i>0;i--){
     const a=path[i-1],b=path[i],d=near(a,b);if(d<.035)continue;
     if(remain>d){remain-=d;continue;}
     return {i,t:remain/d,start:point(b,a,remain/d),axis:vec(a,b).map(v=>v/d)};
    }
    return null;
   };
   if(offsetPoints.length===path.length&&inbound>=2){
    // Clip against verified approach extents; this is paint on the existing pavement,
    // not an instruction to widen it or to cross a mapped stopping device.
    let cumulative=0;
    for(let i=path.length-1;i>0;i--){
     const length=near(path[i-1],path[i]);if(length<.035)continue;
     const lo=Math.max(span.near,cumulative),hi=Math.min(span.far,cumulative+length);
     if(hi-lo>=.32){
      const proj=x=>point(offsetPoints[i],offsetPoints[i-1],(x-cumulative)/length)
        .map((val,k)=>Math.round((tip[k]+val/M.m[k])*1e8)/1e8);
      const shape=[proj(lo),proj(hi)];
      if(shape.every(bounds))out.push({id:'osm:w'+r.id+':turn-divider:'+dir+':'+i,
        kind:'white-turn-divider',sourceTag:pick.mode==='explicit'?'turn:lanes=dedicated':'turn:lanes=inferred-existing-width',
        shape,laneIndex:pick.laneIndex,direction:pick.direction});
     }
     cumulative+=length;
     if(cumulative>span.far)break;
    }
   }
   // Place arrows behind mapped transverse paint, at the same offset as the pocket.
   for(const back of [span.near+5,span.near+17].filter(v=>v<=span.far-1.5)){
    const station=locate(back);
    if(!station)continue;
    const {start,axis}=station;
    const leftV=[-axis[1],axis[0]], sign=pick.direction==='right'?-1:1;
    const P=(x,y)=>[start[0]+(axis[0]*x+leftV[0]*(y+offset))/M.m[0],start[1]+(axis[1]*x+leftV[1]*(y+offset))/M.m[1]];
    const arrows=[[P(-1.35,0),P(.22,0)],[P(.22,0),P(.88,sign*.62)],[P(.88,sign*.62),P(.26,sign*.57)],[P(.88,sign*.62),P(.83,sign*.02)]];
    if(arrows.flat().some(q=>!bounds(q))||existing.some(m=>m.kind.startsWith('crossing')||m.kind==='stop-line')&&
      existing.some(m=>(m.kind.startsWith('crossing')||m.kind==='stop-line')&&m.shape.some(q=>dist(vec(start,q),[0,0])<4.)))continue;
    arrows.forEach((shape,i)=>out.push({id:'osm:w'+r.id+':turn:'+dir+':'+back+':'+i,
     kind:'white-turn-approach',sourceTag:pick.mode==='explicit'?'turn:lanes=dedicated':'turn:lanes=inferred-existing-width',
     shape:shape.map(q=>q.map(v=>Math.round(v*1e8)/1e8)),laneIndex:pick.laneIndex,direction:pick.direction}));
   }
  }
 }
 return out;
}
