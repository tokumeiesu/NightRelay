import assert from 'node:assert/strict';
import {mkdtemp,rm,stat} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {setTimeout as wait} from 'node:timers/promises';
import {sceneSection} from './live-enrichment.mjs';
import {vectorTile} from './overture.mjs';
import {nearPhoto} from './near-photo.mjs';
import {tileAt} from './import-map.mjs';
import {tileCenter} from './window.mjs';
const tmp=await mkdtemp(join(tmpdir(),'nr-progress-'));
const t=tileAt(35.7387,139.7568),{lat,lon}=tileCenter(t);
const feature={type:'Feature',properties:{height:9},geometry:{type:'Polygon',coordinates:[[[lon,lat],[lon+.0001,lat],[lon+.0001,lat-.0001],[lon,lat-.0001],[lon,lat]]]}};
const road={type:'Feature',properties:{subtype:'road',class:'residential'},geometry:{type:'LineString',coordinates:[[lon-.0001,lat-.00027],[lon+.00035,lat-.00027]]}};
const doc=(...features)=>({type:'FeatureCollection',features});
try{
 const numbers=[];
 for(let rep=0;rep<3;rep++){
  const d=join(tmp,'vector-'+rep),calls=[];
  const fetch=async(type)=>{calls.push(type);if(type==='building'){await wait(35);return doc(feature);}await wait(230);return doc(road);};
  const survey=async(D,T,online)=>{if(online)await wait(360);return [];};
  const vector=(dir,t,opts)=>vectorTile(dir,t,{...opts,query:fetch});
  const progress=[],start=performance.now();
  const final=await sceneSection(d,t,1,0,{load:vector,measure:survey,lat,lon,onPreview:async r=>{progress.push({r,elapsed:performance.now()-start});}});
  const cold=performance.now()-start;
  assert.deepEqual(calls.sort(),['building','segment']);
  assert.equal(progress.length,1);
  assert.equal(progress[0].r.stage,'source-buildings');
  assert.equal(progress[0].r.buildings.length,1);assert.equal(progress[0].r.roads.length,0);
  assert.equal(final.buildings.length,1);assert.equal(final.roads.length,1);
  assert.equal(final.stage,'complete');assert.equal(final.incomplete,false);
  assert.equal(progress[0].r.buildings[0].observedHeight,final.buildings[0].observedHeight);
  assert(progress[0].elapsed<cold-200,progress[0].elapsed);
  const t1=performance.now(),warmPreview=[];
  const revisit=await sceneSection(d,t,1,0,{load:vector,measure:survey,lat,lon,onPreview:async r=>warmPreview.push({r,elapsed:performance.now()-t1})});
  assert.equal(warmPreview[0].r.stage,'verified-cache');assert.equal(revisit.buildings.length,1);
  assert.equal(calls.length,2);
  numbers.push({first:Math.round(progress[0].elapsed),finished:Math.round(cold),revisit:Math.round(warmPreview[0].elapsed)});
 }
 const only=join(tmp,'partial');
 const partial=await vectorTile(only,t,{query:async k=>{if(k==='building')return doc(feature);throw Error('road provider unavailable');}});
 assert.equal(partial.geometryOnly,true);assert.equal(partial.buildings.length,1);
 assert.equal((await vectorTile(only,t,{allowNetwork:false})).buildings.length,1);
 await assert.rejects(stat(join(only,'overture-vectors-v3','14-'+t.x+'-'+t.y+'.json')));
 // Two clients simultaneously ask for exactly the same photo; only one
 // child quartet is downloaded. Benchmark counters, not Internet SLA.
 const photo=t13=>Buffer.concat([Buffer.from('ffd8fffe0003','hex'),Buffer.from([t13]),Buffer.from('ffc0000b080100010001011100ffd9','hex')]);
 let hits=0;const download=async()=>{hits++;await wait(45);return photo(4);};
 const tile=tileAt(lat,lon,17),world=join(tmp,'photos');
 const [a,b]=await Promise.all(['a','b'].map(x=>nearPhoto(world,tile,join(world,x),{getBytes:download,exportCache:async()=>false})));
 assert(a.ready&&b.ready);assert.equal(hits,4);
 assert((await nearPhoto(world,tile,join(world,'revisit'),{getBytes:download,exportCache:async()=>false})).ready);
 assert.equal(hits,4);
 console.log('PASS split sources, no duplicate photo download and verified warm reads; timing fixture ms '+JSON.stringify(numbers));
}finally{await rm(tmp,{recursive:true,force:true});}
