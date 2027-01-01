import assert from 'node:assert/strict';
import {discoverSpotArchive,spotArchiveSummary} from './spot-archive.mjs';
const polygon=(l,r)=>({type:'Polygon',coordinates:[[[l,32.6],[r,32.6],[r,33.2],[l,33.2],[l,32.6]]]});
const shape=polygon(129.2,130.2),at=[32.84,129.83555];
const raw=(i,more={})=>({type:'Feature',geometry:shape,assets:{sample:{roles:['data'],type:'application/zip',
 href:'https://geodes-portal.cnes.fr/api/download/URN:FEATURE:DATA:gdh:1bbd7758-690f-3402-8179-c6dce046f8ac:V1/files/2d4d30c1821e31cb9f84dc336ce9e5ce'}},properties:{
 dataset:'SWH_SPOT5_L1',platform:'SPOT5','processing:level':'L1A',scene_id:'scene-'+String(i).padStart(3,'0'),instrument:'HRG2',
 start_datetime:i<12?'2009-02-04T02:07:28Z':'2011-02-04T02:07:28Z',image_quality:'NORMAL','eo:cloud_cover':i%2?20:30,sensor_angle:i-12,...more}});
const noCover=raw(91);noCover.geometry=polygon(129.2,129.5);
const farSide=raw(95);farSide.geometry=polygon(178,-178);
const orphan=raw(92);orphan.assets={sample:{roles:['overview'],type:'image/jpg',href:'https://geodes-portal.cnes.fr/quicklook'}};
const wrongHost=raw(99);wrongHost.assets.sample.href=wrongHost.assets.sample.href.replace('geodes-portal.cnes.fr','example.org');
const clip=raw(98);clip.geometry={type:'Polygon',coordinates:[...shape.coordinates,...polygon(129.8,129.9).coordinates]};
const doc={type:'FeatureCollection',features:[...Array.from({length:24},(_,i)=>raw(i)),raw(1),raw(94,{'processing:level':'L1C'}),noCover,orphan,farSide,wrongHost,clip]};
const r=spotArchiveSummary(doc,...at);
assert.equal(r.status,'catalog-only');assert.equal(r.registeredViews,0);assert.equal(r.available,24);assert.equal(r.dates,2);assert.equal(r.clearCandidates,12);assert.deepEqual(r.angles,[-11,11]);
let asked=0;
const got=await discoverSpotArchive(...at,{offline:false,fetch:async(url,opts)=>{
 ++asked;const u=new URL(url);assert.equal(u.hostname,'geodes-portal.cnes.fr');assert.match(u.pathname,/\/SWH_SPOT5_L1\/items$/);
 assert.equal(u.searchParams.get('limit'),'100');assert.equal(opts.redirect,'error');return new Response(JSON.stringify(doc));
}});
assert.deepEqual(got,r);assert.equal(asked,1);
assert.equal((await discoverSpotArchive(...at,{offline:true,fetch:async()=>{throw Error('no request');}})).status,'offline');
assert.equal((await discoverSpotArchive(...at,{offline:false,fetch:async()=>new Response('x'.repeat(1_100_000))})).status,'catalog-unavailable');
console.log('PASS bounded CNES L1A catalog: exact coordinates, old views distinct, no ORTHO/quicklooks/unknown host, unsigned scene list only');
