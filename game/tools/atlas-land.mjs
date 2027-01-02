// Convert MVT rings into clipped, non-overlapping trapezoids per feature.
// A scan event is also inserted every time an edge meets the crop boundary.
// Rings of courtyards and islands therefore share one even-odd fill rule.
const E=16384,MAX=48000;
const categories=new Map([
 ['residential',1],['suburb',1],['commercial',2],['industrial',2],['retail',2],['railway',2],
 ['farmland',3],['farmyard',3],['orchard',3],['vineyard',3],['agriculture',3],
 ['wood',4],['forest',4],['scrub',4],['grass',5],['park',5],['garden',5],['meadow',5],
 ['pitch',5],['grassland',5],['recreation_ground',5],['school',6],['hospital',6],['university',6],
 ['sand',7],['beach',7],['bare_rock',7],['glacier',8],['ice',8],['wetland',9],['marsh',9],
 ['cemetery',10],['aerodrome',11],['runway',11],['parking',11]
]);
function kind(name,p){
 if(name==='building')return 13;
 if(name==='water')return 12;
 if(name==='park')return 5;
 return categories.get(p.class)??categories.get(p.subclass)??0;
}
const clamp=x=>Math.round(Math.max(0,Math.min(E,x)));
function tessellate(rings,scale,emit,remaining){
 const starts=[],breaks=new Set([0,E]);
 let work=0;
 for(const ring of rings){
  if(ring.length<3)continue;
  let prev=ring.at(-1);
  for(const q of ring){
   if(++work>26000)return;
   let u=prev.x*scale,v=prev.y*scale,s=q.x*scale,t=q.y*scale;prev=q;
   if(!Number.isFinite(u+v+s+t)||v===t)continue;
   if(t<v){[u,s]=[s,u];[v,t]=[t,v];}
   if(t<=0||v>=E)continue;
   const k=(s-u)/(t-v),lo=Math.max(0,v),hi=Math.min(E,t);
   starts.push({lo,hi,u,v,k});breaks.add(lo);breaks.add(hi);
   if(k!==0)for(const side of [0,E]){
    const h=v+(side-u)/k;
    if(h>lo&&h<hi)breaks.add(h);
   }
  }
 }
 if(starts.length<2)return;
 const rows=[...breaks].sort((a,b)=>a-b);
 starts.sort((a,b)=>a.lo-b.lo);
 const active=[];
 let j=0;
 for(let n=1;n<rows.length;++n){
  const a=rows[n-1],b=rows[n],top=clamp(a),bottom=clamp(b);
  while(j<starts.length&&starts[j].lo<=a)active.push(starts[j++]);
  let m=0;
  for(const l of active)if(l.hi>a){
   l.x=l.u+((a+b)*.5-l.v)*l.k;active[m++]=l;
  }
  active.length=m;
  if((work+=m)>350000||remaining<=0)return;
  if(m<2||bottom===top)continue;
  active.sort((u,v)=>u.x-v.x);
  for(let i=0;i+1<m;i+=2){
   const l=active[i],r=active[i+1];
   if(r.x<0||l.x>E)continue;
   const a0=clamp(l.u+(a-l.v)*l.k),a1=clamp(r.u+(a-r.v)*r.k);
   const b0=clamp(l.u+(b-l.v)*l.k),b1=clamp(r.u+(b-r.v)*r.k);
   if(a1<=a0&&b1<=b0)continue;
   emit(top,bottom,Math.min(a0,a1),Math.max(a0,a1),Math.min(b0,b1),Math.max(b0,b1));
   if(--remaining<=0)return;
  }
 }
}
export function landPage(layers,{z,x,y}){
 const groups=Array.from({length:14},()=>[]);
 let total=0,inspected=0;
 // Store the less common, high-contrast water first so dense city tiles
 // cannot exhaust the budget before the shoreline has been reached.
 for(const name of ['water','landcover','landuse','park','building']){
  const layer=layers[name];if(!layer||!(layer.extent>0)||name==='building'&&z<13)continue;
  for(let i=0;i<layer.length&&total<MAX&&inspected<26000;++i,++inspected){
   const f=layer.feature(i);
   if(f.type!==3)continue;
   const k=kind(name,f.properties??{});if(!k)continue;
   const limit=k===12?MAX:k===13?MAX:Math.min(MAX,z>=13?28000:43000);
   if(total>=limit)break;
   const rows=groups[k];
   tessellate(f.loadGeometry(),E/layer.extent,(...row)=>{rows.push(row);total++;},limit-total);
  }
 }
 const data=Buffer.alloc(16+total*13);
 data.write('NRL1');data.writeUInt16LE(z,4);data.writeUInt16LE(x,6);data.writeUInt16LE(y,8);
 data.writeUInt16LE(total,10);data.writeUInt16LE(E,12);
 let offset=16;
 for(let k=1;k<groups.length;k++)for(const row of groups[k]){
  data[offset++]=k;
  for(const val of row){data.writeUInt16LE(val,offset);offset+=2;}
 }
 return data;
}
