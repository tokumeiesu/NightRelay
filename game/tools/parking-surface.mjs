// A parking polygon and an observed bay mean different things. The court
// is the part measured by the outline. Never interpret an island as asphalt.
// Return short world-space strips so a very large lot can span spatial pages.
const sub=(a,b)=>[a[0]-b[0],a[1]-b[1]];
const dot=(a,b)=>a[0]*b[0]+a[1]*b[1];
const dist=(a,b)=>Math.hypot(...sub(a,b));
const mix=(a,b,t)=>a.map((x,i)=>x+(b[i]-x)*t);
function closest(p,a,b){
 const e=sub(b,a);
 return mix(a,b,Math.max(0,Math.min(1,dot(e,sub(p,a))/Math.max(.0001,dot(e,e)))));
}
const ref=(y,a,b)=>a[0]+(y-a[1])*(b[0]-a[0])/(b[1]-a[1]);
export function parkingCourt(id,rings,lanes,geo,owns,capacity=1900,publicLot=false){
 const out=[];
 function emit(use,shape,data={}){
  const points=shape.map(geo);
  if(out.length<capacity&&points.some(owns))out.push({kind:'street-context',id:id+':'+use+':'+out.length,use,shape:points,...data});
 }
 // Even-odd scan conversion at every vertex elevation preserves concavity,
 // all interior rings and oblique lot boundaries, without a global raster.
 const cuts=[...new Set(rings.flat().map(q=>q[1]))].sort((a,b)=>a-b);
 const sides=[];
 if(cuts.length>2048)return out;
 for(const ring of rings)for(let i=1;i<ring.length;++i){
  const a=ring[i-1],b=ring[i];
  if(Math.abs(b[1]-a[1])>.000001)sides.push([a,b]);
 }
 for(let k=1;k<cuts.length&&out.length<capacity;k++){
  const lo=cuts[k-1],hi=cuts[k],mid=(lo+hi)*.5;
  if(hi-lo<.008)continue;
  const hits=sides.filter(([a,b])=>(a[1]>mid)!==(b[1]>mid))
   .sort((l,r)=>ref(mid,...l)-ref(mid,...r));
  const ny=Math.ceil((hi-lo)/32);
  for(let j=1;j<hits.length;j+=2){
   const left=hits[j-1],right=hits[j];
   for(let t=0;t<ny;t++){
    const y=lo+(hi-lo)*t/ny,z=lo+(hi-lo)*(t+1)/ny;
    const a=[ref(y,...left),y],b=[ref(y,...right),y],c=[ref(z,...right),z],d=[ref(z,...left),z];
    const nx=Math.ceil(Math.max(dist(a,b),dist(c,d))/32);
    for(let u=0;u<nx;u++)emit('parking-surface',[mix(a,b,u/nx),mix(a,b,(u+1)/nx),mix(d,c,(u+1)/nx),mix(d,c,u/nx)]);
   }
  }
 }
 // Keep the driven envelope open at each mapped access. Where no drive
 // intersects, leave one vehicle-sized break on the street-facing edge.
 const drives=lanes.filter(v=>v.road&&!v.space);
 let first={},mapped=false;
 const edges=[],portals=[];
 // Only a service way crossing the outside ring locates an actual driveway.
 // A street running parallel to a car park is not evidence of an entrance.
 const cross=(a,b)=>a[0]*b[1]-a[1]*b[0];
 const face=rings[0].slice(1).reduce((sum,b,i)=>sum+cross(rings[0][i],b),0);
 function gate(a,b,line){
  const ab=sub(b,a),v=sub(line.b,line.a),gap=sub(line.a,a),len=Math.hypot(...v),det=cross(ab,v);
  if(Math.abs(det)<.28*Math.hypot(...ab)*len||len<.8||Math.abs(det)<.001)return;
  const t=cross(gap,v)/det,u=cross(gap,ab)/det;
  if(t<0||t>1||u<0||u>1)return;
  const at=mix(a,b,t),dir=(face*det>0?-1:1),outside=dir>0?(1-u)*len:u*len;
  if(outside<.6||portals.some(p=>dist(p,at)<2.35))return;
  const tip=at.map((x,i)=>x+v[i]/len*dir*Math.min(12,outside));
  portals.push(at);
  emit(publicLot?'parking-public-entry':'parking-entry',[at,tip],
   {widthM:Math.round(100*Math.min(7.6,Math.max(3.2,line.pad*2)))/100});
 }
 for(const [n,ring] of rings.entries())for(let k=1;k<ring.length;k++){
  const a=ring[k-1],b=ring[k],l=dist(a,b);
  if(l<.05)continue;
  const count=Math.ceil(l/.65),blocked=new Set();
  const edge={a,b,count,blocked,n};edges.push(edge);
  for(const v of drives){
   const pad=v.pad+.55;
   if(Math.min(a[0],b[0])-pad>Math.max(v.a[0],v.b[0])||Math.max(a[0],b[0])+pad<Math.min(v.a[0],v.b[0])||
      Math.min(a[1],b[1])-pad>Math.max(v.a[1],v.b[1])||Math.max(a[1],b[1])+pad<Math.min(v.a[1],v.b[1]))continue;
   if(n===0&&v.drive&&portals.length<40)gate(a,b,v);
   for(let i=0;i<count;i++){
    const p=mix(a,b,(i+.5)/count);
    if(dist(p,closest(p,v.a,v.b))<pad){blocked.add(i);if(n===0)mapped=true;}
   }
  }
  if(n>0||l<3.3)continue;
  const center=mix(a,b,.5);
  const score=drives.length?Math.min(...drives.map(v=>dist(center,closest(center,v.a,v.b))-v.pad))-.012*Math.min(24,l):-l;
  if(!first.edge||score<first.score)first={edge,score};
 }
 if(!mapped&&first.edge){
  const {a,b,blocked,count}=first.edge;
  for(let i=0;i<count;i++)if(Math.abs((i+.5)/count-.5)*dist(a,b)<2.95)blocked.add(i);
 }
 for(const {a,b,blocked,count,n} of edges){
  if(n===0&&!mapped&&!first.edge)continue;
  for(let i=0;i<count;){
   if(blocked.has(i)){i++;continue;}
   const start=i;
   while(i<count&&!blocked.has(i)&&(i-start)<46)i++;
   if(dist(a,b)*(i-start)/count>.34)emit(n?'parking-island':'parking-kerb',[mix(a,b,start/count),mix(a,b,i/count)]);
  }
 }
 return out;
}
