import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {readFile,mkdtemp,rm} from 'node:fs/promises';
import {resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {worldRoads} from './live-enrichment.mjs';
import {tileAt,sha} from './import-map.mjs';

const cpp=process.argv[2]; if(!cpp)throw Error('Pass the compiled test-npc-road-motion executable');
const world=await mkdtemp(resolve(tmpdir(),'nr-npc-entry-'));
const fc=(...features)=>({type:'FeatureCollection',features});
const rows=[];
try{
  for(const [name,lon,lat] of [['tokyo',139.76,35.67],['newYork',-73.98,40.75]]){
    const t=tileAt(lat,lon);
    const road={id:name,geometry:{type:'LineString',coordinates:[[lon-.0005,lat],[lon+.00055,lat]]},properties:{class:'residential',subtype:'road',connectors:[{connector_id:name+'-a',at:0},{connector_id:name+'-b',at:1}]}};
    // Runtime world-road worker path; use recorded-style API fixtures offline, not live claims.
    assert(await worldRoads(world,t,{query:async type=>type==='segment'?fc(road):fc()}));
    const f=resolve(world,'overture-vectors-v3',`14-${t.x}-${t.y}.json.traffic.json`), raw=await readFile(f);
    assert.equal(await readFile(f+'.sha256','utf8'),sha(raw));
    const doc=JSON.parse(raw);assert.equal(doc.simulationLinks.length,2);
    for(const lane of doc.simulationLinks){
      assert.equal(lane.lane,name==='tokyo'?'left':'right');
      const s=lane.heading==='forward'?1:-1; 
      const xy=lane.shape.map(([a,b])=>[(a-lon)*111195*Math.cos(lat*Math.PI/180),(b-lat)*111195]);
      assert(xy.every(([,y])=>Math.sign(y)===(name==='tokyo'?s:-s)));
      rows.push(`${name}-${lane.heading} ${s} ${xy.length} ${xy.flat().join(' ')}`);
    }
  }
  const result=spawnSync(cpp,['--fixture-stdin'],{input:rows.join('\n'),encoding:'utf8'});
  process.stdout.write(result.stdout??'');process.stderr.write(result.stderr??'');
  assert.equal(result.status,0);
}finally{await rm(world,{recursive:true,force:true});}
