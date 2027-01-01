// Row footprints are grouped for the spatial page stream. The runtime
// subdivides each strip into paint on the same surface as its pavement.
import {parkingCourt} from './parking-surface.mjs';
const valid=p=>Array.isArray(p)&&Number.isFinite(p[0])&&Number.isFinite(p[1]);
const sub=(a,b)=>[a[0]-b[0],a[1]-b[1]];
const dot=(a,b)=>a[0]*b[0]+a[1]*b[1];
const inside=(q,ring)=>{
 let odd=false;
 for(let i=1;i<ring.length;i++){
  const [x,y]=ring[i-1],[u,v]=ring[i];
  if((y>q[1])!==(v>q[1])&&q[0]<(u-x)*(q[1]-y)/(v-y)+x)odd=!odd;
 }
 return odd;
};
function intersects(a,b,x,y,w,h,pad){
 let t=0,u=1;
 for(const [i,m,d] of [[0,x,w],[1,y,h]]){
  const v=b[i]-a[i],lo=m-pad-a[i],hi=m+d+pad-a[i];
  if(Math.abs(v)<1e-7){if(lo>0||hi<0)return false;continue;}
  t=Math.max(t,Math.min(lo/v,hi/v));u=Math.min(u,Math.max(lo/v,hi/v));
  if(t>u)return false;
 }
 return true;
}
function dedicatedSpace(p){
 // Counts for an entire lot do not locate individual reserved bays.
 if(p.amenity!=='parking_space')return '';
 if(['disabled','accessible'].includes(p.parking_space)||['yes','designated','only'].includes(p.disabled))return 'accessible';
 if(['charging','charging_station','electric_vehicle','electric'].includes(p.parking_space)||
    ['designated','only'].includes(p.electric_vehicle)||p.charging_station==='yes')return 'charging';
 if(['car_sharing','carshare','taxi','loading','parent','family','bus','truck'].includes(p.parking_space))return 'reserved';
 return '';
}
export function parkingPaint(features,box){
 const rows=[],surfaces=[],lots=[],blockers=[],spaces=[];
 const inTile=p=>p[0]>=box[0]&&p[0]<box[2]&&p[1]>box[1]&&p[1]<=box[3];
 const unit=[111195*Math.cos((box[1]+box[3])*Math.PI/360),111195];
 const xy=p=>[(p[0]-box[0])*unit[0],(p[1]-box[1])*unit[1]];
 const geo=p=>p.map((v,i)=>Math.round((v/unit[i]+box[i])*1e8)/1e8);
 const cells=new Map();
 const scan=(l,b,r,t,fn)=>{
  for(let i=Math.max(-4,Math.floor(l/32));i<=Math.min(92,Math.floor(r/32));i++)
   for(let j=Math.max(-4,Math.floor(b/32));j<=Math.min(92,Math.floor(t/32));j++)fn(i*128+j);
 };
 function block(a,b,pad,aisle=false,space=false,road=false,drive=false){
  const entry={a,b,pad,aisle,space,road,drive};
  scan(Math.min(a[0],b[0])-pad,Math.min(a[1],b[1])-pad,Math.max(a[0],b[0])+pad,Math.max(a[1],b[1])+pad,k=>{
   if(!cells.has(k))cells.set(k,[]);cells.get(k).push(entry);
  });
 }
 for(const f of features){
  const p=f?.properties,g=f?.geometry,id=String(f?.id??'').replace(/[^a-z0-9]/gi,'').slice(0,36);
  if(!p||!g||!id||p.layer&&+p.layer!==0||p.location==='underground'||p.tunnel&&p.tunnel!=='no'||p.bridge&&p.bridge!=='no'||p.construction||p.disused==='yes')continue;
  if(g.type==='LineString'&&(p.highway||p.railway)&&Array.isArray(g.coordinates)){
   if(['steps','footway','path','cycleway'].includes(p.highway))continue;
   const aisle=p.service==='parking_aisle',pad=Math.min(16,Math.max(1.6,(parseFloat(p.width)||(aisle?5.6:p.highway==='service'?4.4:6.4))*.5));
   for(let i=1;i<g.coordinates.length;i++){
    const a=g.coordinates[i-1],b=g.coordinates[i];if(valid(a)&&valid(b))block(xy(a),xy(b),pad,aisle,false,Boolean(p.highway),
    p.highway==='service'&&p.access!=='no'&&p.motor_vehicle!=='no'&&p.vehicle!=='no');
   }
  }
  if(!['Polygon','MultiPolygon'].includes(g.type))continue;
  const polys=g.type==='Polygon'?[g.coordinates]:g.coordinates;
  if(!Array.isArray(polys))continue;
  for(const [n,poly] of polys.entries()){
   if(!Array.isArray(poly)||!poly.length||!poly.every(r=>Array.isArray(r)&&r.length>=4&&r.length<=1024&&r.every(valid)))continue;
   const rings=poly.map(r=>r.map(xy)),ring=rings[0];
   if(Math.hypot(...sub(ring[0],ring.at(-1)))>.05)continue;
   if(p.amenity==='parking_space'||p.amenity==='parking'){
    if(p.parking&&p.parking!=='surface'||p.surface&&!['asphalt','paved','concrete','concrete:lanes','paving_stones'].includes(p.surface)||
       p.parking_space==='motorcycle'||p.building&&p.building!=='no'||p.access==='no'||p.level&&+p.level!==0)continue;
    const lot={rings,ring,publicLot:['yes','public','customers'].includes(p.access),designation:dedicatedSpace(p),exact:p.amenity==='parking_space',id:'osm:'+id+':'+n};
    if(p.amenity==='parking_space'){spaces.push(lot);for(let i=1;i<ring.length;i++)block(ring[i-1],ring[i],.1,false,true);}
    else lots.push(lot);
   }else if(p.building||p.landuse==='grass'||p.natural==='water'||p.natural==='shrubbery'){
    blockers.push(ring);for(let i=1;i<ring.length;i++)block(ring[i-1],ring[i],.15);
   }
  }
 }
 let budget=54000;
 for(const {rings,ring,id,exact,designation,publicLot} of [...spaces,...lots]){
  if(budget<=0||rows.length>=4200)break;
  if(exact&&ring.length!==5)continue;
  if(exact){
   const q=ring.slice(0,4),l=q.map((p,i)=>Math.hypot(...sub(q[(i+1)%4],p)));
   if(Math.min(...l)<1.6||Math.max(...l)>9)continue;
   if(l[0]>l[1])q.push(q.shift());
   if(designation){
    const middle=i=>q[i].map((v,k)=>(v+q[i+1][k])*.5);
    const front=middle(0),rear=middle(2),choices=new Set();
    scan(front[0]-16,front[1]-16,front[0]+16,front[1]+16,k=>{for(const s of cells.get(k)??[])if(s.aisle)choices.add(s);});
    const gap=(p,{a,b})=>{
     const ab=sub(b,a),ap=sub(p,a),t=Math.max(0,Math.min(1,dot(ap,ab)/Math.max(.0001,dot(ab,ab))));
     return Math.hypot(ap[0]-ab[0]*t,ap[1]-ab[1]*t);
    };
    const nearest=p=>Math.min(Infinity,...[...choices].map(v=>gap(p,v)));
    if(nearest(rear)+.25<nearest(front))q.push(...q.splice(0,2));
   }
   const shape=q.map(geo);
   if(shape.some(inTile))rows.push({kind:'parking-row',id:id+':bay',shape,bays:1,observed:true,
     ...(designation?{designation}:{})});
   continue;
  }
  const xx=ring.map(p=>p[0]),yy=ring.map(p=>p[1]),lo=Math.min(...xx),hi=Math.max(...xx),bot=Math.min(...yy),top=Math.max(...yy);
  if(hi-lo>1400||top-bot>1400||hi-lo<1.6||top-bot<1.6)continue;
  const origin=ring[0],near=new Set();
  scan(lo-8,bot-8,hi+8,top+8,k=>{for(const v of cells.get(k)??[])near.add(v);});
  if(surfaces.length<7800)surfaces.push(...parkingCourt(id,rings,[...near],geo,inTile,7800-surfaces.length,publicLot));
  let longest=0,U=[1,0],ref=null;
  function orient(a,b,priority){
   const d=sub(b,a),l=Math.hypot(...d);if(l<2||l*priority<=longest)return;
   U=d.map(v=>v/l);longest=l*priority;ref=priority>1?a:null;
  }
  for(let i=1;i<ring.length;i++)orient(ring[i-1],ring[i],1);
  for(const v of near)if(v.aisle&&inside(v.a.map((x,i)=>(x+v.b[i])/2),ring))orient(v.a,v.b,500);
  const V=[-U[1],U[0]],to=p=>[dot(sub(p,origin),U),dot(sub(p,origin),V)];
  const from=(x,y)=>[0,1].map(i=>origin[i]+x*U[i]+y*V[i]);
  const fences=[...near].map(v=>({...v,a:to(v.a),b:to(v.b)}));
  const border=rings.map(r=>r.map(to));
  for(const r of border)for(let i=1;i<r.length;i++)fences.push({a:r[i-1],b:r[i],pad:.12});
  const blocked=blockers.filter(r=>r.some(q=>q[0]>=lo-10&&q[0]<=hi+10&&q[1]>=bot-10&&q[1]<=top+10)).map(r=>r.map(to));
  const min=i=>Math.min(...border[0].map(p=>p[i])),max=i=>Math.max(...border[0].map(p=>p[i]));
  const left=min(0),right=max(0),low=min(1),high=max(1);
  const pitch=2.55,depth=Math.min(5.05,Math.max(4.45,high-low-.60)),drive=6.2,period=2*depth+drive;
  const mod=ref?to(ref)[1]:low+depth+drive/2+.32;
  const strip=(x,y,n,d,paint,flip)=>{
   const r=flip?y+d:y,s=flip?y:y+d;
   const shape=[[x,r],[x+n*pitch,r],[x+n*pitch,s],[x,s]].map(v=>geo(from(...v)));
   if(!shape.some(inTile)||rows.length>=4200)return;
   rows.push({kind:'parking-row',id:id+':'+Math.round(x*10)+':'+Math.round(y*10),shape,bays:paint?n:0});
  };
  for(let k=Math.floor((low-mod)/period);mod+k*period<high+period&&budget>0;k++){
   const center=mod+k*period;
   for(const [y,d,paint,flip] of [[center-drive/2,drive,false,false],[center-drive/2-depth,depth,true,true],[center+drive/2,depth,true,false]]){
    if(y<low||y+d>high)continue;
    let run=0,start=0;
    const nearby=fences.filter(v=>Math.min(v.a[1],v.b[1])-v.pad<=y+d&&Math.max(v.a[1],v.b[1])+v.pad>=y);
    const flush=()=>{if(run)strip(start,y,run,d,paint,flip);run=0;};
    for(let x=left+.26,c=0;x+pitch<right&&budget-->0;x+=pitch,c++){
     const mid=[x+pitch*.5,y+d*.5],crossLane=paint&&right-left>55&&c%22>=19;
     const free=inside(mid,border[0])&&!border.slice(1).some(r=>inside(mid,r))&&!blocked.some(r=>inside(mid,r))&&
       !nearby.some(v=>intersects(v.a,v.b,x,y,pitch,d,v.pad));
     if(!free||crossLane){flush();if(free)strip(x,y,1,d,false,false);continue;}
     if(!run)start=x;
     if(++run===10)flush();
    }
    flush();
   }
  }
 }
 return rows.concat(surfaces);
}
