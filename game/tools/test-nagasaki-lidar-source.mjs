import assert from 'node:assert/strict';
import {nagasakiLidarSources,validateNagasakiCatalog,nagasakiTileBounds} from './nagasaki-lidar-source.mjs';
const p={z:17,x:112807,y:52863},other={...p,x:90000};
const tileRows=[
 [[129.8311408,32.8372425],[129.8418227,32.8372138],[129.8418486,32.8439771],[129.831166,32.8440058],[129.8311408,32.8372425]],
 [[129.831166,32.8440058],[129.8418485,32.8439771],[129.8418744,32.8507404],[129.8311911,32.8507691],[129.831166,32.8440058]]];
function feature(i){
 const reg_id=107944-i*2;
 return {type:'GeometryCollection',geometries:[{type:'Polygon',coordinates:[tileRows[i]],properties:{minz:32,maxz:144}}],
 properties:{reg_id,service_name:'LAS',location:'長崎県',title:'01ke574'+(4-2*i)+'_org-オープンナガサキ3次元点群データ',
 description:'出典：https://opennagasaki.nerc.or.jp/',downloadable:true,author:'長崎県庁　土木部　建設企画課',license:'CC BY 4.0',
 external_links:[{external_link:'https://gsrt.digiarc.aist.go.jp/3ddb-pds/copc/'+reg_id+'.copc.laz',external_link_type:'copc'}]}};
}
const doc={type:'FeatureCollection',features:[feature(1),feature(0)]};
assert.equal(nagasakiTileBounds(other),null);
assert.equal(nagasakiTileBounds({...p,z:16}),null);
assert.deepEqual(validateNagasakiCatalog(doc,p).map(q=>q.id),[107944,107942]);
assert.equal(validateNagasakiCatalog(doc,p)[0].url,'https://gsvrg.ipri.aist.go.jp/3ddb-pds/copc/107944.copc.laz');
for(const mutate of [
 f=>{f.properties.license='CC BY-NC 4.0'},f=>{f.properties.downloadable=false}, f=>{f.properties.author='other'},
 f=>{f.properties.external_links[0].external_link='https://data.unverified.org/3ddb-pds/copc/107944.copc.laz'},
 f=>{f.properties.external_links[0].external_link='https://gsvrg.ipri.aist.go.jp/3ddb-pds/copc/107942.copc.laz'},
 f=>{f.properties.external_links[0].external_link='https://gsvrg.ipri.aist.go.jp/3ddb-pds/copc/107944.copc.laz?files=1'},
 f=>{f.geometries[0].coordinates=[[[128,32],[129,32],[128,33],[128,32]]]},
 f=>{f.geometries[0].properties.minz=-500},
]){
 const f=structuredClone(feature(0));mutate(f);
 assert.deepEqual(validateNagasakiCatalog({...doc,features:[f]},p),[]);
}
let fetches=0;
const fake=async (href,opts)=>{
 ++fetches;
 const u=new URL(href);
 assert.equal(u.host,'gsvrg.ipri.aist.go.jp');
 assert.equal(opts.redirect,'error');
 assert.equal(u.pathname,'/3ddb_demo/api/v1/services/POINTCLOUD/features');
 assert.equal(u.searchParams.get('limit'),'12');
 assert(u.searchParams.get('area').startsWith('POLYGON((129.83'));
 return new Response(JSON.stringify(doc),{headers:{'content-type':'application/json'}});
};
assert.equal((await nagasakiLidarSources(p,{fetch:fake,offline:false})).length,2);
assert.deepEqual(await nagasakiLidarSources(p,{fetch:fake,offline:true}),[]);
assert.deepEqual(await nagasakiLidarSources(other,{fetch:fake,offline:false}),[]);
assert.equal(fetches,1);
const BIG=async()=>new Response('x'.repeat(120*1024),{headers:{'content-type':'application/json'}});
assert.deepEqual(await nagasakiLidarSources(p,{fetch:BIG,offline:false}),[]);
console.log('PASS official point-cloud catalog, patch-only source identity, HTTPS path, bounded payloads and offline/no-coverage guards');

await assert.rejects(nagasakiLidarSources(p,{fetch:async()=>{throw Error('unreachable');},offline:false,reportFailure:true}),/catalogue not verified/);
assert.deepEqual(await nagasakiLidarSources(p,{fetch:async()=>new Response(JSON.stringify({type:'FeatureCollection',features:[]}),{headers:{'content-type':'application/json'}}),offline:false,reportFailure:true}),[]);
