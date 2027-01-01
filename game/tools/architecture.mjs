// Compact, visual-only building kit. No changes to source geometry, heights,
// camera registration or physics. The planner is shared by the cold regional
// scene, later streamed sections and the independently fitted Z17 photo patch.
const clamp=(x,l,h)=>Math.max(l,Math.min(x,h));
const valid=p=>Array.isArray(p)&&p.length===2&&p.every(Number.isFinite);
const storeys=x=>Number.isInteger(x)&&x>0&&x<=150;
const roofTypes={flat:0,gabled:1,gambrel:1,saltbox:1,hipped:2,half_hipped:2,
 'valley-hip':2,mansard:2,pyramidal:3,skillion:4,'parapet-estimate':0};
const roofCode=shape=>typeof shape==='string'&&Object.hasOwn(roofTypes,shape)?roofTypes[shape]:null;
const metric=(r,scale)=>scale===1?r:r.map(v=>[v[0]*scale,v[1]*scale]);
function hash(text){
 let h=2166136261;
 for(let i=0;i<text.length;++i)h=Math.imul(h^text.charCodeAt(i),16777619);
 h=Math.imul(h^(h>>>16),0x45d9f3b);
 return (h^(h>>>16))>>>0;
}
function outline(r){
 let area=0,x=0,y=0,max=0,dx=0,dy=0,indent=0;
 for(let i=0;i<r.length;i++){
  const a=r[i],b=r[(i+1)%r.length],ux=b[0]-a[0],uy=b[1]-a[1],len=ux*ux+uy*uy;
  area+=a[0]*b[1]-a[1]*b[0];x+=a[0];y+=a[1];
  if(len>max){max=len;dx=ux;dy=uy;}
 }
 area*=.5;if(Math.abs(area)<4||max<1)return null;
 const sign=Math.sign(area);area=Math.abs(area);
 const longest=Math.sqrt(max);
 let l=Infinity,t=Infinity,h=-Infinity,bottom=-Infinity;
 for(let i=0;i<r.length;i++){
  const a=r[i],b=r[(i+1)%r.length],p=r[(i+r.length-1)%r.length];
  const u=(dx*a[0]+dy*a[1])/longest,v=(dx*a[1]-dy*a[0])/longest;
  l=Math.min(l,u);h=Math.max(h,u);t=Math.min(t,v);bottom=Math.max(bottom,v);
  if(((a[0]-p[0])*(b[1]-a[1])-(a[1]-p[1])*(b[0]-a[0]))*sign<-.025)indent++;
 }
 const depth=Math.min(h-l,bottom-t),length=Math.max(h-l,bottom-t);
 if(depth<1||!Number.isFinite(length))return null;
 return {x:x/r.length,y:y/r.length,sign,area,depth,length,indent,fill:area/(depth*length),
   axis:[dx/longest,dy/longest],frame:[l,t,h,bottom]};
}

// One spatial index per batch. Long map segments are bucketed along the line,
// not throughout their bounding rectangle. Queries follow the wall normal.
const cell=13,bin=x=>Math.floor(x/cell),key=(x,y)=>x*65536+y;
function contextIndex(objects,roads,project,extent){
 const bins=new Map(),neighbours=new Map();
 function add(table,k,v){const list=table.get(k);if(list)list.push(v);else table.set(k,[v]);}
 function insert(a,b,owner,roadWidth=0){
  if(!valid(a)||!valid(b))return;
  const x=a[0],y=a[1],dx=b[0]-x,dy=b[1]-y;
  if(Math.min(x,b[0])>extent+45||Math.min(y,b[1])>extent+45||
     Math.max(x,b[0])< -extent-45||Math.max(y,b[1])< -extent-45)return;
  const length=Math.hypot(dx,dy);if(length<.035||length>6000)return;
  const segment={x,y,dx,dy,owner,roadWidth,length};
  let i=bin(x),j=bin(y);
  const endX=bin(b[0]),endY=bin(b[1]),sx=Math.sign(dx),sy=Math.sign(dy);
  for(let n=0;n<700;++n){
   add(bins,key(i,j),segment);
   if(i===endX&&j===endY)break;
   const tx=i===endX?Infinity:((i+(sx>0?1:0))*cell-x)/dx;
   const ty=j===endY?Infinity:((j+(sy>0?1:0))*cell-y)/dy;
   if(tx<ty)i+=sx;else j+=sy;
  }
 }
 for(const obj of objects){
  const raw=obj?.ring;if(!Array.isArray(raw)||raw.length<3||raw.length>256||!valid(raw[0]))continue;
  const first=project(raw[0]);
  if(Math.max(Math.abs(first[0]),Math.abs(first[1]))>extent+220||!raw.every(valid))continue;
  const ring=project===identity?raw:raw.map(project);
  for(let i=0;i<ring.length;++i)insert(ring[i],ring[(i+1)%ring.length],obj);
  // Only directly supplied counts or actual heights can inform adjoining houses.
  const measured=Number.isFinite(obj.observedHeight)&&obj.observedHeight>2.3;
  if(!storeys(obj.floors)&&!measured)continue;
  const o=outline(ring);if(!o)continue;
  const levels=storeys(obj.floors)?obj.floors:Math.max(1,Math.round(obj.observedHeight/3.32));
  add(neighbours,key(bin(o.x/4),bin(o.y/4)),{...o,levels});
 }
 for(const r of roads){
  if(!valid(r?.a)||!valid(r.b)||r.bridge||r.tunnel||r.structure||r.level||
     r.class==='motorway'||r.class==='motorway_link'||r.class==='trunk')continue;
  insert(project(r.a),project(r.b),null,Number.isFinite(r.width)?clamp(r.width,1,26):5);
 }
 function localLevels(o){
  let count=0,weight=0;
  const bx=bin(o.x/4),by=bin(o.y/4);
  for(let i=bx-1;i<=bx+1;++i)for(let j=by-1;j<=by+1;++j){
   const entries=neighbours.get(key(i,j));if(!entries)continue;
   for(const n of entries){
    const r=n.area/o.area;if(r<.52||r>1.85)continue;
    const d=(n.x-o.x)**2+(n.y-o.y)**2;if(d<2||d>2500)continue;
    const w=1/(90+d)/(1+Math.abs(Math.log(r))*2);
    weight+=w;count+=w*Math.min(n.levels,10);
   }
  }
  return weight?count/weight:0;
 }
 function trace(x,y,nx,ny,self){
  let i=bin(x),j=bin(y),wall=35,street=35,width=0,alignment=0;
  for(let n=0;n<8;++n){
   const rows=bins.get(key(i,j));
   if(rows)for(const s of rows){
    const det=nx*s.dy-ny*s.dx;if(Math.abs(det)<1e-6)continue;
    const ax=s.x-x,ay=s.y-y;
    const t=(ax*ny-ay*nx)/det;
    if(t<0||t>1)continue;
    const d=(ax*s.dy-ay*s.dx)/det;
    if(d<-.01||d>=Math.min(wall,street))continue;
    if(s.owner){
     // Keep the wing on the opposite side of a courtyard as an obstruction.
     if(d<.035&&(self===s.owner||self.id&&self.id===s.owner.id))continue;
     wall=Math.max(0,d);
    }else if(d>.35){
     street=d;width=s.roadWidth;alignment=Math.abs(det)/s.length;
    }
   }
   const tx=nx===0?Infinity:((i+(nx>0?1:0))*cell-x)/nx;
   const ty=ny===0?Infinity:((j+(ny>0?1:0))*cell-y)/ny;
   if(Math.min(tx,ty)>Math.min(street,wall))break;
   if(tx<ty)i+=Math.sign(nx);else j+=Math.sign(ny);
  }
  return {wall,street:street<wall?street:Infinity,width,alignment};
 }
 return {trace,localLevels};
}
function access(r,sign,index,source){
 let entry=-1,u=.5,best=0,screen=0,roadWidth=0;
 for(let i=0;i<r.length;++i){
  const a=r[i],b=r[(i+1)%r.length],dx=b[0]-a[0],dy=b[1]-a[1],w=Math.hypot(dx,dy);
  if(w<1.55){if(i<24)screen|=1<<i;continue;}
  const nx=sign*dy/w,ny=-sign*dx/w;
  let blocked=0,approach=0,position=.5,seen=0,road=0;
  for(const f of w<3.6?[.5]:[.22,.5,.78]){
   const px=a[0]+f*dx,py=a[1]+f*dy;
   let t=index.trace(px,py,nx,ny,source);
   if(t.wall<1.05)blocked++;
   // An oblique cul-de-sac may miss all perpendicular rays. Try a small
   // cone from the centre of the wall, still testing the entire sight line.
   if(f===.5&&t.wall>2.8&&!Number.isFinite(t.street)){
    for(const flank of [-.42,.42]){
     const c=Math.sqrt(1-flank*flank);
     const side=index.trace(px,py,c*nx-flank*ny,c*ny+flank*nx,source);
     if(side.street<Math.min(22,t.street)&&side.alignment>.48)t={...side,alignment:side.alignment*.65};
    }
   }
   if(t.wall<1.6||!Number.isFinite(t.street)||t.alignment<.25)continue;
   seen++;
   const walk=Math.max(.6,t.street-t.width*.5);
   const rank=(.52+.48*t.alignment)*(f===.5?1.045:1)/(walk+4);
   if(rank>approach){approach=rank;position=f;road=t.width;}
  }
  if(blocked){if(i<24)screen|=1<<i;continue;}
  if(!seen||w<2.3)continue;
  const score=approach*(.6+.4*Math.min(w/9,1))*(.67+.11*seen);
  if(score>best){best=score;entry=i;u=position;roadWidth=road;}
 }
 return {entry,u,screen,roadWidth};
}
const identity=q=>q;

// The recovery worker already sampled the roof interior in a georeferenced
// 5x5 lattice. A coherent pair of bright/dim planes can orient a small,
// previously unshaped pitched roof. This is a visual hypothesis only.
const median=values=>values.sort((a,b)=>a-b)[values.length>>1];
function opticalPitch(row,outline,scale){
 if(!row.roofImageEvidence||row.roofPixelSamples?.length<12||!Array.isArray(row.roofPixelSamples)||
   outline.fill<.89||outline.area>390||outline.depth<4.4||outline.indent>1||
   row.shadowFoldEvidence||row.ridgeMeasured||row.rpcWalls?.some(Boolean)||
   row.facades?.some(Boolean)||row.streetFacade?.length||row.observedWallEdges?.length)return;
 const [dx,dy]=outline.axis,[l,t,r,b]=outline.frame,taps=[];
 for(const tap of row.roofPixelSamples){
  if(!Array.isArray(tap)||tap.length!==3||!Number.isFinite(tap[0])||!Number.isFinite(tap[1])||
     typeof tap[2]!=='string'||!/^#[0-9a-f]{6}$/i.test(tap[2]))continue;
  const x=tap[0]*scale,y=tap[1]*scale;
  const [red,green,blue]=[1,3,5].map(k=>parseInt(tap[2].slice(k,k+2),16));
  const lum=(red+2*green+blue)*.25;
  if(lum<35||lum>238)continue;
  const u=((dx*x+dy*y)-l)/(r-l),v=((-dy*x+dx*y)-t)/(b-t);
  if(u<.055||u>.945||v<.055||v>.945)continue;
  taps.push({xy:[u,v],lum,chroma:[red/lum,blue/lum]});
 }
 if(taps.length<12)return;
 let best=null;
 for(const normal of [0,1]){
  const along=1-normal;
  for(const fraction of [.5,.42,.58]){
   const lo=taps.filter(t=>t.xy[normal]<fraction-.046),hi=taps.filter(t=>t.xy[normal]>fraction+.046);
   const broad=side=>side.length>=5&&side.some(t=>t.xy[along]<.33)&&side.some(t=>t.xy[along]>.67);
   if(!broad(lo)||!broad(hi))continue;
   const a=median(lo.map(t=>t.lum)),z=median(hi.map(t=>t.lum)),contrast=Math.abs(a-z);
   if(contrast<18||Math.min(a,z)/Math.max(a,z)<.46)continue;
   const chroma=i=>Math.abs(median(lo.map(t=>t.chroma[i]))-median(hi.map(t=>t.chroma[i])));
   if(chroma(0)+chroma(1)>.15)continue;
   const deviations=lo.map(t=>Math.abs(t.lum-a)).concat(hi.map(t=>Math.abs(t.lum-z)));
   const deviation=median(deviations);
   if(deviation>contrast*.30||deviations.filter(v=>v>contrast*.6).length>2)continue;
   const score=contrast/(6+deviation)*(lo.length+hi.length)/taps.length;
   if(score<2.1||best&&score<=best.score)continue;
   // across: the reconstruction routine's normal is -axis.
   best={score,direction:(Math.atan2(dx,-dy)*180/Math.PI+(normal?0:90)+360)%360,
      fraction:normal?fraction:1-fraction,run:normal?b-t:r-l};
  }
 }
 return best;
}
function form(row,source){
 const known=row.roofMesh;
 if(known&&Number.isFinite(known.rise)){
  const code=roofCode(known.kind);
  if(code!=null)return code;
  if(known.creases?.length)return known.creases.length>1?2:1;
  if(known.rise<=.35)return 0;
  if(known.profiles?.length){
   const high=known.profiles.filter(s=>s.some(pt=>pt[1]>known.rise*.6)).length;
   return high>=3?4:high===2?1:2;
  }
 }
 if(row.pyramid>0)return 3;
 if(row.surveyPlane)return row.surveyPlane.rise>.55?4:0;
 if(row.observedRoofOnSite||row.rpcRoof)return 0;
 return roofCode(source.roofShape);
}
function buildingType(s,o,levels,shape,site){
 const use=String(s.use??s.subtype??'').toLowerCase().replace(/[-_]/g,' ');
 if(/warehouse|industrial|factory|hangar|workshop|garage|shed|barn|agricultur|farm|logistics/.test(use))return 5;
 if(/apartment|condominium|dormitory|hotel|motel|flats|multi family/.test(use))return 2;
 if(/retail|shop|grocery|restaurant|market|cafe|mixed use|storefront|supermarket/.test(use))return 3;
 if(/office|corporate|business|bank/.test(use))return 4;
 if(/commercial/.test(use))return levels>4?4:3;
 if(/civic|public|temple|museum|religious|sports|church|education|school|hospital|station|parking|university/.test(use))return 6;
 if(/house|detached|bungalow|terrace|villa/.test(use))return 1;
 if(/residential|dwelling/.test(use))return o.area>320||levels>=4?2:1;
 if(s.facadeMaterial==='glass'&&levels>=3)return 4;
 if(o.area>800&&levels<=2&&o.fill>.7)return 5;
 if(shape>0&&levels<=3&&o.area<295)return 1;
 if(levels>=5&&o.area>440&&o.fill>.76)return 4;
 if(o.area>165&&site.roadWidth>=8&&levels<=4&&shape===0)return 3;
 if(levels>3||o.area>235)return 2;
 return 1;
}
function recipe(row,s,o,site,context,seed,composite,span){
 const provisional=row.heightEvidence==='provisional-default-height'&&!row.observedRoofOnSite&&!row.roofMesh;
 const height=composite?(provisional?null:row.height):s.observedHeight??s.mappedHeight??
  (s.cityFootprintEvidence==='openfreemap-odbl-outline-v1'&&!s.floors?s.height:null);
 const hasZ=Number.isFinite(height)&&height>=2.2&&height<=1000;
 const supplied=storeys(s.floors)?s.floors:storeys(row.floors)?row.floors:0;
 const mapped=form(row,s);
 const crease=mapped===null&&composite&&row.recoveredBuilding&&row.visualOnly&&
   !s.roofShape&&!row.roofMesh&&!row.observedRoofOnSite&&!row.surveyPlane?
   opticalPitch(row,o,span):null;
 const measuredRise=row.roofMesh?.rise??row.pyramid;
 const knownRise=Number.isFinite(measuredRise)&&measuredRise>0?measuredRise:
  Number.isFinite(s.roofHeight)&&s.roofHeight>0?s.roofHeight:0;
 const typical=supplied||!hasZ?0:Math.max(1,Math.round((height-knownRise)/3.28));
 let levels=supplied||typical||1;
 const kind=buildingType(s,o,levels,crease?1:mapped,site);
 const step=[0,2.91,3.02,3.62,3.78,5.25,3.8][kind];
 if(!supplied&&!hasZ){
  const nearby=context.localLevels(o);
  const usual=kind===1?(o.area<52?1:o.area<240?2:3):[0,2,4,2,4,1,2][kind];
  const limit=[0,3,9,5,9,2,5][kind];
  levels=clamp(Math.round(nearby ? .68*nearby+.32*usual : usual),1,limit);
 }
 let roof=mapped;
 if(crease&&kind===1&&levels<=3){
  roof=1;
  row.roofPitchHint={direction:+crease.direction.toFixed(3),fraction:crease.fraction,
     method:'roof-interior-tone-split-v1',visualOnly:true};
 }
 if(roof===null){
  const domestic=kind===1&&levels<=3&&o.depth>=2.6&&o.depth<17;
  const seam=kind===5&&levels<=2&&o.fill>.88&&o.depth<22&&o.area<580;
  if(domestic){
   if(o.indent>0||o.depth/o.length>.8)roof=o.indent===0&&o.depth/o.length>.92?3:2;
   else if(o.fill>.85&&s.roofMaterial==='metal'&&o.area<58)roof=4;
   else roof=1;
  }else roof=seam?1:0;
 }
 const pitch=kind===5 ? .085 : roof===4 ? .12 : s.roofMaterial==='metal' ? .154 : .196;
 const expected=knownRise||clamp((row.roofPitchHint&&crease?crease.run:o.depth)*pitch,.54,kind===5?3.6:2.85);
 if(hasZ&&(!supplied||height/supplied<1.95||height/supplied>6.8)){
  const clear=height-(roof?Math.min(expected,height*.26):0);
  levels=clamp(Math.round(clear/step),1,150);
 }
 const room=hasZ?Math.min(height-2.15*levels,height*.42):4;
 const rise=roof?Math.min(expected,room,7):0;
 if(rise<.3)roof=0;
 const moduleWidth=[0,2.47,3.23,3.73,1.65,5.8,3.2][kind];
 const bayWidth=moduleWidth*(.936+(seed%17)*.008)*(o.depth<5.1 ? .87 : 1);
 const finish={brick:1,glass:2,metal:3,concrete:4,stone:5,wood:6,plaster:7};
 const tint=row.roofImageEvidence?row.roofColor:s.roofColor;
 let palette=(seed>>>13)&7;
 if(typeof tint==='string'&&/^#[a-f0-9]{6}$/i.test(tint)){
  const [r,g,b]=[1,3,5].map(k=>parseInt(tint.slice(k,k+2),16));
  // Choose matching trim families. Aerial roof colour is never treated
  // as the measured colour of a vertical wall.
  if(r>g+21&&r>b+25)palette=seed&1?1:6;
  else if(b>r+12||g>r+11)palette=seed&1?3:7;
  else if(Math.max(r,g,b)<92)palette=seed&1?4:5;
 }
 const accent=Object.hasOwn(finish,s.facadeMaterial)?finish[s.facadeMaterial]:palette;
 // Native wire format: family, floors, entry edge and fraction, nominal
 // bay in metres, cap type/rise, trim family, variation and party-wall bits.
 return [kind,levels,site.entry,site.u,+bayWidth.toFixed(2),roof,roof?+rise.toFixed(2):0,accent,seed&65535,site.screen];
}
export function planArchitecture(rows,roads,{span,width=1,patch,tile,mappedProperties,objects=rows}={}){
 if(!Array.isArray(rows)||!rows.length||!(span>0)||!Number.isFinite(span))return;
 const composite=Boolean(patch);
 const project=composite?p=>[p[0]+(4-patch.x%8)*span,p[1]+(4-patch.y%8)*span]:identity;
 const index=contextIndex(objects??[],roads??[],project,span*(composite?1:Math.max(1,width*.5)));
 const ids=new Map();
 if(composite)for(const s of objects??[])if(s?.id)ids.set(s.id,s);
 for(const row of rows){
  if(!Array.isArray(row?.ring)||row.ring.length<3||row.ring.length>256||!row.ring.every(valid))continue;
  const source=mappedProperties?.get(row.ring)??ids.get(row.id)??row;
  const rail=[source.railway,source.use,source.subtype,source.building,source.buildingClass,source.buildingSubtype,source.cityUse,source.tags?.railway,source.tags?.building];
  if(rail.some(v=>typeof v==='string'&&/^(railway_station|station|transportation_station|subway_station|train_station|station_building|railway_terminal)$/i.test(v))){
   row.railStation=true;
   const label=source.stationName??source.name??source.mapLabel??source.cityName;
   if(typeof label==='string')row.stationName=label.slice(0,78);
  }
  if(row.roofPitchHint)delete row.roofPitchHint;
  const ring=metric(row.ring,composite?span:1);
  const o=outline(ring);if(!o)continue;
  const anchor=patch??tile;
  const m=patch?8:1;
  const x=patch?patch.x+o.x/span:((tile?.x??0)+.5+o.x/span);
  const y=patch?patch.y+o.y/span:((tile?.y??0)+.5+o.y/span);
  const id=source.appearanceSourceId??source.id??row.id;
  const stable=id?String(id):anchor?[Math.round(x*1000/m),Math.round(y*1000/m)].join('/'):
     [Math.round(o.x),Math.round(o.y)].join('/');
  row.assetPlan=recipe(row,source,o,access(ring,o.sign,index,source),index,hash(stable),composite,span);
 }
}
