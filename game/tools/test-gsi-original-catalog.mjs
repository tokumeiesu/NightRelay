import assert from 'node:assert/strict';
import {mkdtemp,rm,writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {gsiOriginalCatalogue} from './gsi-original-catalog.mjs';
const dir=await mkdtemp(join(tmpdir(),'nr-gsi-index-')),p={z:17,x:112808,y:52864};
const f=(id,d)=>({type:'Feature',geometry:{type:'Point',coordinates:[129.8373,32.8412]},properties:{ID:id,'撮影年月日':d,'撮影高度':3129,'撮影縮尺':10000,'カラー種別':'カラー','撮影計画機関':'国土地理院'}});
let calls=0;
const get=async u=>{
 assert(u.startsWith('https://cyberjapandata.gsi.go.jp/xyz/pp/14/'));
 calls++;
 return new Response(String.fromCharCode(0xfeff)+JSON.stringify({type:'FeatureCollection',features:[
  f(2232357,'2025-04-27'),f(2232418,'2025-04-27'),f(1201944,'2010-05-14'),f(2249522,'bad')
 ]}),{status:200});
};
try{
 const n=await gsiOriginalCatalogue(dir,p,{fetcher:get,offline:false});
 assert.equal(calls,4);
 assert.equal(n.sourceTiles,4);assert.equal(n.candidateCentres,3);assert.equal(n.years,2);assert.equal(n.daysWithMultipleCentres,1);
 assert.equal(n.verifiedViews,0);assert.equal(n.imageDownloads,0);assert.equal(n.records[0].id,2232357);
 assert.deepEqual(await gsiOriginalCatalogue(dir,p,{offline:true}),n);
 assert.equal(await gsiOriginalCatalogue(dir,{z:17,x:100,y:100},{fetcher:get}),null);
 await writeFile(join(dir,'gsi-camera-index-v1','14-14101-6608.json'),'corrupt');
 const broken=await gsiOriginalCatalogue(dir,p,{offline:true});
 assert.equal(broken.sourceTiles,3);assert.equal(broken.state,'partial catalogue');assert.equal(broken.verifiedViews,0);
 assert.equal(calls,4);
 console.log('PASS official GSI BOM candidate intake: bounded hosts, dedup across tiles, verified cache, corrupt entry rejected, no claim of geometry');
}finally{await rm(dir,{recursive:true,force:true});}
