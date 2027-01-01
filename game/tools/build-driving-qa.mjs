import {readFile,writeFile} from 'node:fs/promises';
const [input,out,number='0']=process.argv.slice(2);
if(!input||!out)throw Error('Usage: build-driving-qa.mjs region.json driving-qa.tsv [candidate-index]');
const r=JSON.parse(await readFile(input,'utf8'));
if(!Array.isArray(r.roads)||!Number.isFinite(r.size)||r.size<1)throw Error('Invalid region');
const key=p=>p.map(x=>Math.round(x*8)).join(',');
const len=(a,b)=>Math.hypot(b[0]-a[0],b[1]-a[1]);
const vec=(a,b,d)=>[(b[0]-a[0])/d,(b[1]-a[1])/d];
const dot=(a,b)=>a[0]*b[0]+a[1]*b[1];
const valid=p=>Array.isArray(p)&&p.length===2&&p.every(x=>Number.isFinite(x)&&Math.abs(x)<r.size*.49);
const main=new Set(['motorway','trunk','primary','secondary','tertiary']);
const edges=r.roads.filter(e=>valid(e.a)&&valid(e.b)&&!e.tunnel&&!e.bridge&&!e.level&&!e.layer&&
  main.has(e.class)&&e.width>=6&&len(e.a,e.b)>1);
const links=new Map();
for(const e of edges)for(const p of [e.a,e.b]){const k=key(p);if(!links.has(k))links.set(k,[]);links.get(k).push(e);}
const routes=[];
for(const e of edges)for(const flip of [false,true]){
 const used=new Set([e]),points=flip?[e.b,e.a]:[e.a,e.b];
 let total=len(...points),minDot=1;
 while(used.size<600&&total<10000){
  const a=points.at(-2),b=points.at(-1),d=vec(a,b,len(a,b));
  const next=(links.get(key(b))??[]).filter(q=>!used.has(q)).map(q=>{
   const p=key(q.a)===key(b)?q.b:q.a,L=len(b,p);
   return {q,p,L,score:L>1?dot(d,vec(b,p,L)):-1};
  }).sort((x,y)=>y.score-x.score||y.L-x.L)[0];
  if(!next||next.score<.94)break;
  points.push(next.p);used.add(next.q);total+=next.L;minDot=Math.min(minDot,next.score);
 }
 if(total>=150)routes.push({points,total,minDot,class:e.class});
}
routes.sort((a,b)=>b.total-a.total);
const distinct=[];
for(const x of routes)if(!distinct.some(y=>len(x.points[0],y.points[0])<70&&len(x.points.at(-1),y.points.at(-1))<100))distinct.push(x);
const i=Number(number);if(!Number.isInteger(i)||i<0||!distinct[i])throw Error('No mapped route candidate');
const chosen=distinct[i];
await writeFile(out,chosen.points.map(([x,y])=>[-y*100,x*100].join(' ')).join('\n')+'\n',{flag:'wx'});
console.log(JSON.stringify({tile:r.tile,source:r.source,chosen:i,lengthM:Math.round(chosen.total),points:chosen.points.length,
 class:chosen.class,mostAbruptHeadingDeg:Math.acos(chosen.minDot)*180/Math.PI,otherCandidates:distinct.slice(0,10).map(q=>Math.round(q.total))}));

