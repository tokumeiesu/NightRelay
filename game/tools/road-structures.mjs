// Topology in local metric coordinates (east, south). Structure locations
// come from the map. Deck clearances and pier spacing are inferred.
import {normalizeWidth} from './carriageways.mjs';
const length=(a,b)=>Math.hypot(b[0]-a[0],b[1]-a[1]);
const mix=(a,b,t)=>[a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t];
const mm=x=>Math.round(x*1000)/1000;
const dot=(a,b)=>a[0]*b[0]+a[1]*b[1];
const sub=(a,b)=>[a[0]-b[0],a[1]-b[1]];
const valid=p=>Array.isArray(p)&&p.length===2&&p.every(Number.isFinite);
const pedestrian=new Set(['steps','footway','path','cycleway','pedestrian']);
function kind(r){
 if(r.tunnel)return r.tunnelEvidence==='mapped-tunnel-flag'?'tunnel':'unknown';
 if(r.bridge)return pedestrian.has(r.class)?'footbridge':'bridge';
 return 'ground';
}
function atEnd(e,v){return e.a===v?e.b:e.a}
function away(e,v){return e.a===v?e.unit:[-e.unit[0],-e.unit[1]]}
function node(index,key,p){
 let n=index.get(key);
 if(!n){n={p,links:[]};index.set(key,n)}
 return n;
}
// A scoped flag can leave a centimetre-sized sliver at a source vertex.
// Weld only near-coincident endpoints. Crossing centre lines are never nodes.
function topology(roads){
 const cells=new Map(),edges=[];
 function vertex(p){
  const x=Math.floor(p[0]*10),y=Math.floor(p[1]*10);
  for(let i=x-1;i<=x+1;i++)for(let j=y-1;j<=y+1;j++){
   const bucket=cells.get(i+','+j);
   if(bucket)for(const v of bucket)if(length(v.p,p)<.065)return v;
  }
  const v={p,links:[]},k=x+','+y;
  if(!cells.has(k))cells.set(k,[]);
  cells.get(k).push(v);return v;
 }
 for(const r of roads){
  if(!valid(r.a)||!valid(r.b)||!(r.width>0)||length(r.a,r.b)<.065)continue;
  const a=vertex(r.a),b=vertex(r.b),l=length(a.p,b.p);if(l<.065)continue;
  r.a=a.p;r.b=b.p;
  const e={a,b,l,r,kind:kind(r),unit:sub(b.p,a.p).map(d=>d/l)};
  a.links.push(e);b.links.push(e);edges.push(e);
 }
 // A stacked interchange can use the same horizontal vertex on two
 // distinct through alignments. Preserve the mapped layers at that vertex.
 const visited=new Set();
 for(const e of edges)for(const v of [e.a,e.b]){
  if(visited.has(v)||v.links.length<4)continue;
  visited.add(v);
  const levels=new Map();
  for(const link of v.links){
   const k=link.kind==='bridge'?link.r.level||1:link.kind==='footbridge'?'walk':link.kind==='tunnel'?'tube':0;
   if(!levels.has(k))levels.set(k,[]);levels.get(k).push(link);
  }
  const passes=links=>links.some((x,i)=>links.slice(i+1).some(y=>dot(away(x,v),away(y,v))<-.77));
  if(levels.size<2)continue;
  const stack=[...levels.keys()].filter(k=>typeof k==='number'&&k>0).length>1;
  if(!stack&&![...levels.values()].every(passes))continue;
  for(const links of levels.values()){
   const independent={p:v.p,links};
   for(const link of links)link[link.a===v?'a':'b']=independent;
   visited.add(independent);
  }
 }
 return edges;
}

function distanceTo(p,a,b){
 const ab=sub(b,a),t=Math.max(0,Math.min(1,dot(sub(p,a),ab)/Math.max(.00001,dot(ab,ab))));
 return length(p,mix(a,b,t));
}
function crosses(a,b,c,d){
 const side=(a,b,p)=>(b[0]-a[0])*(p[1]-a[1])-(b[1]-a[1])*(p[0]-a[0]);
 return side(a,b,c)*side(a,b,d)<=0&&side(c,d,a)*side(c,d,b)<=0&&
 [0,1].every(i=>Math.max(a[i],b[i])>=Math.min(c[i],d[i])&&Math.max(c[i],d[i])>=Math.min(a[i],b[i]));
}
// Index surface corridors to avoid obstructing roads below an elevated way.
function surfaceIndex(edges,kind='ground'){
 const grid=new Map(),key=p=>Math.floor(p[0]/32)+','+Math.floor(p[1]/32);
 for(const e of edges)if(e.kind===kind){
  const n=Math.ceil(e.l/12);
  for(let i=0;i<=n;i++){
   const k=key(mix(e.a.p,e.b.p,i/n));if(!grid.has(k))grid.set(k,new Set);
   grid.get(k).add(e);
  }
 }
 return p=>{
  const near=new Set();
  for(let i=-1;i<=1;i++)for(let j=-1;j<=1;j++){
   const list=grid.get(key([p[0]+32*i,p[1]+32*j]));
   if(list)for(const e of list)near.add(e);
  }
  return near;
 };
}

// A positive mapped layer alone may be a car-park floor. Promote a connected
// run only when it crosses a lower motor road or joins a mapped deck of the
// same level. Reject dead-end platforms and ambiguous shared junctions.
function restoreMappedLayers(edges){
 const hint=e=>e.kind==='ground'&&!pedestrian.has(e.r.class)&&e.r.class!=='track'&&
  !e.r.underConstruction&&Number.isInteger(e.r.mappedLayerHint)&&e.r.mappedLayerHint>0&&
  e.r.mappedLayerHint<=5?e.r.mappedLayerHint:0;
 if(!edges.some(hint))return false;
 const bySurface=surfaceIndex(edges),seen=new Set();
 const cross=(u,v)=>u[0]*v[1]-u[1]*v[0];
 const promoted=new Set();
 for(const first of edges){
  const level=hint(first);
  if(!level||seen.has(first))continue;
  const set=[first];seen.add(first);
  let supported=false,run=0,through=0;
  for(let i=0;i<set.length;i++){
   const e=set[i];run+=e.l;
   for(const v of [e.a,e.b]){
    const peers=v.links.filter(q=>q!==e);
    for(const other of peers){
     if(other.kind==='bridge'&&(other.r.level||1)===level&&dot(away(e,v),away(other,v))<-.35)supported=true;
     if(hint(other)===level&&!seen.has(other)){set.push(other);seen.add(other);}
    }
    if(peers.some(q=>!hint(q)&&!pedestrian.has(q.r.class)&&dot(away(e,v),away(q,v))<-.70))through++;
    // A vertex may be sampled on each road at an unconnected crossing.
    const lower=peers.filter(q=>q.kind==='ground'&&!hint(q)&&!pedestrian.has(q.r.class));
    if(peers.some(q=>hint(q)===level&&dot(away(e,v),away(q,v))<-.7)&&
       lower.some((q,k)=>lower.slice(k+1).some(t=>dot(away(q,v),away(t,v))<-.7&&Math.abs(cross(q.unit,e.unit))>.29)))supported=true;
   }
   const checked=new Set();
   for(let d=0;d<=e.l+12&&!supported;d+=12){
    for(const other of bySurface(mix(e.a.p,e.b.p,Math.min(1,d/e.l)))){
     if(checked.has(other)||other===e||hint(other)>=level||pedestrian.has(other.r.class)||
        other.r.class==='track'||other.r.underConstruction)continue;
     checked.add(other);
     const den=cross(e.unit,other.unit);
     if(Math.abs(den)<.25)continue;
     const offset=sub(other.a.p,e.a.p);
     const u=cross(offset,other.unit)/den,v=cross(offset,e.unit)/den;
     if(u<-.005||u>e.l+.005||v<-.005||v>other.l+.005)continue;
     const inner=(s,l)=>s>.18&&s<l-.18;
     if(inner(u,e.l)&&inner(v,other.l)){supported=true;break;}
     // A sampled vertex may intersect the middle of the other span.
     if(inner(u,e.l)!==inner(v,other.l)){
      const line=inner(u,e.l)?other:e,at=inner(u,e.l)?v:u;
      const node=at<line.l*.5?line.a:line.b;
      if(node.links.some(p=>p!==line&&hint(p)===hint(line)&&dot(away(line,node),away(p,node))<-.74)){
       supported=true;break;
      }
     }
    }
   }
  }
  if(supported&&run>4.5&&(through>0||set.some(q=>q.r.class!=='service'||q.r.ramp||q.r.deckWay)))
   for(const e of set)promoted.add(e);
 }
 for(const e of promoted){
  e.r.bridge=true;e.r.level=hint(e);e.r.bridgeEvidence='layer-with-lower-crossing';
 }
 return promoted.size>0;
}
// A short unclassified interval is common at snapped bridge joins. Only span
// it between two compatible surveyed alignments. Never follow a side road,
// cross an intersection, or use XY overlap alone as evidence of a bridge.
function joinDeckIntervals(edges){
 const explicit=e=>e.kind==='bridge'&&['mapped-bridge-flag','osm-bridge-alignment','layer-with-lower-crossing'].includes(e.r.bridgeEvidence);
 const seen=new Set(),filled=[];
 for(const head of edges){
  if(!explicit(head)||head.r.riseEvidence==='surveyed-deck-profile')continue;
  for(const start of [head.a,head.b]){
   let end=start,last=head,run=0;
   const gap=[],level=head.r.level||1;
   for(let i=0;i<24&&end.links.length===2;i++){
    const current=end.links.find(e=>e!==last);if(!current)break;
    const r=current.r;
    if(dot(away(last,end),away(current,end))>-.89||r.class!==head.r.class||
       r.tunnel||r.underConstruction||r.tunnelGroup||r.riseEvidence==='surveyed-deck-profile'||
       Math.min(last.r.width,r.width)<.68*Math.max(last.r.width,r.width))break;
    if(explicit(current)){
     if(!gap.length||(r.level||1)!==level||current===head)break;
     const sameWay=r.deckWay&&r.deckWay===head.r.deckWay;
     if(run>(sameWay?30.:12.5))break;
     if(!sameWay&&(!!r.ramp!==!!head.r.ramp||Math.abs(dot(current.unit,head.unit))<.90))break;
     filled.push({gap,level});break;
    }
    if(current.kind!=='ground'||seen.has(current)||r.structure||
       r.mappedLayerHint&&r.mappedLayerHint!==level||r.junctionA||r.junctionB||
       r.class==='service'||r.class==='track'||pedestrian.has(r.class))break;
    if(r.deckWay&&r.deckWay!==head.r.deckWay||!!r.ramp!==!!head.r.ramp||run+current.l>30)break;
    gap.push(current);seen.add(current);run+=current.l;
    end=atEnd(current,end);last=current;
   }
  }
 }
 for(const {gap,level} of filled)for(const e of gap){
  e.r.bridge=true;e.r.level=level;e.r.approachEvidence='bounded-gap-between-decks';
 }
 return filled.length>0;
}
// Short mapped spans commonly end at the abutments. A clearance ramp
// confined to the span then sinks into crossing traffic. Borrow only a
// continuous, unbranched continuation. Never connect two lines merely
// because their projections intersect.
function approachRuns(roads,edges,onBorder){
 const ground=surfaceIndex(edges),upper=surfaceIndex(edges,'bridge');
 const requests=new Map();
 const cross2=(a,b)=>a[0]*b[1]-a[1]*b[0];
 const eligible=e=>e&&e.kind==='ground'&&!pedestrian.has(e.r.class)&&e.r.class!=='track'&&
   !e.r.structure&&!e.r.tunnelGroup&&!e.r.underConstruction;
 for(const first of edges){
  if(first.kind!=='bridge'||!['mapped-bridge-flag','osm-bridge-alignment','layer-with-lower-crossing'].includes(first.r.bridgeEvidence))continue;
  for(const root of [first.a,first.b]){
   if(root.links.length!==2||onBorder(root.p,first.r))continue;
   const lead=root.links.find(x=>x!==first);
   if(!eligible(lead)||dot(away(first,root),away(lead,root))>-.83)continue;
   const grade=Math.max(1,first.r.level||1);
   // Faster approaches get a more gradual transition if a continuous
   // extension is available. The clearance solver uses the identical grade.
   const maxRun=grade*5.9/deckGrade(first.r)+15;
   let needed=0,travel=0,from=root,cur=first;
   for(let n=0;n<130&&cur&&travel<maxRun;n++){
    const far=atEnd(cur,from),dir=away(cur,from),checked=new Set();
    const samples=Math.ceil(Math.min(cur.l,maxRun-travel)/16);
    for(let j=0;j<=samples;j++){
     const p=mix(from.p,far.p,Math.min(1,16*j/cur.l));
     for(const other of [...ground(p),...upper(p)]){
      if(other===cur||checked.has(other)||other.kind==='bridge'&&(other.r.level||1)>=grade||
         other.a===root||other.b===root||other.a===from||other.b===from||other.a===far||other.b===far)continue;
      checked.add(other);
      const den=cross2(dir,other.unit);
      if(Math.abs(den)<.23)continue;
      const q=sub(other.a.p,from.p);
      const x=cross2(q,other.unit)/den,y=cross2(q,dir)/den;
      if(x<-.01||x>cur.l+.01||y<-.01||y>other.l+.01)continue;
      const start=travel+Math.max(0,x)-Math.min(22,(other.r.width*.5+1.)/Math.abs(den));
      needed=Math.max(needed,maxRun-15-start);
     }
    }
    travel+=cur.l;
    if(far.links.length!==2)break;
    const next=far.links.find(e=>e!==cur);
    if(next.kind!=='bridge'||(next.r.level||1)!==grade)break;
    from=far;cur=next;
   }
   let last=first,v=root;
   for(let n=0;needed>.25&&n<80;n++){
    const options=v.links.filter(e=>e!==last);
    if(options.length!==1)break;
    const e=options[0];
    const continuous=e.r.class===first.r.class&&dot(away(last,v),away(e,v))<-.925&&
       !e.r.junctionA&&!e.r.junctionB&&!(e.r.mappedLayerHint&&e.r.mappedLayerHint!==grade);
    if(!eligible(e)||!(e.r.ramp||continuous)||dot(away(last,v),away(e,v))>-.84||
       e.r.width<first.r.width*.58||e.r.width>first.r.width*1.7)break;
    const end=atEnd(e,v);
    const take=Math.min(needed,e.l);
    const w=requests.get(e.r)??{a:0,b:0,level:grade};
    if(w.level!==grade)break;
    const side=e.a===v?'a':'b';w[side]=Math.max(w[side],take);requests.set(e.r,w);
    needed-=take;last=e;v=end;
    if(onBorder(v.p,e.r)&&v.links.length<2)break;
   }
  }
 }
 if(!requests.size)return roads;
 let extra=20000-roads.length;
 return roads.flatMap(r=>{
  const runs=requests.get(r);if(!runs)return [r];
  const l=length(r.a,r.b);
  const ramp=(a,b)=>({...r,a,b,bridge:true,level:runs.level,approachEvidence:r.ramp?'mapped-ramp-to-verified-bridge':'continuous-approach-to-mapped-crossing'});
  if(runs.a+runs.b>=l-.15)return [ramp(r.a,r.b)];
  const count=Number(runs.a>0)+Number(runs.b>0);
  if(extra<count)return [r];
  extra-=count;
  const left=mix(r.a,r.b,runs.a/l),right=mix(r.b,r.a,runs.b/l);
  return [...(runs.a?[ramp(r.a,left)]:[]),{...r,a:left,b:right},...(runs.b?[ramp(right,r.b)]:[])];
 });
}

// A short, nearly tangential exit gets an inner-edge taper only on its
// own pavement. Approaches on different levels never form a painted fork.
function markGore(v){
 if(v.links.length!==3)return;
 const list=v.links;
 if(list.some(e=>e.r.structure!=='bridge'||!['motorway','trunk','primary'].includes(e.r.class)))return;
 const pairs=[];
 for(let i=0;i<2;i++)for(let j=i+1;j<3;j++){
  const a=list[i],b=list[j],c=list[3-i-j];
  const u=away(a,v),w=away(b,v),z=away(c,v);
  const cosine=dot(u,w);
  if(cosine<.63||cosine>.9998||Math.max(dot(u,z),dot(w,z))>-.53)continue;
  const ramp=a.r.ramp!==b.r.ramp?(a.r.ramp?a:b):dot(u,z)>dot(w,z)?a:b;
  const main=ramp===a?b:a;
  pairs.push({ramp,main,angle:Math.acos(cosine)});
 }
 if(pairs.length!==1)return;
 const {ramp,main,angle}=pairs[0];
 const u=away(ramp,v),w=away(main,v),side=Math.sign(u[0]*w[1]-u[1]*w[0]);
 const run=Math.min(49,Math.max(12,(main.r.width+ramp.r.width)*.51/Math.sin(angle)));
 let e=ramp,node=v,s=0;
 for(let n=0;n<48&&e&&s<run;n++){
  const r=e.r,forward=e.a===node;
  if(r.gore||r.structure!=='bridge'||r.width<4.2||dot(away(e,node),u)<.72)break;
  r.gore=[forward?side:-side,mm(forward?s:s+e.l),mm(forward?s+e.l:s),mm(run)];
  s+=e.l;node=atEnd(e,node);e=node.links.length===2?node.links.find(x=>x!==e):null;
 }
}

function deckGrade(road){
 return road.ramp?.11:(road.class==='motorway'||road.class==='trunk')?.091:.125;
}
// Find the approaches that actually lose clearance over a lower road.
// Re-evaluate only their downhill paths. Long ramps keep their gentler grade.
// No XY-only crossing is promoted here: both edges already have a role.
function constrainedApproaches(edges,ground){
 const over=surfaceIndex(edges,'bridge'),tight=new Set(),visited=new Set();
 const cross=(a,b)=>a[0]*b[1]-a[1]*b[0];
 const height=(e,u)=>Math.min(Math.max(e.cap,e.a.bridge.h,e.b.bridge.h),
       e.a.bridge.h+u*e.grade,e.b.bridge.h+(e.l-u)*e.grade);
 const lowerPath=(e,end)=>{
  const todo=[end];
  tight.add(e);
  for(let j=0;j<todo.length;j++){
   const v=todo[j];
   if(!v.bridge||v.bridge.ground||visited.has(v))continue;
   visited.add(v);
   for(const q of v.bridge.same){
    const t=atEnd(q,v);
    if(t.bridge.h+.0001>=v.bridge.h||t.bridge.h+q.l*q.grade>v.bridge.h+.025)continue;
    tight.add(q);todo.push(t);
   }
  }
 };
 for(const e of edges){
  if(e.kind!=='bridge'||e.r.riseEvidence==='surveyed-deck-profile')continue;
  if(Math.min(e.a.bridge.h,e.b.bridge.h)>=e.cap-.002)continue;
  const seen=new Set();
  const steps=Math.ceil(e.l/23);
  for(let j=0;j<=steps;j++){
   const p=mix(e.a.p,e.b.p,j/steps);
   for(const f of [...ground(p),...over(p)]){
    if(f===e||seen.has(f)||f.r.underConstruction||pedestrian.has(f.r.class)||
       f.r.class==='track'||f.kind==='bridge'&&f.cap>=e.cap||e.a===f.a||e.a===f.b||e.b===f.a||e.b===f.b)continue;
    seen.add(f);
    const den=cross(e.unit,f.unit);if(Math.abs(den)<.18)continue;
    const d=sub(f.a.p,e.a.p),u=cross(d,f.unit)/den,v=cross(d,e.unit)/den;
    if(u<-.01||v<-.01||u>e.l+.01||v>f.l+.01)continue;
    const extra=Math.min(24.,(f.r.width*.5+.85)/Math.abs(den));
    const required=Math.min(e.cap,(f.kind==='bridge'?height(f,Math.max(0,Math.min(f.l,v))):0)+5.88);
    for(const x of [Math.max(0,u-extra),Math.min(e.l,u+extra)]){
     if(height(e,x)+.02>=required)continue;
     if(e.a.bridge.h+e.grade*x<required)lowerPath(e,e.a);
     if(e.b.bridge.h+e.grade*(e.l-x)<required)lowerPath(e,e.b);
    }
   }
  }
 }
 return tight;
}
function decks(edges,onBorder,groundIndex){
 // A shared vertex has just one elevation, including ramps which change
 // mapped layer. Propagate the grade constraint from all landings together.
 for(const type of ['bridge','footbridge']){
  const queue=[],isFoot=type==='footbridge';
  for(const e of edges)if(e.kind===type){
   e.cap=isFoot?5.3:5.9*Math.max(1,Math.min(e.r.level||1,5));
   e.grade=isFoot?(e.r.class==='steps'?.55:.36):deckGrade(e.r);
   for(const v of [e.a,e.b])if(!v[type]){
    const same=v.links.filter(x=>x.kind===type);
    const street=v.links.some(x=>x.kind==='ground'&&!pedestrian.has(x.r.class));
     const ground=same.length===1&&(!onBorder(v.p,e.r)||street)||!isFoot&&street&&same.length===2&&
       dot(away(same[0],v),away(same[1],v))>-.62;
    const cap=isFoot?5.3:5.9*Math.max(1,...same.map(x=>Math.min(x.r.level||1,5)));
    v[type]={same,h:ground?0:cap,queued:true,ground};queue.push(v);
   }
  }
  const solve=()=>{
   for(let i=0;i<queue.length;i++){
    const v=queue[i],state=v[type];state.queued=false;
    for(const e of state.same){
     const other=atEnd(e,v),n=other[type],h=state.h+e.grade*e.l;
     if(n.h>h+.0001){n.h=h;if(!n.queued){n.queued=true;queue.push(other)}}
    }
   }
  };
  const nodes=queue.slice();
  solve();
  if(!isFoot&&nodes.length){
   const tight=constrainedApproaches(edges,groundIndex);
   let changed=false;
   for(const e of tight)if(e.grade<.125&&e.r.riseEvidence!=='surveyed-deck-profile'){
    e.grade=.125;changed=true;
   }
   if(changed){
    queue.length=0;
    for(const v of nodes){
     const state=v[type];
     state.h=state.ground?0:Math.max(...state.same.map(e=>e.cap));
     state.queued=true;queue.push(v);
    }
    solve();
   }
  }
 }
}

// Only complete unbranched mapped tubes are eligible. Both approach cuts,
// cover and exit must fit the same independently streamed section.
function tubes(edges,onBorder,tiles,near){
 const seen=new Set(),mappedTunnels=surfaceIndex(edges,'tunnel');
 for(const first of edges){
  if(first.kind!=='tunnel'||seen.has(first))continue;
  const group=new Set([first]),ends=new Set(),section=first.r.tileSection;
  let total=0,valid=true;
  for(const e of group){
   seen.add(e);total+=e.l;
   if(e.r.tileSection!==section)valid=false;
   for(const v of [e.a,e.b]){
    if(onBorder(v.p,e.r,e.r.width/2+2))valid=false;
    const inside=v.links.filter(x=>x.kind==='tunnel');
    if(inside.length===1){
     const approaches=v.links.filter(x=>x.kind==='ground'&&x.r.tileSection===section&&dot(away(e,v),away(x,v))<-.65);
     if(v.links.length!==2||approaches.length!==1)valid=false;ends.add(v);
    }else if(inside.length!==2||v.links.length!==2)valid=false;
    for(const x of inside)group.add(x);
   }
  }
  if(!valid||ends.size!==2||total<8)continue;
  const [start,end]=ends,tile=tiles[section]??tiles[0]??{};
  if(length(start.p,end.p)<first.r.width+2)continue;
  const name=[tile.z,tile.x,tile.y,...[start,end].map(v=>v.p.map(mm).join(',')).sort()].join('/');
  // Mapped tunnel spans often end directly beneath a cross street. Prefer
  // digging the approaches outside those spans, on the source alignment.
  const approach=v=>{
   const edge=v.links.find(e=>e.kind==='ground');
   const amount=edge.tube?0:Math.min(50,edge.l);
   const point=mix(v.p,atEnd(edge,v).p,amount/edge.l);
   return {edge,amount:onBorder(point,edge.r,edge.r.width/2+2)?0:amount};
  };
  const enter=approach(start),exit=approach(end);
  if(enter.edge===exit.edge)continue;
  total+=enter.amount+exit.amount;if(total<108)continue;
  const path=[];let s=enter.amount;
  if(enter.amount)path.push({e:enter.edge,d:enter.edge.a===start?s:s-enter.edge.l,dir:enter.edge.a===start?-1:1});
  let prev=null,v=start;
  while(v!==end){
   const e=v.links.find(x=>group.has(x)&&x!==prev);
   path.push({e,d:v===e.a?s:s+e.l,dir:v===e.a?1:-1});
   prev=e;s+=e.l;v=atEnd(e,v);
  }
  if(exit.amount)path.push({e:exit.edge,d:exit.edge.a===end?s:s+exit.edge.l,dir:exit.edge.a===end?1:-1});
  // Narrow width estimates to fit two distinct, parallel bore centre lines.
  let width=first.r.width;
  for(const e of group){
   const p=mix(e.a.p,e.b.p,.5);
   for(const x of mappedTunnels(p)){
    if(group.has(x)||Math.abs(dot(e.unit,x.unit))<.93)continue;
    const gap=distanceTo(p,x.a.p,x.b.p);
    if(gap>3)width=Math.min(width,gap-1.1);
   }
  }
  if(width<3.1)continue;
  width=mm(width);
  const own=new Set(path.map(x=>x.e));
  for(const {e,d,dir} of path){
   for(const [lo,hi] of [[0,50],[total-50,total]]){
    const l=Math.max(lo,Math.min(d,d+dir*e.l)),h=Math.min(hi,Math.max(d,d+dir*e.l));if(h<=l)continue;
    const a=mix(e.a.p,e.b.p,(l-d)*dir/e.l),b=mix(e.a.p,e.b.p,(h-d)*dir/e.l);
    const nearby=near(mix(a,b,.5));for(const p of [a,b])for(const x of near(p))nearby.add(x);
    for(const x of nearby){
     if(own.has(x)||[x.a,x.b].some(q=>q===e.a||q===e.b))continue;
     const c=x.a.p,f=x.b.p;
     if(crosses(a,b,c,f)||Math.min(distanceTo(c,a,b),distanceTo(f,a,b),distanceTo(a,c,f),distanceTo(b,c,f))<width/2+.4)valid=false;
    }
   }
  }
  if(valid)for(const {e,d,dir} of path)e.tube={d,dir,total,name,width};
 }
}
function split(e){
 const {a,b,l,r,kind:type,tube}=e;
 if(!tube&&type!=='bridge'&&type!=='footbridge')return [r];
 const cuts=[0,l],add=t=>{if(t>.051&&t<l-.051&&!cuts.some(u=>Math.abs(u-t)<.051))cuts.push(t)};
 let height;
 if(tube){
  const {total,d,dir}=tube;
  for(const pos of [0,50,total-50,total])add((pos-d)*dir);
  height=t=>-Math.max(0,Math.min(6,.12*(d+t*dir),.12*(total-d-t*dir)));
 }else{
  const h0=a[type].h,h1=b[type].h,cap=Math.max(h0,h1,e.cap),g=e.grade;
  const p=(cap-h0)/g,q=l-(cap-h1)/g;
  if(p<q){add(p);add(q);if(q-p>35){const n=Math.ceil((q-p)/28);for(let i=1;i<n;i++)add(p+(q-p)*i/n)}}
  else add((p+q)/2);
  height=t=>Math.min(cap,h0+t*g,h1+(l-t)*g);
 }
 cuts.sort((x,y)=>x-y);
 const points=cuts.map(t=>t===0?a.p:t===l?b.p:mix(a.p,b.p,t/l));
 const out=[];
 for(let i=1;i<cuts.length;i++){
  const u=cuts[i-1],v=cuts[i],riseA=mm(height(u)),riseB=mm(height(v));
  const road={...r,a:points[i-1],b:points[i],riseA,riseB};
  if(tube){
   const mid=tube.d+tube.dir*(u+v)/2;
   if(mid<0||mid>tube.total){out.push(road);continue}
   road.structure='tunnel';road.tunnel=true;road.bridge=false;road.width=tube.width;
  }else{road.structure=type;road.bridge=true;road.riseEvidence=String("inferred-layer-clearance");}
  if(!riseA)road.portalA=true;if(!riseB)road.portalB=true;
  if(tube){
   road.tunnelGroup=tube.name;road.covered=riseA===-6&&riseB===-6;
   if(road.covered){
    const atMouth=t=>Math.abs(Math.min(t,tube.total-t)-50)<.001;
    if(atMouth(tube.d+u*tube.dir))road.mouthA=true;
    if(atMouth(tube.d+v*tube.dir))road.mouthB=true;
   }
  }
  out.push(road);
 }
 return out;
}
// Continue material distance through bends, even where source features
// change orientation. Do not bridge a real fork or an unrelated layer.
// A monotone tangent in metres per metre. At a crest, a landing, or
// a constant-height neighbour the derivative is zero. Never modify an
// observed elevation or apply the curve across two independent grades.
function gradeTangents(v,e,f){
 const eligible=x=>x.r.structure==='bridge'&&x.r.riseEvidence==='inferred-layer-clearance';
 if(!eligible(e)&&!eligible(f))return;
 if([e,f].some(x=>!eligible(x)&&(x.r.tunnel||x.r.bridge||pedestrian.has(x.r.class))))return;
 const slope=x=>eligible(x)?((x.r.riseB-x.r.riseA)/x.l)*(x.a===v?1:-1):0;
 const a=slope(e),b=slope(f);
 const m=a*b<0?2*a*(-b)/(a-b):0;
 if(!Number.isFinite(m))return;
 for(const x of [e,f]){
  if(!eligible(x)||x.l<.7)continue;
  const toward=(x===e?m:-m)*(x.a===v?1:-1);
  if(Math.abs(toward-slope(x)*(x.a===v?1:-1))>.002)
   x.r[x.a===v?'gradeA':'gradeB']=Math.round(toward*10000)/10000;
 }
}
function joinChains(roads,near){
 const index=new Map(),edges=[];
 for(const r of roads){
  if(!valid(r.a)||!valid(r.b)||!(r.width>0))continue;
  const l=length(r.a,r.b);if(l<.001)continue;
  const key=(p,h)=>[...p.map(mm),mm(h||0),r.structure==='footbridge'?'walk':r.tunnel&&!r.structure?'unknown':'road'].join(',');
  const a=node(index,key(r.a,r.riseA),r.a),b=node(index,key(r.b,r.riseB),r.b);
  const e={r,a,b,l,unit:sub(r.b,r.a).map(d=>d/l)};
  a.links.push(e);b.links.push(e);edges.push(e);
 }
 for(const v of index.values()){
  if(v.links.length>=3){
   markGore(v);
   for(const e of v.links)e.r[e.a===v?'junctionA':'junctionB']=true;
   // One shared apron at a real branch. Its footprint cannot exceed the
   // second widest arm. A crossing at another elevation has a distinct node.
   const arms=v.links.filter(e=>!e.r.tunnel&&e.r.class!=='track'&&
     (!e.r.bridge||e.r.structure==='bridge'||e.r.structure==='footbridge'))
     .sort((a,b)=>b.r.width-a.r.width||b.l-a.l);
   if(arms.length>=3){
    const main=arms[0],radius=Math.min(arms[1].r.width*.5,main.l,arms[1].l);
    if(radius>.65)main.r[main.a===v?'apronA':'apronB']=mm(radius);
   }
  }else if(v.links.length===2){
   const [e,f]=v.links,u=away(e,v),w=away(f,v),den=1-dot(u,w);
   if(den<.5)continue;
   if(den>1.73)gradeTangents(v,e,f);
   // A very short service spur must not collapse the end of a broad
   // carriageway. Keep the *same* joint on both sides of the seam.
   const half=Math.max((e.r.width+f.r.width)*.25,.43*Math.max(e.r.width,f.r.width));
   const m=[(w[1]-u[1])*half/den,(u[0]-w[0])*half/den];
   for(const x of [e,f]){
    const sign=(x===e?1:-1)*(x.a===v?1:-1);
    x.r[x.a===v?'joinA':'joinB']=m.map(q=>mm(q*sign));
   }
  }
 }
 function follow(e,v){
  let s=0;
  while(e&&!e.used){
   const {r,l}=e,forward=e.a===v;e.used=true;
   r.chainA=mm(forward?s:s+l);r.chainB=mm(forward?s+l:s);
   if((r.structure==='bridge'||r.structure==='footbridge')&&l>.5){
    const pitch=r.structure==='bridge'?24:20;
    for(let d=Math.ceil((s-pitch*.5)/pitch)*pitch+pitch*.5;d<s+l;d+=pitch){
     const t=forward?(d-s)/l:1-(d-s)/l;
     if(t<.01||t>.99||r.riseA+(r.riseB-r.riseA)*t<4)continue;
     const p=mix(r.a,r.b,t);
     if([...near(p)].every(x=>distanceTo(p,x.a.p,x.b.p)>x.r.width/2+1.6)){r.pier=mm(t);break}
    }
   }
   s+=l;v=atEnd(e,v);e=v.links.length===2?v.links.find(x=>x!==e):null;
  }
 }
 for(const v of index.values())if(v.links.length!==2)for(const e of v.links)follow(e,v);
 for(const e of edges)if(!e.used)follow(e,e.a);
}

// Estimated piers must clear any known footprint and lower transport
// corridor. Inferred relative elevation is not a surveyed bridge height.
// Keep the actual deck/alignment, even when no safe pier can be proposed.
export function protectPierSites(rows,buildings=[]){
 const cells=new Map(),cell=64;
 const add=(x0,y0,x1,y1,record)=>{
  const l=Math.floor(x0/cell),t=Math.floor(y0/cell),r=Math.floor(x1/cell),b=Math.floor(y1/cell);
  if((r-l+1)*(b-t+1)>1024)return;
  for(let x=l;x<=r;x++)for(let y=t;y<=b;y++){
   const k=x+','+y;if(!cells.has(k))cells.set(k,[]);
   cells.get(k).push(record);
  }
 };
 for(const b of buildings){
  if(!Array.isArray(b?.ring)||b.ring.length<3||b.ring.length>256||!b.ring.every(valid))continue;
  const lo=[Infinity,Infinity],hi=[-Infinity,-Infinity];
  for(const p of b.ring)for(let i=0;i<2;i++){lo[i]=Math.min(lo[i],p[i]);hi[i]=Math.max(hi[i],p[i]);}
  add(lo[0]-1.5,lo[1]-1.5,hi[0]+1.5,hi[1]+1.5,{lo,hi});
 }
 for(const r of rows){
  if(!valid(r.a)||!valid(r.b)||!(r.width>0&&r.width<=30)||r.tunnel)continue;
  const n=Math.max(1,Math.ceil(length(r.a,r.b)/40));if(n>1200)continue;
  const pad=r.width/2+1.5,record={r};
  for(let j=0;j<n;j++){
   const a=mix(r.a,r.b,j/n),b=mix(r.a,r.b,(j+1)/n);
   add(Math.min(a[0],b[0])-pad,Math.min(a[1],b[1])-pad,Math.max(a[0],b[0])+pad,Math.max(a[1],b[1])+pad,record);
  }
 }
 const report={unchanged:0,shifted:0,withheld:0};
 const out=rows.map(r=>{
  if(!(Number.isFinite(r.pier)&&r.pier>=0&&r.pier<1&&(r.structure==='bridge'||r.structure==='footbridge')&&
       valid(r.a)&&valid(r.b)&&Number.isFinite(r.riseA)&&Number.isFinite(r.riseB)))return r;
  const a=r.a,b=r.b,l=length(a,b),rise=t=>r.riseA+(r.riseB-r.riseA)*t;
  const safe=t=>{
   if(t<.01||t>.99||rise(t)<4)return false;
   const p=mix(a,b,t),near=cells.get(Math.floor(p[0]/cell)+','+Math.floor(p[1]/cell))??[];
   for(const o of near){
    if(o.lo&&p.every((v,i)=>v>=o.lo[i]-1.5&&v<=o.hi[i]+1.5))return false;
    const x=o.r;if(!x||x===r)continue;
    // Protect ground paths as well as genuinely lower decorated decks.
    // Equal-level adjacent tiles/miter seams are not fictitious lower roads.
    if(distanceTo(p,x.a,x.b)>x.width/2+1.5)continue;
    if(x.structure!=='bridge'&&x.structure!=='footbridge')return false;
    const ab=sub(x.b,x.a),v=Math.max(0,Math.min(1,dot(sub(p,x.a),ab)/Math.max(.00001,dot(ab,ab))));
    const h=(x.riseA??0)+((x.riseB??0)-(x.riseA??0))*v;
    if(h+.6<rise(t))return false;
   }
   return true;
  };
  if(safe(r.pier)){report.unchanged++;return r;}
  for(const d of [2,-2,4,-4,6,-6]){
   const t=mm(r.pier+d/l);
   if(safe(t)){report.shifted++;return {...r,pier:t};}
  }
  report.withheld++;
  const {pier,...deck}=r;return deck;
 });
 return {roads:out,report};
}

export function connectRoads(input,{tiles=[],size=0,width=1,buildings=[],retainTubes=false}={}){
 // Keep source order despite removing duplicated spans: the preferred row
 // may replace a lower-rank copy in its slot, but never override another level.
 const slots=new Map(),roads0=[];
 for(const row of input.slice(0,20000)){
  const r=normalizeWidth(row.bridge&&!row.tunnel&&!(row.level>0)?{...row,level:1}:{...row});
  const p=v=>v.map(x=>Math.round(x*20)).join('/');
  const proof=x=>x.tunnelEvidence==='mapped-tunnel-flag'?50:
    x.bridgeEvidence==='osm-bridge-alignment'?40:x.bridgeEvidence==='mapped-bridge-flag'?35:
    x.approachEvidence==='mapped-ramp-to-verified-bridge'?20:10;
  if(!valid(r.a)||!valid(r.b)){roads0.push(r);continue;}
  // No lateral lane merge. Direction, structure and level are part of identity.
  const k=[kind(r),r.level??0,r.class,r.ramp===true,r.oneway??0,p(r.a),p(r.b),Math.round((r.width??0)*5)].join(':');
  if(!slots.has(k)){slots.set(k,roads0.length);roads0.push(r);}
  else {const i=slots.get(k);if(proof(r)>proof(roads0[i]))roads0[i]=r;}
 }
 let roads=roads0;
 const bySection=[];
 for(const t of tiles)bySection[t.iy*width+t.ix]=t;
 const onBorder=(p,r,margin=.12)=>{
  if(!size)return false;
  const t=bySection[r.tileSection];if(!t)return false;
  return Math.max(Math.abs(p[0]-(t.ix-(width-1)/2)*size),Math.abs(p[1]-(t.iy-(width-1)/2)*size))>=size/2-margin;
 };

 // Promote an existing mapped walk link only when both its ends are
 // unambiguous elevated pedestrian landings on the same mapped layer.
 const walkKey=p=>p.map(v=>Math.round(v*10)).join(',');
 const elevated=new Map();
 for(const r of roads)if(kind(r)==='footbridge'&&valid(r.a)&&valid(r.b)){
  const layer=Math.max(1,Number(r.level)||1);
  for(const p of [r.a,r.b]){
   const k=walkKey(p);if(!elevated.has(k))elevated.set(k,[]);
   elevated.get(k).push({r,p,layer});
  }
 }
 roads=roads.map(r=>{
  if(kind(r)!=='ground'||!['footway','path','pedestrian'].includes(r.class)||!valid(r.a)||!valid(r.b))return r;
  const l=length(r.a,r.b);if(l<2||l>85)return r;
  const a=elevated.get(walkKey(r.a))??[],b=elevated.get(walkKey(r.b))??[];
  if(a.length!==1||b.length!==1||a[0].layer!==b[0].layer||a[0].r===b[0].r||
     length(a[0].p,r.a)>.09||length(b[0].p,r.b)>.09)return r;
  return {...r,bridge:true,level:a[0].layer,footDeckLink:true};
 });
 let edges=topology(roads);
 if(restoreMappedLayers(edges))edges=topology(roads);
 if(joinDeckIntervals(edges))edges=topology(roads);
 const extended=approachRuns(roads,edges,onBorder);
 if(extended!==roads){roads=extended;edges=topology(roads);}
 const near=surfaceIndex(edges);
 decks(edges,onBorder,near);
 if(!retainTubes)tubes(edges,onBorder,bySection,near);
 const pieces=new Map(),groups=new Map();
 // Reserve space for complete profiles in crowded windows. Only distant,
 // unstructured streets away from an approach are eligible for replacement.
 const centre=(width*width-1)/2;
 const candidates=width>1&&roads.length>16000?edges.filter(e=>e.r.tileSection!==centre&&
  !e.tube&&e.kind==='ground'&&[e.a,e.b].every(v=>v.links.every(x=>x.kind==='ground'&&!x.tube))):[];
 const distance=e=>Math.min(dot(e.a.p,e.a.p),dot(e.b.p,e.b.p));
 candidates.sort((a,b)=>distance(a)-distance(b));
 let room=20000-roads.length+Math.min(2000,candidates.length);
 for(const e of edges)if(e.tube){
  const id=e.tube.name;
  if(!groups.has(id))groups.set(id,[]);
  groups.get(id).push(e);
 }
 // Never publish a partial tagged tunnel when the native cap is reached.
 for(const group of groups.values()){
  const parts=group.map(e=>split(e)),extra=parts.reduce((n,list)=>n+list.length-1,0);
  if(extra>room)continue;
  room-=extra;group.forEach((e,i)=>pieces.set(e.r,parts[i]));
 }
 for(const e of edges){
  if(e.tube)continue;
  const parts=split(e);
  if(parts.length-1>room){
   // Dense windows can already be at the native road cap. Keep the
   // connected endpoint profile without inserting intermediate details.
   const base={...e.r,structure:e.kind,riseEvidence:'inferred-layer-clearance',riseA:parts[0].riseA,riseB:parts.at(-1).riseB};
   if(!base.riseA)base.portalA=true;if(!base.riseB)base.portalB=true;
   pieces.set(e.r,[base]);continue;
  }
  room-=parts.length-1;pieces.set(e.r,parts);
 }
 let result=roads.flatMap(r=>pieces.get(r)??[r]);
 if(result.length>20000){
  const dropped=new Set(candidates.slice(20000-result.length).map(e=>e.r));
  result=result.filter(r=>!dropped.has(r));
 }
 joinChains(result,near);
 return protectPierSites(result,buildings).roads;
}
