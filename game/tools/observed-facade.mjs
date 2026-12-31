// Narrow facade observations are admitted independently of roof completeness.
const F=Number.isFinite;
const distance=(a,b,s)=>Math.hypot((a[0]-b[0])*s,(a[1]-b[1])*s);
export function wallEdges(owners,span){
 return owners.flatMap((b,owner)=>{
  const o=b.r.reduce((v,a,i)=>v+a[0]*b.r[(i+1)%b.r.length][1]-a[1]*b.r[(i+1)%b.r.length][0],0)>0?1:-1;
  return b.r.flatMap((a,side)=>{const c=b.r[(side+1)%b.r.length],dx=c[0]-a[0],dy=c[1]-a[1],len=Math.hypot(dx,dy);
   return len*span<.32?[]:[{owner,side,a,c,len,x:dx/len,y:dy/len,nx:o*dy/len,ny:-o*dx/len}];});
 });
}
export function narrowWallCandidate(raw,n,p,gaps,edges,span,hasOriginalRgb){
 if(!hasOriginalRgb||Math.abs(n[2])>.52||Math.max(...gaps)<.27||Math.min(...gaps)<-.42||Math.max(...gaps)>35)return null;
 const v=raw.slice(0,3),range=Math.max(...v.map(q=>q[2]))-Math.min(...v.map(q=>q[2]));
 if(range<.18)return null;
 const norm=Math.hypot(n[0],n[1]);if(norm<.85)return null;
 const choices=[];
 for(const e of edges){
  if(p[0]<Math.min(e.a[0],e.c[0])-1/span||p[0]>Math.max(e.a[0],e.c[0])+1/span||
     p[1]<Math.min(e.a[1],e.c[1])-1/span||p[1]>Math.max(e.a[1],e.c[1])+1/span)continue;
  const parallel=Math.abs(n[0]*e.nx+n[1]*e.ny)/norm;
  if(parallel<.84)continue;
  const coord=v.map(a=>[(a[0]-e.a[0])*e.x+(a[1]-e.a[1])*e.y,(a[0]-e.a[0])*e.nx+(a[1]-e.a[1])*e.ny]);
  const ts=coord.map(a=>a[0]*span),lo=Math.min(...ts),hi=Math.max(...ts),miss=Math.max(...coord.map(c=>Math.abs(c[1])*span));
  if(lo<-.20||hi>e.len*span+.20||hi-lo<.17||miss>.88)continue;
  choices.push({e,coord,lo,hi,range,score:miss+(1-parallel),hasAtlas:raw.length===4&&v.every(a=>a.length===8)});
 }
 choices.sort((a,b)=>a.score-b.score);const a=choices[0];if(!a)return null;
 if(choices.slice(1).some(b=>b.score<a.score+.11&&Math.abs(a.e.x*b.e.x+a.e.y*b.e.y)<.96))return null;
 if(choices.slice(1).some(b=>b.score<a.score+.075&&b.e.owner!==a.e.owner&&
    Math.abs((b.e.a[0]-a.e.a[0])*a.e.nx+(b.e.a[1]-a.e.a[1])*a.e.ny)*span>.27))return null;
 return {...a,raw,t:v,gaps};
}
function outward(tri,e){
 const [a,b,c]=tri;
 const x=(b[1]-a[1])*(c[2]-a[2])-(b[2]-a[2])*(c[1]-a[1]);
 const y=(b[2]-a[2])*(c[0]-a[0])-(b[0]-a[0])*(c[2]-a[2]);
 return x*e.nx+y*e.ny>=0?[a,b,c]:[a,c,b];
}
export function connectNarrowWall(wall,ground,span,offset=.015){
 const e=wall.e;
 const at=wall.t.map((v,i)=>{
  const t=Math.max(0,Math.min(e.len,wall.coord[i][0]));
  return [e.a[0]+e.x*t+e.nx*offset/span,e.a[1]+e.y*t+e.ny*offset/span,...v.slice(2)];
 });
 const order=at.map((v,i)=>({v,t:wall.coord[i][0]})).sort((a,b)=>a.t-b.t||a.v[2]-b.v[2]),lower=[];
 for(const item of order){
  if(lower.length&&item.t-lower.at(-1).t<.045/span)continue;
  while(lower.length>1){
   const A=lower.at(-2),B=lower.at(-1);
   if((B.t-A.t)*(item.v[2]-A.v[2])-(B.v[2]-A.v[2])*(item.t-A.t)>0)break;
   lower.pop();
  }
  lower.push(item);
 }
 if(lower.length<2)return null;
 const observed=[],support=[],maxDrop=Math.min(7.5,Math.max(3.4,1.7*wall.range+.75));
 const project=v=>(v[0]-e.a[0])*e.x+(v[1]-e.a[1])*e.y;
 const mix=(a,b,t)=>a.map((x,j)=>j>=3&&j<=5?Math.round(x+(b[j]-x)*t):x+(b[j]-x)*t);
 function clipping(poly,threshold,sign){
  const out=[];
  for(let i=0;i<poly.length;i++){
   const a=poly[i],b=poly[(i+1)%poly.length],da=(project(a)-threshold)*sign,db=(project(b)-threshold)*sign;
   if(da>=-1.e-9)out.push(a);
   if(da*db<-1.e-14)out.push(mix(a,b,da/(da-db)));
  }
  return out.filter((v,i,a)=>!i||Math.hypot(distance(v,a[i-1],span),v[2]-a[i-1][2])>.023);
 }
 for(let i=0;i<lower.length-1;i++){
  const pa=lower[i].v,pb=lower[i+1].v;
  const d0=pa[2]-ground.sample(pa),d1=pb[2]-ground.sample(pb);
  if(![d0,d1].every(F)||distance(pa,pb,span)<.12)continue;
  let l=0,h=1,delta=d1-d0;
  if(Math.abs(delta)<1e-8){if(d0<-.28||d0>maxDrop)continue;}
  else{
   const A=(-.28-d0)/delta,B=(maxDrop-d0)/delta;
   l=Math.max(l,Math.min(A,B));h=Math.min(h,Math.max(A,B));
  }
  if(l>=h)continue;
  const a=mix(pa,pb,l),b=mix(pa,pb,h),mid=mix(a,b,.5);
  const ga=ground.sample(a),gb=ground.sample(b),gm=ground.sample(mid);
  const za=a[2]-ga,zb=b[2]-gb,zm=mid[2]-gm;
  if(![za,zb,zm].every(F)||distance(a,b,span)<.12||Math.min(za,zb,zm)<-.32||Math.max(za,zb,zm)>maxDrop+.18)continue;
  const pMin=Math.min(project(a),project(b)),pMax=Math.max(project(a),project(b));
  const slice=clipping(clipping(at,pMin,1),pMax,-1),visible=[];
  for(let f=1;f+1<slice.length;f++){
   const t=outward([slice[0],slice[f],slice[f+1]],e);
   const l=t.map((v,k)=>Math.hypot(distance(v,t[(k+1)%3],span),v[2]-t[(k+1)%3][2]));
   if(Math.min(...l)<.025||(Math.max(...l)-Math.min(...l)>Math.min(...l)&&l[0]+l[1]+l[2]-2*Math.max(...l)<.012))continue;
   visible.push(wall.hasAtlas?[...t,wall.raw[3]]:t.map(v=>v.slice(0,6)));
  }
  if(!visible.length)continue;
  const infill=[];
  if(Math.max(za,zb)>.25){
   const top=[a.slice(0,6),b.slice(0,6)],foot=[[a[0],a[1],ga,...a.slice(3,6)],[b[0],b[1],gb,...b.slice(3,6)]];
   for(const vs of [[[top[0],false],[foot[1],true],[top[1],false]],[[top[0],false],[foot[0],true],[foot[1],true]]]){
    if(Math.min(...vs.map((p,j)=>Math.hypot(distance(p[0],vs[(j+1)%3][0],span),p[0][2]-vs[(j+1)%3][0][2])))<.025)continue;
    const tri=outward(vs.map(p=>p[0]),e);
    const tag=10+tri.reduce((v,p,j)=>v+(vs.find(a=>a[0]===p)?.[1]?(1<<j):0),0);
    infill.push({tri,tag});
   }
   if(!infill.length)continue;
  }
  observed.push(...visible);support.push(...infill);
 }
 return observed.length?{observed,support}:null;
}

// Join only compatible observations from the same mapped eave. The upper gap,
 // where present, is an inferred continuation of this facade, not roof RGB.
export function connectObservedEave(roof, wall, ground, span) {
 const e=wall.e, t=roof.t;
 if(!t||roof.raw===wall.raw)return null;
 const xy=v=>((v[0]-e.a[0])*e.x+(v[1]-e.a[1])*e.y)*span;
 const off=v=>((v[0]-e.a[0])*e.nx+(v[1]-e.a[1])*e.ny)*span;
 const face=connectNarrowWall(wall,ground,span,0);
 if(!face)return null;
 for(let j=0;j<3;j++){
  let a=t[j],b=t[(j+1)%3];const inside=t[(j+2)%3];
  if(xy(a)>xy(b))[a,b]=[b,a];
  const dx=xy(b)-xy(a);
  if(dx<.35||Math.abs(off(a))>.085||Math.abs(off(b))>.085||off(inside)>-.18)continue;
  if(xy(a)<-.08||xy(b)>e.len*span+.08)continue;
  const top=face.observed.flatMap(f=>f.slice(0,3)).sort((p,q)=>xy(p)-xy(q)||q[2]-p[2]);
  const left=top[0],right=top.filter(p=>Math.abs(xy(p)-xy(top.at(-1)))<1e-6).sort((p,q)=>q[2]-p[2])[0];
  const cuts=face.observed.map(f=>[Math.min(...f.slice(0,3).map(xy)),Math.max(...f.slice(0,3).map(xy))]).sort((a,b)=>a[0]-b[0]);
  let last=cuts[0][0],gap=false;for(const [l,h] of cuts){if(l>last+.025)gap=true;last=Math.max(last,h);}
  if(gap)continue;
  for(const obs of [[left,right,top.reduce((a,b)=>a[2]<b[2]?a:b)]]){
   for(let i=0;i<3;i++){
    let c=obs[i],d=obs[(i+1)%3];const low=obs[(i+2)%3];
    if(xy(c)>xy(d))[c,d]=[d,c];
    if(Math.abs(xy(a)-xy(c))>.09||Math.abs(xy(b)-xy(d))>.09||
       c[2]-low[2]<-.05||d[2]-low[2]<-.05)continue;
    const dz=[a[2]-c[2],b[2]-d[2]];
    if(Math.min(...dz)<-.045||Math.max(...dz)>1.25)continue;
    // Do not displace vertices at the facade/ground joint. The roof edge and the new
    // continuation use the exact original roof XYZ and preserve source appearance.
    const compatible=(v,u)=>distance(v,u,span)<.001&&Math.abs(v[2]-u[2])<.001;
    if(compatible(a,c)&&compatible(b,d))return {...face,cap:[]};
    const at=[...a.slice(0,3),...c.slice(3,6)],bt=[...b.slice(0,3),...d.slice(3,6)];
    const cap=[[at,d.slice(0,6),bt],[at,c.slice(0,6),d.slice(0,6)]].filter(tri=>{
      const [p,q,r]=tri;return Math.abs((xy(q)-xy(p))*(r[2]-p[2])-(q[2]-p[2])*(xy(r)-xy(p)))>.0005;
    }).map(tri=>({tri:outward(tri,e),tag:10}));
    if(cap.length)return {...face,cap};
   }
  }
 }
 return null;
}
