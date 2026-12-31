// Coordinates in this worker are east/south metres relative to a Z17 patch.
// Positive area rings have their exterior on the right-hand side in this frame.
const cell=12;
const key=(x,y)=>x*65536+y;
function stable(text){
 let h=2166136261;
 for(let i=0;i<text.length;i++)h=Math.imul(h^text.charCodeAt(i),16777619);
 return h>>>0;
}
const tint=v=>typeof v==='string'&&/^#[0-9a-f]{6}$/i.test(v)?v:null;
export const roles=['rear','street','lane','party','gallery','ribbon','workshop'];
export function frontages(rows,source,p,span){
 if(!rows.length||!Number.isFinite(span)||span<=0)return;
 const index=new Map(),shift=[(4-p.x%8)*span,(4-p.y%8)*span];
 const local=v=>[v[0]+shift[0],v[1]+shift[1]];
 function insert(a,b,id,road=false,height=0){
  const x=Math.min(a[0],b[0]),y=Math.min(a[1],b[1]),r=Math.max(a[0],b[0]),s=Math.max(a[1],b[1]);
  if(![x,y,r,s].every(Number.isFinite)||x>span+50||y>span+50||r< -50||s< -50)return;
  const seg={x:a[0],y:a[1],dx:b[0]-a[0],dy:b[1]-a[1],id,road,height};
  for(let i=Math.floor(Math.max(-60,x)/cell);i<=Math.floor(Math.min(span+60,r)/cell);i++)
   for(let j=Math.floor(Math.max(-60,y)/cell);j<=Math.floor(Math.min(span+60,s)/cell);j++){
    const k=key(i,j);if(!index.has(k))index.set(k,[]);index.get(k).push(seg);
   }
 }
 for(const obj of source?.buildings??[]){
  if(!obj?.ring?.length||obj.ring.length>256)continue;
  const a=obj.ring[0];if(!a||Math.abs(a[0]+shift[0]-span/2)>span/2+180||Math.abs(a[1]+shift[1]-span/2)>span/2+180)continue;
  const ring=obj.ring.map(local);
  for(let i=0;i<ring.length;i++)insert(ring[i],ring[(i+1)%ring.length],obj.id,false,Number.isFinite(obj.observedHeight)?obj.observedHeight:0);
 }
 for(const road of source?.roads??[]){
  if(!road?.a||!road.b||road.tunnel||road.bridge||road.level<0)continue;
  insert(local(road.a),local(road.b),null,true);
 }
 function probe(x,y,nx,ny,id){
  let wall=32,street=32,height=0;
  // Traverse all spatial buckets intersected by the outward ray.
  let i=Math.floor(x/cell),j=Math.floor(y/cell);
  for(let step=0;step<8;step++){
   const bucket=index.get(key(i,j));
   if(bucket)for(const line of bucket){
    if(id&&line.id===id)continue;
    const det=nx*line.dy-ny*line.dx;
    if(Math.abs(det)<1e-8)continue;
    const ax=line.x-x,ay=line.y-y;
    const d=(ax*line.dy-ay*line.dx)/det,t=(ax*ny-ay*nx)/det;
    if(t<0||t>1||d<.035||d>32)continue;
    if(line.road)street=Math.min(street,d);else if(d<wall){wall=d;height=line.height}
   }
   const sx=nx===0?Infinity:((i+(nx>0?1:0))*cell-x)/nx;
   const sy=ny===0?Infinity:((j+(ny>0?1:0))*cell-y)/ny;
   if(Math.min(sx,sy)>Math.min(wall,street))break;
   if(sx<sy)i+=Math.sign(nx);else j+=Math.sign(ny);
  }
  return [wall,street<wall?street:32,height];
 }
 for(const b of rows){
  const identity=b.id||[p.x,p.y,...b.center.map(v=>Math.round(v*1e5))].join('/');
  const family=stable(identity);
  const samples=b.ring.map(([u,v],i)=>{
   const q=b.ring[(i+1)%b.ring.length],dx=(q[0]-u)*span,dy=(q[1]-v)*span;
   const width=Math.hypot(dx,dy);
   let mask=0,hidden=0,full=0,visible=0,dist=32;
   const gaps=[];
   if(width>.01)for(let k=0;k<3;k++){
    const f=(k+.5)/3;
    const [gap,road,neighbor]=probe(u*span+dx*f,v*span+dy*f,dy/width,-dx/width,b.id);
    if(gap<.85&&b.provenance!=='gba:height'){
     mask|=1<<k;
     const levels=b.layoutLevels||1,storey=(b.height-(b.roofMesh?.rise||b.pyramid||0))/levels;
     const count=neighbor>0&&storey>0?Math.min(levels,Math.ceil((neighbor+.25)/storey)):levels;
     if(count>=levels)full|=1<<k;
     hidden|=Math.min(32,count)<<(6+6*k);
    }
    if(road<25){visible++;dist=Math.min(dist,road)}
    gaps.push(gap);
   }
   const gap=gaps.sort((a,b)=>a-b)[1]??0;
   const score=visible&&width>=2.2&&gap>=2?visible*Math.min(width,14)/(dist+3):0;
   return {width,mask,hidden,full,visible,gap,score,seed:stable(identity+'/'+u.toFixed(6)+'/'+v.toFixed(6))};
  });
  const best=Math.max(...samples.map(v=>v.score));
  const entrance=best>0?samples.findIndex(v=>v.score===best):-1;
  const office=/office|commercial|retail|business/i.test(b.use??'');
  const industrial=/warehouse|industrial|factory|garage/i.test(b.use??'');
  b.frontages=samples.map(({width,mask,hidden,full,visible,gap,seed},i)=>{
   let role=0;
   if(full===7||width<1.65)role=3;
   else if(gap<2.6)role=2;
   else if(industrial||(width>19&&b.layoutLevels<=2))role=6;
   else if(width>8&&(office||(b.layoutLevels>=6&&family%3===0)))role=5;
   else if(width>=4.6&&gap>4&&b.layoutLevels>=2&&!office&&
      (visible||best===0)&&family%5<(b.layoutLevels>=4?4:2))role=4;
   else if(visible)role=1;
   const flags=mask|hidden|(i===entrance?8:0)|(gap>3?16:0)|((family&1)?32:0);
   const ends=b.edgeTones?.[i];
   return [role,seed,flags,tint(ends?.[0]),tint(ends?.[1])];
  });
  delete b.edgeTones;
 }
}
