// All lengths are in metres in the tile tangent plane. Cut openings before
// splitting a way into receipt rows, including gates on a shared vertex.
export function streetEnclosures(features,box,M,parse){
 const gates=new Map(),cell=20;
 const pos=p=>[(p[0]-box[0])*M.m[0],(p[1]-box[1])*M.m[1]];
 const bucket=x=>Math.floor(x/cell);
 const gateKinds=new Set(['gate','lift_gate','swing_gate','sliding_gate','entrance','kissing_gate','stile','turnstile']);
 for(const f of features){
  const t=f?.properties,p=f?.geometry?.coordinates;
  if(!t||f.geometry?.type!=='Point'||!Array.isArray(p)||!Number.isFinite(p[0])||!Number.isFinite(p[1])||
     t.location==='underground'||(t.layer!=null&&Number(t.layer)!==0)||t.disused==='yes'||t.construction)continue;
  if(!gateKinds.has(t.barrier)&&!['main','yes','garage','service'].includes(t.entrance))continue;
  const [x,y]=pos(p),key=bucket(x)+':'+bucket(y);
  const walk=['kissing_gate','stile','turnstile'].includes(t.barrier)||t.motor_vehicle==='no'||t.vehicle==='no'||
       t.entrance==='main'||t.entrance==='yes'||['footway','path','steps','pedestrian'].includes(t.highway);
  const half=.5*(parse(t.width??t.maxwidth,.5,15)||(walk?1.48:t.barrier==='lift_gate'?4.5:3.62))+.09;
  if(!gates.has(key))gates.set(key,[]);
  gates.get(key).push({x,y,half});
 }
 function lengths(a,b){
  if(!gates.size)return [[0,1]];
  const [x,y]=pos(a),[x1,y1]=pos(b),vx=x1-x,vy=y1-y,d=Math.hypot(vx,vy);
  if(d<.02)return [];
  const cuts=[];
  // Only test nearby buckets. A corner gate must open both incident
  // segments but must not open a second, parallel fence behind the path.
  for(let j=bucket(Math.min(y,y1)-8);j<=bucket(Math.max(y,y1)+8);j++){
   const t0=vy?Math.max(0,Math.min(1,(j*cell-8-y)/vy)):0;
   const t1=vy?Math.max(0,Math.min(1,((j+1)*cell+8-y)/vy)):1;
   const u=x+vx*t0,v=x+vx*t1;
   for(let i=bucket(Math.min(u,v)-8);i<=bucket(Math.max(u,v)+8);i++){
    const list=gates.get(i+':'+j);
    if(!list)continue;
    for(const g of list){
     const dx=g.x-x,dy=g.y-y,across=(dx*vy-dy*vx)/d;
     if(Math.abs(across)>.62)continue;
     const along=(dx*vx+dy*vy)/d;
     if(along+g.half<=0||along-g.half>=d)continue;
     cuts.push([Math.max(0,(along-g.half)/d),Math.min(1,(along+g.half)/d)]);
    }
   }
  }
  if(!cuts.length)return [[0,1]];
  cuts.sort((l,r)=>l[0]-r[0]);
  const out=[];let start=0;
  for(const [lo,hi] of cuts){if((lo-start)*d>.15)out.push([start,lo]);start=Math.max(start,hi);}
  if((1-start)*d>.15)out.push([start,1]);
  return out;
 }
 function profile(t){
  const rail=['fence','railing'].includes(t.barrier);
  const hedge=t.barrier==='hedge';
  const solid=['wall','retaining_wall','city_wall'].includes(t.barrier);
  if(!rail&&!hedge&&!solid)return null;
  const mat=String(t.material??t['barrier:material']??t['wall:material']??t.wall??'').toLowerCase();
  const style=String(t.fence_type??t['fence:type']??'').toLowerCase();
  const finish=hedge?'hedge':rail?
   /wood|timber|board|picket|slat|bamboo/.test(mat+' '+style)?'timber':
   /mesh|chain|wire|link/.test(style+' '+mat)?'mesh':'steel':
   /brick/.test(mat)?'brick':/stone|granite|slate|rock/.test(mat)?'stone':'block';
  const boundaryM=parse(t.height??t['barrier:height']??t['est_height'],.25,5);
  const widthM=parse(t.width,.06,hedge?3:1.2);
  return {use:hedge?'green':rail?'boundary-rail':'boundary-wall',boundaryM,finish,widthM};
 }
 return {lengths,profile};
}
