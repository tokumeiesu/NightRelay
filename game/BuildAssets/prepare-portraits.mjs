import fs from 'node:fs';import zlib from 'node:zlib';
const V=[],groups={};let g;
for(const l of fs.readFileSync('base.obj','utf8').split(/\r?\n/)){
 const [key,...part]=l.trim().split(/\s+/);
 if(key==='v')V.push(part.map(Number));
 else if(key==='g'){g=part[0];groups[g]??=[];}
 else if(key==='f')groups[g].push(part.map(k=>Number(k.split('/')[0])-1));
}
const target=s=>zlib.gunzipSync(fs.readFileSync(s+'.target.gz')).toString().split(/\r?\n/).map(x=>x.trim().split(/\s+/).map(Number)).filter(x=>x.length===4&&x.every(Number.isFinite));
const morph=s=>{const v=V.map(x=>x.slice());for(const [i,x,y,z] of target(s))v[i]=[v[i][0]+x,v[i][1]+y,v[i][2]+z];return v}
const verts=k=>[...new Set(groups[k].flat())];


const output=process.argv[2];
if(!output)throw Error('Specify the path for NRPortraitData.h');
const names=['asian','caucasian','african'].flatMap(a=>['male','female'].flatMap(g=>['young','old'].map(o=>[a,g,o].join('-'))));
const avg=(m,k)=>verts(k).map(i=>m[i]).reduce((a,b)=>a.map((x,i)=>x+b[i]/8),[0,0,0]);
const recipe=names.map(n=>{
 const m=morph(n);
 const [x,y,z]=avg(m,'joint-l-eye');
 const s=Math.min(10.9,Math.max(9.65,10.8/(Math.max(...verts('body').map(i=>m[i][1]))-y)));
 return {half:x*s,p:m.map(([a,b,c])=>[(c-z)*s+6.7,a*s,(b-y)*s])};
});
const ref=recipe[0];
const faces=groups.body.filter(f=>f.every(i=>ref.p[i][2]>-13.68&&Math.abs(ref.p[i][1])<10.2));
const used=[...new Set(faces.flat())].sort((a,b)=>a-b);
const codes=new Map(used.map((n,i)=>[n,i]));
const idx=faces.flatMap(f=>f.length===4?[f[0],f[1],f[2],f[2],f[3],f[0]]:f).map(i=>codes.get(i));
const out=['// Adult head shapes cropped from CC0 MakeHuman / MPFB core assets.',
'// 30c159e4632ce72a6c0c6ec9650987cf432608cc. See BuildAssets/PEOPLE.md.',
'#pragma once','namespace NRPortraitData {','inline constexpr int Count='+used.length+';',
'inline constexpr int Triangles='+idx.length/3+';',
'inline constexpr int16 Eye[]={'+recipe.map(t=>Math.round(t.half*100)).join(',')+'};',
'inline constexpr uint16 Face[Triangles*3]={'];
for(let i=0;i<idx.length;i+=30)out.push(idx.slice(i,i+30).join(',')+',');
out.push('};','inline constexpr int16 Shape[12][Count*3]={');
for(const item of recipe){
 out.push('{');
 const q=used.flatMap(i=>item.p[i].map(x=>Math.round(x*100)));
 if(q.some(x=>!Number.isFinite(x)||Math.abs(x)>2800))throw Error('out of bounds');
 for(let i=0;i<q.length;i+=30)out.push(q.slice(i,i+30).join(',')+',');
 out.push('},');
}
out.push('};','}');
fs.writeFileSync(output,out.join('\n')+'\n');
console.log(used.length,faces.length,'headdata',fs.statSync(output).size);

