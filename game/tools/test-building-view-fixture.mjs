// Production worker entry: make a local deterministic view fixture, never fetch imagery.
import {readFile,mkdir,copyFile,writeFile} from 'node:fs/promises';
import {join} from 'node:path';
import {composite} from './world-composite.mjs';
import {tileCenter} from './window.mjs';
const root=process.argv[2];
if(!root)throw Error('fixture directory required');
process.env.NIGHTRELAY_OFFLINE='1';
process.env.NIGHTRELAY_WORLDCOVER='local';
process.env.NIGHTRELAY_ESTIMATED_DETAIL='1';
const t={z:14,x:14551,y:6449},p={z:17,x:t.x*8+4,y:t.y*8+4};
const span=40075016.68557849*Math.cos(tileCenter(t).lat*Math.PI/180)/2**17;
const data=JSON.parse(await readFile(join(root,'fixture.json'),'utf8'));
const fromUV=q=>q.map(s=>s*span);
const roads=data.roads.map(([a,b,width])=>({a:fromUV(a),b:fromUV(b),width}));
const rows=[{id:'mapped',ring:data.footprints[0].map(fromUV)},
 {id:'observed',ring:data.masks[1].map(fromUV),observedHeight:17,heightProvenance:'overture:height',
  roofShape:'gabled',roofHeight:2.8,facadeColor:'#b68970'}];
const toGeo=([u,v])=>[(p.x+u)*360/131072-180,Math.atan(Math.sinh(Math.PI*(1-2*(p.y+v)/131072)))*180/Math.PI];
const water={schema:1,tile:t,polygons:data.water.map(row=>({rings:row.map(r=>r.map(toGeo))}))};
const fixture=await composite(root,p,join(root,'generated'),{
 load:async()=>({source:'Measured records (synthetic fixture)',roads,buildings:rows}),
 photo:async(_,__,out)=>{await mkdir(out,{recursive:true});await Promise.all([0,1,2,3].map(i=>copyFile(join(root,i+'.jpg'),join(out,i+'.jpg'))));return {ready:true,attribution:'Synthetic source pixels'};},
 base:async()=>{},loadNC:async()=>null,capture:async()=>null,loadSurvey:async()=>null,loadWater:async()=>water
});
await writeFile(join(root,'scene.json'),JSON.stringify(fixture));
