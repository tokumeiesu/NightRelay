// Gameplay shuttles only. These are not published routes or timetables.
// Build directional links from actual shared way vertices. A plan view
// intersection is never a connection. Stops split one edge, not every
// street or track that happens to pass near the station.
const round=p=>p.map(v=>Math.round(v*1e8)/1e8);
const kind=s=>s==='bus'?'bus':['tram','lrt','light_rail'].includes(s)?'tram':['rail','narrow_gauge'].includes(s)?'rail':'';
function push(h,x){
 let i=h.length;h.push(x);
 while(i){const j=(i-1)>>1;if(h[j].cost<=x.cost)break;h[i]=h[j];i=j;}h[i]=x;
}
function pop(h){
 const x=h[0],y=h.pop();if(!h.length)return x;
 let i=0;
 while(i*2+1<h.length){
  let j=i*2+1;if(j+1<h.length&&h[j+1].cost<h[j].cost)j++;
  if(h[j].cost>=y.cost)break;h[i]=h[j];i=j;
 }
 h[i]=y;return x;
}
export function stopLinks(stops,roads,rails,M,box,left){
 const output=new Map();
 for(const mode of ['bus','rail','tram']){
  const group=stops.filter(s=>kind(s.mode)===mode).sort((a,b)=>a.id.localeCompare(b.id)).slice(0,320);
  if(!group.length)continue;
  const bus=mode==='bus',lim=bus?18:mode==='tram'?26:85,edges=[],bins=new Map(),nodes=new Map();
  const flat=p=>[(p[0]-box[0])*M.m[0],(p[1]-box[1])*M.m[1]];
  const node=(p,id)=>{
   const k=id?'id'+id:'geo'+round(p).join(',');
   if(!nodes.has(k))nodes.set(k,{p:round(p),out:[],stops:[]});
   return nodes.get(k);
  };
  const scan=(a,b,r,fn)=>{
   for(let x=Math.max(-3,Math.floor((Math.min(a[0],b[0])-r)/64));x<=Math.min(45,Math.floor((Math.max(a[0],b[0])+r)/64));x++)
    for(let y=Math.max(-3,Math.floor((Math.min(a[1],b[1])-r)/64));y<=Math.min(45,Math.floor((Math.max(a[1],b[1])+r)/64));y++)fn(x*128+y);
  };
  for(const way of bus?roads:rails){
   const {t,p,l}=way;
   if(l!==0||t.access==='private'||t.access==='no'||t.area==='yes'||t.service||t.proposed||t.usage==='industrial')continue;
   if(bus?(!['primary','secondary','tertiary','unclassified','residential','living_street','trunk'].includes(t.highway)||t.motor_vehicle==='no'||t.bus==='no'):kind(t.railway)!==mode)continue;
   const dir=t.oneway==='-1'?-1:['1','yes','true'].includes(t.oneway)||bus&&t.junction==='roundabout'?1:0;
   for(let i=1;i<p.length&&edges.length<45000;i++){
    const a=flat(p[i-1]),b=flat(p[i]),x=b[0]-a[0],y=b[1]-a[1],len=Math.hypot(x,y);
    if(len<.08||len>1800||Math.max(...a.map(Math.abs),...b.map(Math.abs))>4300)continue;
    const e={a,b,x,y,len,dir,t,first:node(p[i-1],way.nodeIds?.[i-1]),last:node(p[i],way.nodeIds?.[i]),hits:[]};
    edges.push(e);scan(a,b,lim,k=>{if(!bins.has(k))bins.set(k,[]);bins.get(k).push(e);});
   }
  }
  for(const stop of group){
   const pt=flat(stop.p);let best=lim,hit;
   for(const e of bins.get(Math.floor(pt[0]/64)*128+Math.floor(pt[1]/64))??[]){
    const x=pt[0]-e.a[0],y=pt[1]-e.a[1],u=Math.max(0,Math.min(1,(x*e.x+y*e.y)/e.len**2));
    const gap=Math.hypot(x-u*e.x,y-u*e.y),side=(x*e.y-y*e.x)/e.len;
    if(gap>=best)continue;
    if(bus&&e.dir&&Math.abs(side)>1.2&&Math.sign(side)*e.dir!==(left?-1:1))continue;
    const p=round(e.first.p.map((v,i)=>v+(e.last.p[i]-v)*u));
    best=gap;hit={e,p,u,side};
   }
   if(!hit)continue;
   const {e,p,u,side}=hit;
   const here=u*e.len<.1?e.first:(1-u)*e.len<.1?e.last:node(p,'stop'+stop.id);
   const sign=bus&&Math.abs(side)>1.2?(left?-1:1)*Math.sign(side):e.dir||1;
   stop.at=here;stop.dir=sign;stop.angle=M.bearing(e.first.p,e.last.p);stop.side=side;
   const meta={track:here.p,axis:stop.angle,hand:Math.abs(side)>.5?Math.sign(side):left?-1:1,
     width:Math.min(28,Math.max(4,parseFloat(e.t.width)||(+e.t.lanes||2)*3.1))};
   output.set(stop.id,meta);
   here.stops.push(stop);if(here!==e.first&&here!==e.last)e.hits.push({u,here});
  }
  for(const e of edges){
   const chain=[e.first,...e.hits.sort((a,b)=>a.u-b.u).map(h=>h.here),e.last];
   for(let j=1;j<chain.length;j++){
    const a=chain[j-1],b=chain[j],len=M.d(a.p,b.p);
    if(e.dir>=0)a.out.push({to:b,len});if(e.dir<=0)b.out.push({to:a,len});
   }
  }
  const paired=new Set();let work=84000;
  // Work from the tile outwards. Destination nodes can lie in the apron.
  const owns=p=>p[0]>=box[0]&&p[0]<box[2]&&p[1]>box[1]&&p[1]<=box[3];
  for(const from of group){
   if(!from.at||work<=0||!owns(from.p))continue;
   const heap=[{node:from.at,cost:0,dist:0,prev:null}],seen=new Set();
   while(heap.length&&work-->0){
    const cur=pop(heap),v=cur.node;
    if(seen.has(v))continue;seen.add(v);
    if(cur.dist>(bus?1350:2350))continue;
    const target=v.stops.find(s=>s.label!==from.label&&cur.dist>(bus?55:90)&&
     (!bus||Math.abs(s.side)<1.2||Math.cos((cur.angle-s.angle)*Math.PI/180)*s.dir>.33));
    if(target&&(!paired.has([from.id,target.id].sort().join('/'))||bus)){
     const pair=[from.id,target.id].sort().join('/');
     // Cross-tile shuttles are published on both sides, with a single
     // physical service selected by the runtime when both pages are loaded.
     const path=[];let rev=true;
     for(let it=cur;it;it=it.prev){
      path.push(it.node.p);
      if(it.prev&&!it.node.out.some(r=>r.to===it.prev.node))rev=false;
     }
     if(path.length>220)break;
     const meta=output.get(from.id);
     meta.endWidth=output.get(target.id).width;
     meta.path=path.reverse();meta.to=target.label;meta.end=target.id;
     meta.returnTrip=!bus&&rev;
     if(meta.returnTrip)paired.add(pair);
     break;
    }
    for(const {to,len} of v.out){
     if(seen.has(to)||len<.01)continue;
     const angle=M.bearing(v.p,to.p),turn=cur.prev?Math.cos((angle-cur.angle)*Math.PI/180):1;
     if(turn<(bus?-.35:.65)||!cur.prev&&bus&&Math.cos((angle-from.angle)*Math.PI/180)*from.dir<.35)continue;
     push(heap,{node:to,prev:cur,angle,cost:cur.cost+len+(1-turn)*(bus?55:100),dist:cur.dist+len});
    }
   }
  }
 }
 return output;
}
