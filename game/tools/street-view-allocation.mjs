
const dist=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]);
const cross=(a,b,c)=>(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);
function cuts(a,b,c,d){
 for(let j=0;j<2;j++)if(Math.max(a[j],b[j])<Math.min(c[j],d[j])||Math.max(c[j],d[j])<Math.min(a[j],b[j]))return false;
 return cross(a,b,c)*cross(a,b,d)<=0&&cross(c,d,a)*cross(c,d,b)<=0;
}
function inside(r,p){
 let z=false;
 for(let i=0,j=r.length-1;i<r.length;j=i++){
  const a=r[i],b=r[j];
  if((a[1]>p[1])!==(b[1]>p[1])&&p[0]<(b[0]-a[0])*(p[1]-a[1])/(b[1]-a[1])+a[0])z=!z;
 }
 return z;
}
function cells(a,b,visit){
 for(let x=Math.floor(Math.min(a[0],b[0])/16);x<=Math.floor(Math.max(a[0],b[0])/16);x++)
 for(let y=Math.floor(Math.min(a[1],b[1])/16);y<=Math.floor(Math.max(a[1],b[1])/16);y++)visit(x+','+y);
}
// This only purchases download opportunities. It never admits a wall into the rendered mesh.
export function allocateStreetViews(pool,buildings,metres,legacy,limit=24){
 const seed=legacy.slice(0,12),chosen=new Set(seed.map(f=>f.id)),byId=new Map(pool.map(f=>[f.id,f]));
 const frames=pool.map(f=>({...f,xy:f.uv.map(v=>v*metres),epoch:f.date.slice(0,10)+'|'+f.producer}));
 const rings=buildings.map(b=>b.ring.map(p=>p.map(x=>x*metres))),index=new Map();
 for(const [i,r] of rings.entries()){
  if(r.length<3)continue;
  const lo=[0,1].map(j=>Math.min(...r.map(p=>p[j]))), hi=[0,1].map(j=>Math.max(...r.map(p=>p[j])));
  if(dist(lo,hi)>350)continue;
  cells(lo,hi,k=>{const a=index.get(k)??[];a.push(i);index.set(k,a);});
 }
 function clear(eye,to){
  const len=dist(eye,to),end=to.map((x,j)=>x+(eye[j]-x)*.55/len),picked=new Set();
  cells(eye,end,k=>{for(const i of index.get(k)??[])picked.add(i)});
  for(const i of picked){
   const r=rings[i];
   if(inside(r,eye)||r.some((p,k)=>cuts(eye,end,p,r[(k+1)%r.length])))return false;
  }
  return true;
 }
 let tested=0;
 const targets=[];
 for(const [i,r] of rings.entries()){
  const b=buildings[i];
  if(!b.recoveredBuilding||r.length<3||b.height<2.2)continue;
  const sign=Math.sign(r.reduce((z,a,k)=>{const t=r[(k+1)%r.length];return z+a[0]*t[1]-a[1]*t[0];},0));
  if(!sign)continue;
  for(let e=0;e<r.length;e++){
   const a=r[e],b=r[(e+1)%r.length],len=dist(a,b);
   if(len<2.5||len>70)continue;tested++;
   const nv=[sign*(b[1]-a[1])/len,-sign*(b[0]-a[0])/len],mid=[(a[0]+b[0])/2,(a[1]+b[1])/2],near=[];
   for(const f of frames){
    const v=[f.xy[0]-mid[0],f.xy[1]-mid[1]],range=dist(f.xy,mid),view=(v[0]*nv[0]+v[1]*nv[1])/range;
    if(range>=2.5&&range<=72&&view>=.23&&clear(f.xy,mid))near.push({id:f.id,v,range,view,epoch:f.epoch});
   }
   near.sort((a,b)=>b.view/b.range-a.view/a.range);
   const pairs=[];
   for(let u=0;u<Math.min(12,near.length);u++)for(let v=u+1;v<Math.min(12,near.length);v++){
    const a=near[u],b=near[v],d=dist(a.v,b.v);
    if(a.epoch===b.epoch&&d>3.3&&d<18&&(a.v[0]*b.v[0]+a.v[1]*b.v[1])/(a.range*b.range)<=.990)pairs.push([a.id,b.id]);
   }
   if(pairs.length)targets.push({i,e,pairs});
  }
 }
 const has=(t,selection)=>t.pairs.some(p=>p.every(id=>selection.has(id)));
 function status(selection){
  const hit=targets.filter(t=>has(t,selection));
  return {walls:hit.length,buildings:new Set(hit.map(t=>t.i)).size};
 }
 const baseline=status(new Set(legacy.map(x=>x.id))),protectedCoverage=status(chosen);
 while(chosen.size<limit){
  const hasOwner=new Set(targets.filter(t=>has(t,chosen)).map(t=>t.i)),options=new Map();
  for(const t of targets){
   if(has(t,chosen))continue;
   for(const p of t.pairs){
    const add=p.filter(x=>!chosen.has(x)).sort();
    if(!add.length||chosen.size+add.length>limit)continue;
    const key=add.join(','),entry=options.get(key)??{add,owners:new Set(),walls:new Set()};
    if(!hasOwner.has(t.i))entry.owners.add(t.i);
    entry.walls.add(t.i+':'+t.e);options.set(key,entry);
   }
  }
  const score=a=>(a.owners.size*6+a.walls.size)/a.add.length;
  const next=[...options.values()].sort((a,b)=>score(b)-score(a)||a.add.length-b.add.length)[0];
  if(!next)break;
  for(const id of next.add)chosen.add(id);
 }
 const planned=status(chosen),assigned=chosen.size-seed.length;
 for(const f of legacy)if(chosen.size<limit)chosen.add(f.id);
 return {frames:[...chosen].map(id=>byId.get(id)),tested,pairable:targets.length,baseline,protected:protectedCoverage,planned,assigned};
}

