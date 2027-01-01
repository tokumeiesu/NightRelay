import {directionalLaneEvidence,mappedCarriagewayWidth,sectionWidth} from './carriageways.mjs';
import {joinedOffsets} from './lane-offset.mjs';
import {landform} from './landform.mjs';
import {cultivate} from './cultivation.mjs';
import {resolve} from 'node:path';
import {mkdir,readFile,stat} from 'node:fs/promises';
import {atomic,sha} from './import-map.mjs';
const credit='OpenStreetMap contributors (ODbL) | https://www.openstreetmap.org/copyright';
const R=20037508.342789244;
const clean=p=>Array.isArray(p)&&p.length===2&&p.every(Number.isFinite)&&Math.abs(p[0])<=180&&Math.abs(p[1])<=85.05;
const key=t=>t.z+'-'+t.x+'-'+t.y;
const near=(x,y,a,b)=>{const dx=b[0]-a[0],dy=b[1]-a[1],u=Math.max(0,Math.min(1,((x-a[0])*dx+(y-a[1])*dy)/Math.max(1e-6,dx*dx+dy*dy)));return Math.hypot(x-a[0]-u*dx,y-a[1]-u*dy);};
const inside=(x,y,ring)=>{let yes=false;
 for(let i=0,j=ring.length-1;i<ring.length;j=i++){
  const [a,b]=ring[i],[c,d]=ring[j];
  if((b>y)!==(d>y)&&x<(c-a)*(y-b)/(d-b)+a)yes=!yes;
 }
 return yes;
};
// A filled terrain cell may not cross a source ring, even when a tiny hole is between sampling points.
const touches=(x,y,h,a,b)=>{
 let lo=0,hi=1;
 for(let i=0;i<2;i++){
  const m=(i===0?x:y)-h,M=m+2*h,D=b[i]-a[i];
  if(Math.abs(D)<1e-9){if(a[i]<m||a[i]>M)return false;continue;}
  const u=(m-a[i])/D,v=(M-a[i])/D;lo=Math.max(lo,Math.min(u,v));hi=Math.min(hi,Math.max(u,v));
  if(lo>hi)return false;
 }
 return true;
};
const edgeHits=(x,y,q,rings)=>rings.some(r=>r.slice(1).some((b,i)=>touches(x,y,q,r[i],b)));
function category(p){
 if(p.power==='generator'&&p['generator:source']==='solar'&&p['generator:method']==='photovoltaic')return 'solar';
 if(p.building==='greenhouse')return 'greenhouse';
 if(p.landuse==='greenhouse_horticulture')return 'horticulture';
 if(p.landuse==='paddy'||(p.landuse==='farmland'&&(p.farmland==='paddy'||p.crop==='rice')))return 'rice';
 if(['orchard','vineyard','farmyard'].includes(p.landuse))return p.landuse;
 if(['meadow','pasture','ranch'].includes(p.landuse)||p.farmland==='pasture'||p.meadow==='pasture')return 'pasture';
 if(['farmland','farm','allotments','plant_nursery'].includes(p.landuse))return 'field';
 if(p.natural==='grassland'||['grass','meadow'].includes(p.landuse)||p.landcover==='grass')return 'grass';

 if(p.natural==='tree')return 'tree';
 if(p.natural==='tree_row')return 'tree_row';
 if(p.natural==='wood'||p.landuse==='forest')return 'forest';
 if(p.highway==='footway'&&p.footway==='sidewalk')return 'sidewalk';
 return '';
}
const num=(x,min,max,def)=>{const v=Number(x);return Number.isFinite(v)&&v>=min&&v<=max?v:def;};
function modular(n){let v=n|0;v=Math.imul(v^(v>>>16),0x7feb352d);v=Math.imul(v^(v>>>15),0x846ca68b);return ((v^(v>>>16))>>>0)/4294967296;}
const playWidth=p=>sectionWidth({class:p.highway,oneway:['yes','1','true','-1'].includes(String(p.oneway)),mappedLanes:directionalLaneEvidence(p).count,mappedWidth:mappedCarriagewayWidth(p)});
export function mappedSidewalkSides(p){
 const allow=(side)=>{const x=p['sidewalk:'+side]??p['sidewalk:both'];return x===undefined?['both',side].includes(p.sidewalk):x==='yes';};
 return [['left',1],['right',-1]].filter(([side])=>allow(side));
}
export function normalizeLandscape(t,doc){
 const features=Array.isArray(doc?.features)?doc.features:[];
 const n=2**t.z,lon=(t.x+.5)*360/n-180,lat=Math.atan(Math.sinh(Math.PI*(1-2*(t.y+.5)/n)))*180/Math.PI,c=Math.cos(lat*Math.PI/180);
 const scale=R/180*c,span=2*R/n*c,half=span*.5;
 const transform=p=>{let dx=p[0]-lon;if(dx>180)dx-=360;if(dx< -180)dx+=360;return [dx*scale,(Math.asinh(Math.tan(p[1]*Math.PI/180))-Math.asinh(Math.tan(lat*Math.PI/180)))*R*c/Math.PI];};
 const inverse=(x,y)=>[(((x/scale+lon+180)%360+360)%360)-180,Math.atan(Math.sinh(y*Math.PI/(R*c)+Math.asinh(Math.tan(lat*Math.PI/180))))*180/Math.PI];
 const road=new Map(),nodes=new Set(),meters=32;
 function at(x,y){return Math.floor(x/meters)+','+Math.floor(y/meters);}
 for(const f of features){
  const p=f.properties??{},g=f.geometry;
  if(!p.highway||['footway','pedestrian','path','steps','cycleway','bridleway'].includes(p.highway)||g?.type!=='LineString'||p.tunnel==='yes'||Number(p.layer)<0)continue;
  const q=g.coordinates;if(!Array.isArray(q)||q.length<2||q.length>4000||!q.every(clean))continue;
  const H=playWidth(p)*.5;
  const xy=q.map(transform);
  for(let i=1;i<xy.length;i++){
   const a=xy[i-1],b=xy[i],len=Math.hypot(a[0]-b[0],a[1]-b[1]);if(len<.01||len>2400)continue;
   for(let j=0,k=Math.ceil(len/12);j<=k;j++){
    const x=a[0]+(b[0]-a[0])*j/k,y=a[1]+(b[1]-a[1])*j/k;
    if(Math.max(Math.abs(x),Math.abs(y))>half+90)continue;
    for(let dy=-1;dy<=1;dy++)for(let dx=-1;dx<=1;dx++){
     const tag=at(x+dx*meters,y+dy*meters);if(!road.has(tag))road.set(tag,[]);road.get(tag).push({a,b,H});
    }
   }
  }
 }
 const safe=(x,y,gap)=>!(road.get(at(x,y))??[]).some(e=>near(x,y,e.a,e.b)<e.H+gap);
 const within=(x,y)=>x>=-half&&y>=-half&&x<half&&y<half;
 const solarSites=features.filter(f=>f.properties?.power==='plant'&&f.properties?.['plant:source']==='solar')
   .flatMap(f=>f.geometry?.type==='Polygon'?[f.geometry.coordinates]:f.geometry?.type==='MultiPolygon'?f.geometry.coordinates:[])
   .filter(p=>p.length&&p.every(r=>r.length>=4&&r.every(clean))).map(p=>p.map(r=>r.map(transform)));
 const isInsideSolar=(q)=>solarSites.some(p=>q.every(([x,y])=>inside(x,y,p[0])&&!p.slice(1).some(r=>inside(x,y,r))));
 const polygonsOf=g=>g?.type==='Polygon'?[g.coordinates]:g?.type==='MultiPolygon'?g.coordinates:[];
 const blocked=new Map();
 for(const f of features){
  const p=f.properties??{};
  if(!(p.building&&p.building!=='no'||p.natural==='water'||p.water||p.waterway==='riverbank'))continue;
  for(const poly of polygonsOf(f.geometry)){
   if(!Array.isArray(poly)||!poly.length||poly.some(r=>!Array.isArray(r)||r.length<4||r.length>8000||!r.every(clean)))continue;
   const rings=poly.map(r=>r.map(transform)),q=rings[0],xs=q.map(a=>a[0]),ys=q.map(a=>a[1]);
   const L=Math.floor(Math.max(-half-32,Math.min(...xs))/meters),H=Math.floor(Math.min(half+32,Math.max(...xs))/meters);
   const B=Math.floor(Math.max(-half-32,Math.min(...ys))/meters),T=Math.floor(Math.min(half+32,Math.max(...ys))/meters);
   for(let j=B;j<=T;j++)for(let i=L;i<=H;i++){const a=i+','+j;if(!blocked.has(a))blocked.set(a,[]);blocked.get(a).push(rings);}
  }
 }
 const open=(x,y,gap)=>safe(x,y,gap)&&!(blocked.get(at(x,y))??[]).some(r=>inside(x,y,r[0])&&!r.slice(1).some(h=>inside(x,y,h)));
 const rows=[],counts={},trees=new Map();
 const coverage=new Set();
 const tree=(kind,id,x,y,p,evidence)=>{
  if(!within(x,y)||!open(x,y,1.8))return;
  const cell=Math.floor(x/3)+','+Math.floor(y/3),rank=evidence==='mapped-tree-point'?3:evidence==='mapped-tree-row'?2:1;
  const old=trees.get(cell);if(old&&old.rank>=rank)return;
  const species=String(p.species??p.genus??'').trim().toLowerCase();
  const type=species==='jacaranda mimosifolia'?'jacaranda':p.leaf_type==='needleleaved'?'needleleaf':p.leaf_type==='broadleaved'?'broadleaf':p.leaf_type==='mixed'?'mixed':'unknown';
  trees.set(cell,{rank,kind,id,x,y,attrs:[num(p.height,2,38,0),type,evidence]});
 };
 const add=(k,id,c0,attr=[])=>{rows.push([k,String(id??'').slice(0,70),c0,...attr]);counts[k]=(counts[k]??0)+1;};
 for(const f of features){
  const p=f.properties??{},g=f.geometry,k=category(p),id=f.id??p['@id'];
  if(g?.type==='LineString'&&['residential','living_street','unclassified','tertiary','secondary','primary','service','trunk'].includes(p.highway)&&!Number(p.layer)&&(!p.bridge||p.bridge==='no')&&(!p.tunnel||p.tunnel==='no')&&!['private','no'].includes(p.access)&&p.foot!=='no'&&g.coordinates?.length>=2&&g.coordinates.length<=200&&g.coordinates.every(clean)){
   const H=playWidth(p)*.5;
   for(const [side,sign] of mappedSidewalkSides(p)){
    const raw=p['sidewalk:'+side+':width']??p['sidewalk:both:width'];const W=num(raw,.65,5,1.65);let off=[];
    try{off=joinedOffsets(g.coordinates.map(transform),(H+W*.5+.18)*sign);}catch{}
    for(let i=1;i<off.length;i++){
     const a=off[i-1],b=off[i],L=Math.hypot(b[0]-a[0],b[1]-a[1]);if(L<.15||L>500)continue;
     const N=Math.ceil(L/4.);for(let j=0;j<N;j++){
      const q=k=>a.map((v,d)=>v+(b[d]-v)*k/N),A=q(j),B=q(j+1),M=q(j+.5);
      if(!within(...M)||![A,M,B].every(P=>open(...P,W*.43)))continue;
      add('sidewalk',String(id)+':tag:'+side,[inverse(...A),inverse(...B)],[W,String(p['sidewalk:'+side+':surface']??'unknown').slice(0,32),raw!=null]);
     }
    }
   }
  }
  if(!k||!g||Number(p.layer)>0||Number(p.layer)<0||p.bridge==='yes'||p.tunnel==='yes')continue;
  if(k==='tree'){
   if(g.type==='Point'&&clean(g.coordinates))tree('tree',id,...transform(g.coordinates),p,'mapped-tree-point');
   continue;
  }
  if(k==='tree_row'){
   if(g.type!=='LineString'||!Array.isArray(g.coordinates)||g.coordinates.length<2||g.coordinates.length>600||!g.coordinates.every(clean))continue;
   let next=3,travel=0,index=0;
   const q=g.coordinates.map(transform);
   for(let i=1;i<q.length;i++){
    const a=q[i-1],b=q[i],d=Math.hypot(b[0]-a[0],b[1]-a[1]);if(d<.01)continue;
    while(next<travel+d&&index<3000){const u=(next-travel)/d;tree('tree',id+':row:'+index++,a[0]+u*(b[0]-a[0]),a[1]+u*(b[1]-a[1]),p,'mapped-tree-row');next+=7;}
    travel+=d;
   }
   continue;
  }
  if(k==='sidewalk'){
   if(['private','no'].includes(p.access)||p.foot==='no')continue;
   if(g.type!=='LineString'||!Array.isArray(g.coordinates)||g.coordinates.length<2||g.coordinates.length>200||!g.coordinates.every(clean))continue;
   const c=g.coordinates,w=num(p.width,.65,8,1.6);
   for(let i=1;i<c.length;i++){
    const A=transform(c[i-1]),B=transform(c[i]),D=Math.hypot(A[0]-B[0],A[1]-B[1]);
    if(D<.15||D>500)continue;
    const parts=Math.ceil(D/5);
    for(let j=0;j<parts;j++){
      const mid=A.map((a,q)=>a+(B[q]-a)*(j+.5)/parts);
      if(!within(...mid)||!safe(...mid,w*.44))continue;
      add('sidewalk',id,[inverse(...A.map((a,q)=>a+(B[q]-a)*j/parts)),inverse(...A.map((a,q)=>a+(B[q]-a)*(j+1)/parts))],[w,String(p.surface??'unknown').slice(0,32),Number(p.width)>0]);
    }
   }
   continue;
  }
  const polygons=g.type==='Polygon'?[g.coordinates]:g.type==='MultiPolygon'?g.coordinates:g.type==='LineString'?[ [g.coordinates] ]:[];
  for(const [part,poly] of polygons.entries()){
   if(!Array.isArray(poly)||!poly.length||poly.some(c=>!Array.isArray(c)||c.length<4||c.length>600||!c.every(clean)||Math.hypot(c[0][0]-c.at(-1)[0],c[0][1]-c.at(-1)[1])>1e-8))continue;
   const rings=poly.map(c=>c.map(transform)),q=rings[0],xs=q.map(c=>c[0]),ys=q.map(c=>c[1]);
   const L=Math.min(...xs),H=Math.max(...xs),B=Math.min(...ys),T=Math.max(...ys);
   if(Math.max(H-L,T-B)>6000||Math.min(H-L,T-B)<1)continue;
   const inPoly=(x,y)=>inside(x,y,q)&&!rings.slice(1).some(h=>inside(x,y,h));
   if(k==='solar'){
    if(p.location==='roof'||p['generator:place']==='roof')continue;
    const ground=p.location==='surface'||['ground','surface'].includes(p['generator:place']);
    if(!ground&&((p.location||p['generator:place'])||!isInsideSolar(q)))continue;
   }
   if(k==='greenhouse'||k==='solar'){
    const corners=q.slice(0,-1);if(rings.length!==1||corners.length<4||corners.length>32)continue;
    const longest=corners.map((p,i)=>[p,corners[(i+1)%corners.length]]).sort((a,b)=>Math.hypot(b[0][0]-b[1][0],b[0][1]-b[1][1])-Math.hypot(a[0][0]-a[1][0],a[0][1]-a[1][1]))[0];
    const ang=Math.atan2(longest[1][1]-longest[0][1],longest[1][0]-longest[0][0]),cs=Math.cos(ang),sn=Math.sin(ang);
    const u=corners.map(([x,y])=>x*cs+y*sn),v=corners.map(([x,y])=>-x*sn+y*cs);
    const u0=Math.min(...u),u1=Math.max(...u),v0=Math.min(...v),v1=Math.max(...v);
    const cx=(u0+u1)*.5*cs-(v0+v1)*.5*sn,cy=(u0+u1)*.5*sn+(v0+v1)*.5*cs;
    if(!within(cx,cy)||!inPoly(cx,cy)||!safe(cx,cy,2)||Math.min(u1-u0,v1-v0)<2||Math.max(u1-u0,v1-v0)>145)continue;
    // Only rectangular buildings with every inset corner and side inside.
    if(![-.45,0,.45].every(a=>[-.45,0,.45].every(b=>inPoly(cx+a*(u1-u0)*cs-b*(v1-v0)*sn,cy+a*(u1-u0)*sn+b*(v1-v0)*cs))))continue;
    if(k==='solar'){
      // One surveyed panel row may be tens of metres long. Retain its exact
      // plan direction but admit small pieces independently to continuous terrain.
      const len=(u1-u0)*.94, wide=(v1-v0)*.94, step=Math.ceil(len/7.6);
      const depth=num(p.height,.3,5,1.3);
      for(let z=0;z<step;z++){
        const off=len*((z+.5)/step-.5);
        const tx=cx+cs*off,ty=cy+sn*off;
        if(!within(tx,ty)||!safe(tx,ty,2))continue;
        add(k,id+':segment:'+z,inverse(tx,ty),[len/step-.09,wide,depth,ang*180/Math.PI]);
      }
    }else add(k,id,inverse(cx,cy),[(u1-u0)*.94,(v1-v0)*.94,num(p.height,2,14,3.6),ang*180/Math.PI]);
    continue;
   }
   if(['orchard','vineyard','farmyard','pasture','field','rice','horticulture'].includes(k)){
    cultivate({rings,kind:k,p,id,part,inverse,within,open,add,half});continue;
   }
   const pitch=k==='forest'?18:k==='rice'?6:k==='grass'?7:8;
   const gx=Math.floor((L+span*t.x)/pitch),gy=Math.floor((B-span*t.y)/pitch);
   for(let J=gy;J<=Math.ceil((T-span*t.y)/pitch);J++)for(let I=gx;I<=Math.ceil((H+span*t.x)/pitch);I++){
    const x=(I+(k==='forest'?.20+.60*modular(I+J*18797):.5))*pitch-span*t.x,y=(J+(k==='forest'?.20+.60*modular(J+I*83497):.5))*pitch+span*t.y;
    if(!within(x,y)||!inPoly(x,y)||!safe(x,y,k==='forest'?2.3:1.4))continue;
    const owner=String(id??'')+':'+part+':'+I+':'+J;
    if(k==='forest'){tree('forest',owner,x,y,p,'mapped-woodland-area');continue;}
    const q=.44*pitch,cell=k+':'+I+':'+J;
    if(coverage.has(cell)||edgeHits(x,y,q,rings)||![-q,0,q].every(dx=>[-q,0,q].every(dy=>within(x+dx,y+dy)&&inPoly(x+dx,y+dy)&&open(x+dx,y+dy,1.0))))continue;
    coverage.add(cell);add(k,owner,inverse(x,y),[1,pitch]);
   }
  }
 }
 for(const {kind,id,x,y,attrs} of trees.values())add(kind,id,inverse(x,y),attrs);
 // Dense sidewalk data must not suppress otherwise complete vegetation.
 const result={schema:2,landCoverRevision:4,tile:{z:t.z,x:t.x,y:t.y},source:credit,rows,counts};
 // Preserve the established row budget independently of the new mask.
 const enrich=landform({features,span,half,transform,inverse,clean,within,safe});
 if(fits({...result,landform:enrich})||!fits(result))result.landform=enrich;
 else result.landform={v:1,events:enrich.events.slice(0,16)};
 if(!fits(result)&&fits({...result,landform:undefined}))delete result.landform;
 if(fits(result))return result;
 const vegetation=rows.filter(r=>r[0]!=='sidewalk');
 const reduced={...result,vegetationOnly:true,rows:vegetation,counts:count(vegetation)};
 if(process.env.NIGHTRELAY_STREET_DEBUG==='1')
  console.warn('Landscape budget: preserved complete vegetation domain:',vegetation.length,'of',rows.length);
 if(vegetation.length&&fits(reduced))return reduced;
 const retained=vegetation.filter(r=>!['rice','field','grass','cultivation'].includes(r[0]));
 const cover=vegetation.filter(r=>['rice','field','grass','cultivation'].includes(r[0]));
 if(!fits({...result,rows:retained}))return null;
 // Preserve all tree and structure observations. Thin visual coverage systematically only on an over-budget tile.
 let stride=2;while(stride<=cover.length*2){const sample=[...retained,...cover.filter((_,i)=>i%stride===0)];
 if(fits({...result,rows:sample}))return {...result,vegetationOnly:true,rows:sample,counts:count(sample),coverSampleStride:stride};
 stride*=2;}return {...result,vegetationOnly:true,rows:retained,counts:count(retained),coverSampleStride:0};
}
const count=rows=>Object.fromEntries([...rows.reduce((m,r)=>m.set(r[0],1+(m.get(r[0])??0)),new Map())]);
const fits=d=>d.rows.length<=13000&&Buffer.byteLength(JSON.stringify(d))<=2300000;
export async function publishLandscape(dir,t,source){
 let data=normalizeLandscape(t,source);if(!data)return false;
 if(data.vegetationOnly){
  // Reuse the complete verified legacy non-vegetation layer if present;
  // if it cannot fit with the new layer, leave the displayed cache untouched.
  const old=resolve(dir,'mapped-landscape-v1',key(t)+'.json');
  try{
   if((await stat(old)).size>2300000)return false;
   const bytes=await readFile(old),digest=(await readFile(old+'.sha256','utf8')).trim();
   const prior=JSON.parse(bytes);
   if(sha(bytes)!==digest||prior.schema!==1||prior.tile?.x!==t.x||prior.tile?.y!==t.y||!Array.isArray(prior.rows)||!String(prior.source).includes('ODbL'))return false;
   const rows=[...prior.rows.filter(r=>Array.isArray(r)&&!['tree','forest','field','rice','grass'].includes(r[0])),...data.rows];
   data={...data,rows,counts:count(rows),retainedLegacySurfaces:true};
   if(!fits(data))return false;
  }catch(e){if(e.code!=='ENOENT')return false;}
 }
 const root=resolve(dir,'mapped-landscape-v2');await mkdir(root,{recursive:true});
 const p=resolve(root,key(t)+'.json'),b=Buffer.from(JSON.stringify(data));await atomic(p,b);await atomic(p+'.sha256',sha(b));return true;
}
