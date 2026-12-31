// Use the mapped paint outline, not a synthetic island or raised kerb.
export function goreHatch(ring,m,jp=false,outline=false){
 if(!Array.isArray(ring)||ring.length<4||ring.length>17||!Array.isArray(m)||m.length!==2||m.some(x=>!Number.isFinite(x)||x<=0))return [];
 if(ring.some(q=>!Array.isArray(q)||q.length<2||!q.slice(0,2).every(Number.isFinite)))return [];
 const origin=ring[0],end=ring.at(-1);
 if(end[0]!==origin[0]||end[1]!==origin[1])return [];
 const p=ring.slice(0,-1).map(q=>q.slice(0,2).map((v,k)=>(v-origin[k])*m[k]));
 const sub=(a,b)=>[a[0]-b[0],a[1]-b[1]];
 const dot=(a,b)=>a[0]*b[0]+a[1]*b[1];
 const cross=(a,b)=>a[0]*b[1]-a[1]*b[0];
 let major=null,len=0;
 for(const a of p)for(const b of p){const u=sub(a,b),n=Math.hypot(...u);if(n>len){len=n;major=u;}}
 if(len<3||len>50)return [];
 // Confirm every vertex falls on the same side of every edge (no holes, re-entrant edges or self-intersections).
 const area=p.reduce((a,b,i)=>a+cross(b,p[(i+1)%p.length]),0);
 if(Math.abs(area)<4)return [];
 const sign=Math.sign(area);
 const edges=p.map((a,i)=>[a,sub(p[(i+1)%p.length],a)]);
 if(edges.some(([a,e])=>Math.hypot(...e)<.05||p.some(b=>sign*cross(e,sub(b,a))<-.002)))return [];
 if(outline){
  // Intersect neighbouring inward-offset borders. Skip small/ambiguous rings.
  const borders=edges.map(([a,e])=>{const len=Math.hypot(...e);return [a.map((x,k)=>x+sign*.075*[-e[1],e[0]][k]/len),e];});
  const inner=borders.map(([b,f],i)=>{const [a,e]=borders[(i+borders.length-1)%borders.length],k=cross(e,f);return Math.abs(k)<.0001?b:a.map((x,j)=>x+e[j]*cross(sub(b,a),f)/k);});
  if(inner.some(q=>edges.some(([a,e])=>sign*cross(e,sub(q,a))<.071*Math.hypot(...e))))return [];
  const out=[];for(let i=0;i<inner.length;i++){const a=inner[i],b=inner[(i+1)%inner.length],count=Math.ceil(Math.hypot(...sub(b,a))/20);
   for(let j=0;j<count;j++)out.push([j,j+1].map(k=>a.map((x,n)=>origin[n]+(x+(b[n]-x)*k/count)/m[n])));}
  return out;
 }
 if(major[0]<-1e-8||(Math.abs(major[0])<=1e-8&&major[1]<0))major=major.map(x=>-x);
 const u=major.map(x=>x/len),d=[(u[0]-u[1])*Math.SQRT1_2,(u[0]+u[1])*Math.SQRT1_2],v=[-d[1],d[0]];
 const lateral=p.map(q=>dot(q,v)),lo=Math.min(...lateral),hi=Math.max(...lateral);
 if(hi-lo<.8)return [];
 const count=Math.min(30,Math.max(1,Math.floor((hi-lo)/(jp?1.0:1.1))));
 const out=[];
 for(let i=0;i<count;i++){
  const station=lo+(hi-lo)*(i+.5)/count,q=v.map(x=>x*station);
  let a=-100,b=100;
  for(const [start,e] of edges){
   const c=sign*cross(e,sub(q,start))-(jp?.24:.12)*Math.hypot(...e),k=sign*cross(e,d);
   if(Math.abs(k)<1e-10){if(c<0){a=101;break;}continue;}
   if(k>0)a=Math.max(a,-c/k);else b=Math.min(b,-c/k);
  }
  if(b-a<.35)continue;
  const pieces=Math.ceil((b-a)/20);
  for(let j=0;j<pieces;j++)out.push([j,j+1].map(k=>q.map((x,n)=>origin[n]+(x+d[n]*(a+(b-a)*k/pieces))/m[n])));
 }
 return out;
}

