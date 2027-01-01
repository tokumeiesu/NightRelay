// Build a deterministic scheduling replay from genuine local road data.
// This replays timing inputs, not steering or rendering. No road is fabricated.
import {readFile,writeFile} from 'node:fs/promises';
const [infile,outfile]=process.argv.slice(2);if(!infile||!outfile)throw Error('Usage: build-drive-stream-replay.mjs region.json replay.tsv');
const r=JSON.parse(await readFile(infile,'utf8'));
const width=r.window?.width,span=r.size/width;
if(![1,3,5].includes(width)||!Number.isFinite(span)||span<1||!Array.isArray(r.roads))throw Error('Bad region');
const k=a=>a.map(x=>Math.round(x*6)).join('/');
const dist=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]);
const coords=p=>Array.isArray(p)&&p.length===2&&p.every(Number.isFinite);
const edges=r.roads.filter(e=>coords(e.a)&&coords(e.b)&&!e.tunnel&&e.class!=='steps'&&e.width>=4&&dist(e.a,e.b)>1);
const index=new Map();
for(const e of edges)for(const p of [e.a,e.b]){const a=k(p);if(!index.has(a))index.set(a,[]);index.get(a).push(e);}
const tangent=(a,b)=>{const d=dist(a,b);return [(b[0]-a[0])/d,(b[1]-a[1])/d];};
let best=null;
for(const start of edges.slice(0,400))for(const rev of [false,true]){
 const first=rev?start.b:start.a;let e=start,origin=first,next=rev?start.a:start.b,total=0;
 const seen=new Set(),segments=[];
 while(e&&!seen.has(e)&&total<3200){
  const length=dist(origin,next),dir=tangent(origin,next);if(length<.5)break;
  segments.push({origin,next,length,dir});seen.add(e);total+=length;
  const candidates=(index.get(k(next))??[]).filter(q=>!seen.has(q)&&!!q.bridge===!!e.bridge&&(q.level??0)===(e.level??0)).map(q=>{
   const end=k(q.a)===k(next)?q.b:q.a;
   return {q,end,score:dist(next,end)>.5?tangent(next,end).reduce((a,v,i)=>a+v*dir[i],0):-1};
  }).sort((a,b)=>b.score-a.score);
  if(!candidates[0]||candidates[0].score<.25)break;
  origin=next;next=candidates[0].end;e=candidates[0].q;
 }
 if(!best||total>best.total)best={segments,total,first};
}
if(!best||best.total<500)throw Error('Need a connected mapped road chain of at least 500 m');
const files=[],speed=300*100000/3600, half=span*50;
let offset=0,next=0,points=0;
for(const a of best.segments){while(next<=offset+a.length){
 const t=Math.min(a.length,Math.max(0,next-offset)),p=[a.origin[0]+t*a.dir[0],a.origin[1]+t*a.dir[1]];
 for(let y=0;y<width;y++)for(let x=0;x<width;x++){
  const cx=(width*.5-.5-y)*span*100,cy=(x-width*.5+.5)*span*100;
  files.push([-p[1]*100,p[0]*100,-a.dir[1]*speed,a.dir[0]*speed,cx,cy,half].join(' '));
 }
 points++;next+=25;
 }offset+=a.length;}
await writeFile(outfile,files.join('\n')+'\n',{flag:'wx'});
console.log(JSON.stringify({tile:r.tile,source:r.source,window:width,routeMeters:Math.round(best.total),points,tests:files.length,simulatedKmPerHour:300}));
