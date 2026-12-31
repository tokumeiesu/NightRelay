import {driveBook,onBridge} from './drive-book.mjs';
import {canTransition} from './traffic-rules.mjs';

// Cut only the first and last directed edges. A projection onto an overpass
// and one onto the road underneath never become a common connector.
const wrap=x=>((x+540)%360)-180, rad=Math.PI/180;
const distance=(a,b)=>111195*Math.hypot(b[1]-a[1],wrap(b[0]-a[0])*Math.cos((a[1]+b[1])*.5*rad));
const point=(a,b,t)=>[wrap(a[0]+wrap(b[0]-a[0])*t),a[1]+(b[1]-a[1])*t];
function projection(edge,at,heading,snap,deck) {
  const path=edge.shape,lon=111195*Math.cos(at[1]*rad);
  let best=null,total=0;
  for(let i=1;i<path.length;i++) {
    const a=path[i-1],b=path[i];
    const east=lon*wrap(b[0]-a[0]),north=111195*(b[1]-a[1]);
    const len=Math.hypot(east,north);
    if(len<.001)continue;
    const dx=lon*wrap(at[0]-a[0]),dy=111195*(at[1]-a[1]);
    const t=Math.max(0,Math.min(1,(dx*east+dy*north)/(len*len)));
    const gap=Math.hypot(dx-t*east,dy-t*north);
    const alignment=Number.isFinite(heading)?(north*Math.cos(heading*rad)+east*Math.sin(heading*rad))/len:1;
    const offset=total+t*len;
    total+=len;
    if(gap>snap||alignment<-.35)continue;
    // Prefer the current travel direction on overlapping ramps and the
    // kerbside street at a shop rather than a parallel limited access road.
    const highSpeed=edge.class==='motorway'||edge.class==='trunk';
    const rank=gap+Math.max(0,1-alignment)*10+(!Number.isFinite(heading)&&highSpeed?7:0);
    if(!best||rank<best.rank)best={edge,i,t,offset,rank,gap,geo:point(a,b,t)};
  }
  if(!best||total<=.01)return null;
  const u=best.offset/total;
  // An observed support below/above the driver outranks a lane crossing
  // in 2D. Keep older graphs usable where no mapped bridge is available.
  if(typeof deck==='boolean'&&onBridge(edge,u)!==deck)best.rank+=deck?18:33;
  return {...best,u};
}
function entrances(by,at,heading,snap,deck) {
  let near=Infinity,choices=[];
  for(const edges of by.values())for(const edge of edges) {
    const hit=projection(edge,at,heading,snap,deck);
    if(!hit||hit.rank>near+2.5)continue;
    if(hit.rank<near)near=hit.rank;
    choices.push(hit);
    if(choices.length>64)choices=choices.filter(p=>p.rank<=near+2.5).sort((a,b)=>a.rank-b.rank).slice(0,24);
  }
  choices.sort((a,b)=>a.rank-b.rank);
  const main=choices[0];
  if(!main)return [];
  // Adjacent centre lines are not interchangeable ends of a route.
  const touches=p=>p.u*p.edge.meters<.6?p.edge.from:(1-p.u)*p.edge.meters<.6?p.edge.to:null;
  const junction=touches(main);
  return choices.filter(p=>p.rank<=near+2.5&&
    ((p.edge.segment===main.edge.segment&&distance(p.geo,main.geo)<1)||
     (junction!==null&&touches(p)===junction))).slice(0,12);
}
function push(queue,entry) {
  let i=queue.length;
  queue.push(entry);
  while(i>0){
    const p=(i-1)>>1;if(queue[p].cost<=entry.cost)break;
    queue[i]=queue[p];i=p;
  }
  queue[i]=entry;
}
function take(queue) {
  const first=queue[0],last=queue.pop();
  if(queue.length){
    let k=0;
    while(2*k+1<queue.length){
      let j=2*k+1;
      if(j+1<queue.length&&queue[j+1].cost<queue[j].cost)j++;
      if(queue[j].cost>=last.cost)break;
      queue[k]=queue[j];k=j;
    }
    queue[k]=last;
  }
  return first;
}
export function directedApproach(by,start,goal,{snap=65,heading=null,endHeading=null,limit=100000,deck=null,endDeck=null}={}) {
  const origins=entrances(by,start,heading,snap,deck),targets=entrances(by,goal,endHeading,snap,endDeck);
  if(!origins.length||!targets.length)return null;
  const queue=[],costs=new Map(),finalCuts=new Map(targets.map(t=>[t.edge.k,t]));
  let best=null;
  const extend=(edge,prior,cut)=>{
    const from=cut?.u??0,prev=prior?.cost??cut.rank;
    const end=finalCuts.get(edge.k);
    if(end&&end.u>=from){
      const cost=prev+(end.u-from)*edge.meters+end.rank;
      if(!best||cost<best.cost)best={edge,prior,cut,end,cost};
    }
    const cost=prev+(1-from)*edge.meters;
    if(cost>=(costs.get(edge.k)??Infinity)||cost>=(best?.cost??Infinity))return;
    costs.set(edge.k,cost);
    push(queue,{edge,prior,cut,cost});
  };
  for(const s of origins)extend(s.edge,null,s);
  let count=0;
  while(queue.length&&count++<limit){
    const cur=take(queue);
    if(cur.cost>=(best?.cost??Infinity))break;
    if(costs.get(cur.edge.k)!==cur.cost)continue;
    for(const e of by.get(cur.edge.to)??[])if(canTransition(cur.edge,e))extend(e,cur,null);
  }
  if(!best)return null;
  const legs=[];
  for(let l=best;l;l=l.prior)legs.push(l);
  const points=[];
  let meters=0;
  for(const leg of legs.reverse()){
    const {edge,cut,end}=leg;leg.start=meters;
    const first=cut?.geo??edge.shape[0],last=end?.geo??edge.shape.at(-1);
    if(points.length&&distance(points.at(-1),first)>1)return null;
    const add=p=>{
      if(points.length){
        const d=distance(points.at(-1),p);
        if(d<.05)return;
        meters+=d;
      }
      points.push(p);
    };
    add(first);
    for(let i=cut?.i??1;i<(end?.i??edge.shape.length-1);i++)add(edge.shape[i]);
    add(last);leg.finish=meters;
    if(points.length>10000)return null;
  }
  if(points.length<2||meters<.1)return null;
  return {points,meters,book:driveBook(legs,by),startOffset:distance(start,points[0]),endOffset:distance(goal,points.at(-1)),
    source:'Overture Maps / OSM contributors',driveAuthorized:false};
}

