// Piecewise planar roof reconstruction. Input coordinates are patch-local east/south.
// Geometry uses supplied height; inferred ridge and shape are never labelled surveyed.
const EPS=1e-9;
const cross=(a,b,c)=>(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);
const mix=(a,b,t)=>a.map((v,i)=>v+(b[i]-v)*t);
function clip(poly,fn){const out=[];for(let i=0;i<poly.length;i++){const a=poly[i],b=poly[(i+1)%poly.length],x=fn(a),y=fn(b);if(x>=-EPS)out.push(a);if((x>EPS&&y< -EPS)||(x< -EPS&&y>EPS))out.push(mix(a,b,x/(x-y)));}return out;}
export function reconstructRoof(ring,triangles,shape,rise,height,direction,orientation,ridgeFraction){
 if(!['gabled','hipped','skillion'].includes(shape)||!Number.isFinite(rise)||rise<=0||rise>=height-.5||ring.length<3||ring.length>32)return null;
 let axis,axisInferred=false;
 if(Number.isFinite(direction)&&direction>=0&&direction<=360){const a=direction*Math.PI/180;axis=[Math.sin(a),-Math.cos(a)];}
 else {let best=0;for(let i=0;i<ring.length;i++){const a=ring[i],b=ring[(i+1)%ring.length],d=Math.hypot(b[0]-a[0],b[1]-a[1]);if(d>best){best=d;axis=[(b[0]-a[0])/d,(b[1]-a[1])/d];}}if(!axis)return null;if(orientation==='across')axis=[-axis[1],axis[0]];axisInferred=true;}
 const normal=[-axis[1],axis[0]],dot=(p,a)=>p[0]*a[0]+p[1]*a[1];
 const u=ring.map(p=>dot(p,axis)),v=ring.map(p=>dot(p,normal)),lo=Math.min(...u),hi=Math.max(...u),bot=Math.min(...v),top=Math.max(...v),w=top-bot,l=hi-lo;
 if(w<1e-6||l<1e-6)return null;
 // Hip slope uses a rectangular envelope, so restrict to near-rectangular footprints.
 const area=Math.abs(ring.reduce((s,p,i)=>s+cross([0,0],p,ring[(i+1)%ring.length]),0))/2;
 if(shape==='hipped'&&area<.985*w*l)return null;
 // Direction of skillion slope is not established by a ridge bearing; use explicit orientation only as an approximation.
  if(ridgeFraction!==undefined&&(!Number.isFinite(ridgeFraction)||ridgeFraction<.22||ridgeFraction>.78||axisInferred))return null;
 const ridge=shape==='gabled'?(ridgeFraction??.5):.5;
 const planes=shape==='skillion'?[p=>(dot(p,normal)-bot)/w]:[p=>(dot(p,normal)-bot)/(w*ridge),p=>(top-dot(p,normal))/(w*(1-ridge))];
 if(shape==='hipped'){const run=Math.min(w,l)/2;planes.push(p=>(dot(p,axis)-lo)/run,p=>(hi-dot(p,axis))/run);}
 const h=p=>Math.max(0,Math.min(1,...planes.map(f=>f(p))))*rise;
 const vertex=p=>[...p,h(p)],faces=[];
 for(let k=0;k<triangles.length;k+=3){const t=triangles.slice(k,k+3).map(i=>ring[i]);if(t.some(p=>!p))return null;
  for(let j=0;j<planes.length;j++){let poly=t;for(let i=0;i<planes.length&&poly.length>=3;i++)if(i!==j)poly=clip(poly,p=>planes[i](p)-planes[j](p));
   for(let i=1;i+1<poly.length;i++)if(Math.abs(cross(poly[0],poly[i],poly[i+1]))>EPS*EPS)faces.push([poly[0],poly[i],poly[i+1]].map(vertex));
  }
 }
 if(!faces.length||faces.length>256)return null;
 const covered=faces.reduce((s,t)=>s+Math.abs(cross(...t))/2,0);if(Math.abs(covered-area)>Math.max(1e-10,area*1e-6))return null;
 const profiles=ring.map((a,i)=>{const b=ring[(i+1)%ring.length],ts=[0,1];for(let j=0;j<planes.length;j++)for(let k=j+1;k<planes.length;k++){const x=planes[j](a)-planes[k](a),y=planes[j](b)-planes[k](b);if(x*y<0){const t=x/(x-y);if(t>EPS&&t<1-EPS)ts.push(t);}}ts.sort((a,b)=>a-b);return ts.filter((t,i)=>i===0||t-ts[i-1]>EPS).map(t=>[t,h(mix(a,b,t))]);});
 return {kind:shape,rise,axisInferred,...(shape==="gabled"&&ridgeFraction!==undefined?{ridgeFraction}:{}),faces,profiles};
}

// A visual, inward-facing roof edge for otherwise featureless flat caps.
// All vertices stay within the supplied footprint and below its measured top.
export function estimatedParapet(ring,span){
 if(ring.length<3||ring.length>16||!(span>0))return null;
 const sides=ring.map((p,i)=>{
  const q=ring[(i+1)%ring.length],x=q[0]-p[0],y=q[1]-p[1],len=Math.hypot(x,y);
  return [-y/len,x/len];
 });
 const distance=(p,i)=>sides[i][0]*(p[0]-ring[i][0])+sides[i][1]*(p[1]-ring[i][1]);
 if(ring.some(p=>sides.some((_,i)=>!(distance(p,i)>=-1e-7))))return null;
 const inset=metres=>ring.map((p,i)=>{
  const a=sides[i],b=sides[(i+ring.length-1)%ring.length],k=metres/span/(1+a[0]*b[0]+a[1]*b[1]);
  return [p[0]+k*(a[0]+b[0]),p[1]+k*(a[1]+b[1])];
 });
 const lip=inset(.16),inside=inset(.185),rise=.24;
 if(inside.some((p,i)=>sides.some((_,j)=>!(distance(p,j)*span>.184))||Math.hypot(p[0]-ring[i][0],p[1]-ring[i][1])*span>.85))return null;
 const faces=[];
 function band(a,b,h,k){
  for(let i=0;i<a.length;i++){
   const j=(i+1)%a.length,A=[...a[i],h],B=[...a[j],h],C=[...b[j],k],D=[...b[i],k];
   if(cross(A,B,C)<=0||cross(A,C,D)<=0)return false;
   faces.push([A,B,C],[A,C,D]);
  }
  return true;
 }
 if(!band(ring,lip,rise,rise)||!band(lip,inside,rise,0))return null;
 for(let j=2;j<inside.length;j++)faces.push([inside[0],inside[j-1],inside[j]].map(p=>[...p,0]));
 return {kind:'parapet-estimate',rise,faces,profiles:ring.map(()=>[[0,rise],[1,rise]])};
}
