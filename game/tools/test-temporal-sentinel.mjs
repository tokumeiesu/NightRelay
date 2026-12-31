import assert from 'node:assert/strict';
import {mkdtemp,readFile,rm,writeFile} from 'node:fs/promises';
import {resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {temporalSentinel,temporalSentinelCandidates,temporalSentinelUrl,TEMPORAL_SENTINEL_HOST} from './temporal-sentinel.mjs';
const stamp=Date.parse('2026-12-17T09:00Z'),p={z:14,x:14100,y:6607};
const root=await mkdtemp(resolve(tmpdir(),'nr-sentinel-years-'));
const ring=[[129.5,32.5],[130.05,32.5],[130.05,33.1],[129.5,33.1],[129.5,32.5]];
const cents=[...ring.slice(0,2),[130.05,32.7],[129.7,32.7],[129.7,32.9],[130.05,32.9],...ring.slice(2)];
const cf='image/tiff; application=geotiff; profile=cloud-optimized';
function image(d,{sensor='A',cloud=3,number=0,notCover=false}={}){
 const id='S2'+sensor+'_52SEB_'+d.replaceAll('-','')+'_'+number+'_L2A';
 const dir='https://sentinel-cogs.s3.us-west-2.amazonaws.com/sentinel-s2-l2a-cogs/52/S/EB/'+d.slice(0,4)+'/'+Number(d.slice(5,7))+'/'+id;
 const asset=(name,gsd,bands,role)=>({href:dir+'/'+name+'.tif',type:cf,gsd,roles:[role],
  'raster:bands':Array.from({length:bands},()=>({data_type:'uint8',spatial_resolution:gsd})),
  'proj:transform':[gsd,0,499980,0,-gsd,3700020]});
 return {id,type:'Feature',collection:'sentinel-2-l2a',properties:{datetime:d+'T14:00:00.000Z','eo:cloud_cover':cloud},
  bbox:[129.5,32.5,130.05,33.1],geometry:{type:'Polygon',coordinates:[notCover?cents:ring]},
  assets:{visual:asset('TCI',10,3,'visual'),scl:asset('SCL',20,1,'data')}};
}
const col=features=>({type:'FeatureCollection',features});
const b=o=>Buffer.from(JSON.stringify(o));
const lo=Date.parse('2026-10-01'),hi=Date.parse('2026-12-31');
try{
 const a=image('2026-11-15'),v=()=>structuredClone(a);
 const badHost=v();badHost.assets.scl.href=badHost.assets.scl.href.replace('sentinel-cogs.s3.us-west-2.amazonaws.com','example.org');
 const badLicense=v();badLicense.properties.license='proprietary';
 const badMask=v();badMask.assets.scl=image('2026-11-10').assets.scl;
 const wrongN=v();wrongN.assets.visual.gsd=20;
 const badUrl=v();badUrl.assets.visual.href+='?anything';
 const noMask=v();delete noMask.assets.scl;
 const fakeDate=v();fakeDate.properties.datetime='2026-11-31T10:00:00Z';
 assert.deepEqual(temporalSentinelCandidates(col([a,badHost,badLicense,badMask,wrongN,badUrl,noMask,fakeDate,image('2026-11-15',{notCover:true})]),p,lo,hi).map(s=>s.id),[a.id]);
 assert.throws(()=>temporalSentinelUrl({z:17,x:-2,y:22},'2025-05-01','2025-06-01'));
 const events=[];
 const fetch=async(u,host,max,t)=>{
  assert.equal(host,TEMPORAL_SENTINEL_HOST);assert(max<=700*1024&&t<=9000);
  const q=new URL(u).searchParams,y=Number(q.get('datetime').slice(0,4));events.push(y);
  return b(col([image(y+'-11-12',{cloud:8}),image(y+'-11-18',{sensor:'B',cloud:2}),image(y+'-11-18',{cloud:12,number:2})]));
 };
 const before=await temporalSentinel(root,p,{fetch,offline:false,now:()=>stamp,readOnly:true});assert.deepEqual(before,{state:'pending',scenes:[]});
 const r=await temporalSentinel(root,p,{fetch,offline:false,now:()=>stamp});
 assert.equal(r.state,'ready');assert.equal(r.scenes.length,3);assert(r.scenes.every(c=>c.visualGsd===10&&c.sclGsd===20));
 assert.deepEqual(r.scenes.map(c=>c.date),['2024-11-18','2025-11-18','2026-11-18']);assert.equal(events.length,3);
 const badFetch=async()=>{throw new Error('no network');};
 const fromCache=await temporalSentinel(root,p,{fetch:badFetch,offline:true,now:()=>stamp+1000});assert(fromCache.cached);assert.deepEqual(fromCache.scenes,r.scenes);
 const f=resolve(root,'sentinel-history-catalog-v2','14-14100-6607.json'),doc=JSON.parse(await readFile(f,'utf8'));
 doc.payload.scenes[0].sclURL='https://attacker.invalid/photo.tif';
 await writeFile(f,JSON.stringify(doc));
 const rejected=await temporalSentinel(root,p,{fetch:badFetch,now:()=>stamp,offline:true});assert.equal(rejected.state,'offline');
 // A different season and a partially overlapping native footprint must not be lost.
 const edge=image('2025-04-18',{sensor:'B'});
 edge.bbox[0]=129.826;
 edge.geometry.coordinates[0]=[[129.826,32.5],[130.05,32.5],[130.05,33.1],[129.826,33.1],[129.826,32.5]];
 assert.equal(temporalSentinelCandidates(col([edge]),p,Date.parse('2025-01-01'),Date.parse('2025-12-31')).length,1);
 const expandedRequests=[];
 const expanded=await temporalSentinel(resolve(root,'expanded'),p,{offline:false,now:()=>stamp,fetch:async u=>{
  const range=new URL(u).searchParams.get('datetime');
  expandedRequests.push(range);
  if(range.startsWith('2026-'))return b(col([image('2026-11-18')]));
  if(range.startsWith('2025-01-01'))return b(col([edge]));
  if(range.startsWith('2024-01-01'))return b(col([image('2024-03-12')]));
  return b(col([]));
 }});
 assert.equal(expandedRequests.length,5);
 assert.equal(expanded.state,'ready');
 assert.deepEqual(expanded.scenes.map(x=>x.date),['2024-03-12','2025-04-18','2026-11-18']);
 assert.equal((await temporalSentinel(resolve(root,'expanded'),p,{offline:true,now:()=>stamp+1000,fetch:badFetch})).cached,true);
 const january=Date.parse('2027-01-10T09:00Z');const winter=await temporalSentinel(resolve(root,'winter'),p,{fetch,offline:false,now:()=>january});
 assert.deepEqual(winter.scenes.map(c=>c.date),['2024-11-18','2025-11-18','2026-11-18']);
 console.log('PASS bounded three-year queries, local cloud-classification assets, licensed provider/footprint checks, exact UTC dates, cache and tamper guards');
}finally{await rm(root,{recursive:true,force:true});}
