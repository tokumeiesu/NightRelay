// Work in the tile's metric frame. Walk all rings together using an
// even/odd scan so inner yards, drainage basins and islands stay empty.
export function cultivate({rings,kind,p,id,part,inverse,within,open,add,half}){
 const outer=rings[0];let axis=0,long=0;
 for(let i=1;i<outer.length;i++){
  const x=outer[i][0]-outer[i-1][0],y=outer[i][1]-outer[i-1][1];
  if(x*x+y*y>long){long=x*x+y*y;axis=Math.atan2(y,x);}
 }
 const tagged=Number(p['crop:direction']??p['tree_row:direction']);
 if(Number.isFinite(tagged)&&tagged>=0&&tagged<360)axis=(90-tagged)*Math.PI/180;
 const c=Math.cos(axis),s=Math.sin(axis),pt=(u,v)=>[u*c-v*s,u*s+v*c];
 const q=rings.map(r=>r.map(([x,y])=>[x*c+y*s,y*c-x*s]));
 const crop=String(p.crop??p.trees??p.produce??p.livestock??p.animal??'').toLowerCase().replace(/[^a-z_;]/g,'').slice(0,30);
 const source=String(id??'parcel')+':'+part;
 const low=Math.min(...q[0].map(a=>a[1])),high=Math.max(...q[0].map(a=>a[1]));
 const band=kind==='orchard'?5.2:kind==='vineyard'?4.8:kind==='rice'?7:kind==='farmyard'?6:10;
 const count=Math.max(1,Math.ceil((high-low)/band)),dy=(high-low)/count;
 if(dy<1.3)return;
 function chords(y){
  const hits=[];
  for(const r of q)for(let i=1;i<r.length;i++){
   const [x1,y1]=r[i-1],[x2,y2]=r[i];
   if((y1>y)!==(y2>y))hits.push(x1+(x2-x1)*(y-y1)/(y2-y1));
  }
  hits.sort((a,b)=>a-b);
  const pairs=[];
  for(let i=1;i<hits.length;i+=2)pairs.push([hits[i-1],hits[i]]);
  return pairs;
 }
 const share=(a,b)=>{
  const ranges=[];let i=0,j=0;
  while(i<a.length&&j<b.length){
   const l=Math.max(a[i][0],b[j][0]),r=Math.min(a[i][1],b[j][1]);
   if(r-l>1.45)ranges.push([l,r]);
   if(a[i][1]<b[j][1])i++;else j++;
  }
  return ranges;
 };
 const limit=half*1.42;
 let budget=26000;
 function place(l,r,b,t,depth,rowIndex){
  if(r-l<1.45||t-b<1.25||budget--<=0)return;
  const x=(l+r)/2,y=(b+t)/2;
  if(Math.abs(x)>limit+30||Math.abs(y)>limit+12)return;
  let ok=true;const nx=Math.ceil((r-l)/2.8),ny=Math.ceil((t-b)/2.8);
  for(let j=0;j<=ny&&ok;j++)for(let i=0;i<=nx;i++){
   const [a,d]=pt(l+(r-l)*i/nx,b+(t-b)*j/ny);
   if(!within(a,d)||!open(a,d,1.2)){ok=false;break;}
  }
  if(!ok){
   if(depth>4)return;
   if(r-l>t-b){place(l,x,b,t,depth+1,rowIndex);place(x,r,b,t,depth+1,rowIndex);}
   else {place(l,r,b,y,depth+1,rowIndex);place(l,r,y,t,depth+1,rowIndex);}
   return;
  }
  const [mx,my]=pt(x,y);
  const xy=inverse(mx,my).map(a=>Math.round(a*1e8)/1e8);
  add('cultivation',source+':'+rowIndex+':'+Math.round(x*10)+':'+Math.round(y*10),xy,
   [+(r-l).toFixed(2),+(t-b).toFixed(2),+(axis*180/Math.PI).toFixed(3),kind,crop,rowIndex,
    +(b-low<.12)+2*(high-t<.12),+(l%5.2).toFixed(3),String(p.livestock??p.animal??p.produce??'').toLowerCase().replace(/[^a-z_;]/g,'').slice(0,30)]);
 }
 for(let i=0;i<count&&budget>0;i++){
  const b=low+i*dy,t=b+dy;
  if(t<-limit||b>limit)continue;
  // Scan at every slope break, including the ends of holes.
  let segments=share(chords(b+.015),chords(t-.015));
  for(const r of q)for(const [,y] of r)if(y>b+.015&&y<t-.015)
    segments=share(share(segments,chords(y-.002)),chords(y+.002));
  for(const [l,r] of segments){
   const n=Math.max(1,Math.ceil((r-l)/42));
   for(let j=0;j<n;j++)place(l+j*(r-l)/n,l+(j+1)*(r-l)/n,b,t,0,i);
  }
 }
}
