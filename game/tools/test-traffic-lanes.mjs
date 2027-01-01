import assert from 'node:assert/strict';
import {mkdtemp,readFile,writeFile,rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {vectorTile} from './overture.mjs';
import {tileAt,sha} from './import-map.mjs';
import {graphFromSegments} from './traffic-graph.mjs';
import {trafficSeeds} from './traffic-sim.mjs';
import {drivingSide,TRAFFIC_LANE_VERSION} from './traffic-lanes.mjs';

const map=(...features)=>({type:'FeatureCollection',features});
const road=(id,coords,a={})=>({id,geometry:{type:'LineString',coordinates:coords},properties:{subtype:'road',class:'residential',connectors:[{connector_id:id+'0',at:0},{connector_id:id+'1',at:1}],...a}});
const endpoint=(x,y)=>[[x,y],[x+.001,y]];
const locs={tokyo:[139.76,35.67],ny:[-73.98,40.75],london:[-.128,51.506],paris:[2.3,48.85],hk:[114.169,22.319],macau:[113.549,22.194],shenzhen:[114.057,22.543],dar:[39.267,-6.812],madrid:[-3.697,40.417],stThomas:[-64.925,18.342],puertoRico:[-66.11,18.414]};
for(const place of ['tokyo','london','hk','macau','dar','stThomas'])assert.equal(drivingSide(locs[place]),'left',place);
for(const place of ['ny','paris','shenzhen','madrid','puertoRico'])assert.equal(drivingSide(locs[place]),'right',place);
assert.equal(drivingSide([0,0]),null);
assert.equal(drivingSide([NaN,0]),null);

for(const [name,[x,y]] of Object.entries(locs)){
 const expected=drivingSide([x,y]), f=road('a',endpoint(x,y));
 const routes=trafficSeeds(graphFromSegments(map(f)));
 assert.equal(routes.length,2,name);
 const [east,west]=routes;
 assert.equal(east.heading,'forward');
 assert.equal(west.heading,'backward');
 assert(east.shape[0][0]<east.shape[1][0]&&west.shape[0][0]>west.shape[1][0]);
 assert(east.shape.every(p=>expected==='left'?p[1]>y:p[1]<y),name);
 assert(west.shape.every(p=>expected==='left'?p[1]<y:p[1]>y),name);
}
const eastTokyo=endpoint(...locs.tokyo), deny={access_type:'denied',when:{heading:'forward',mode:['motor_vehicle']}};
const skip=(id,coords,props)=>assert.deepEqual(trafficSeeds(graphFromSegments(map(road(id,coords,props)))),[]);
skip('water',endpoint(0,0),{});
skip('partial',eastTokyo,{access_restrictions:[{...deny,between:[.4,.6]}]});
skip('conditional',eastTokyo,{access_restrictions:[{...deny,when:{...deny.when,during:'06:00-19:00'}}]});
skip('reversible',eastTokyo,{oneway:'reversible'});
skip('bridge',eastTokyo,{road_flags:[{values:['is_bridge']}]});
for(const props of [{access_restrictions:[deny]},{tags:{oneway:'-1'}},{oneway:-1}]){
 const lanes=trafficSeeds(graphFromSegments(map(road('reverse',eastTokyo,props))));
 assert.equal(lanes.length,1);assert.equal(lanes[0].heading,'backward');assert.equal(lanes[0].lane,'oneway');assert.equal(lanes[0].shape[0][1],locs.tokyo[1]);
 assert(lanes[0].shape[0][0]>lanes[0].shape[1][0]);
}
const curve=trafficSeeds(graphFromSegments(map(road('curve',[[139.76,35.67],[139.761,35.67],[139.762,35.671]]))));
assert.equal(curve.length,2);for(const l of curve)assert.equal(l.shape.length,3);
const seam=trafficSeeds(graphFromSegments(map(road('seam',[[179.9999,-16.7],[-179.9997,-16.7]],{driving_side:'left'}))));
assert.equal(seam.length,2);assert(seam[0].shape.every(p=>p[1]>-16.7));
assert.deepEqual(trafficSeeds({rulesVersion:2,edges:[]}),[]);

const dir=await mkdtemp(resolve(tmpdir(),'nr-road-side-'));
try{
 const t=tileAt(locs.tokyo[1],locs.tokyo[0]),calls=[];
 const query=async type=>{calls.push(type);return type==='segment'?map(road('t',eastTokyo)):map()};
 const geom=await vectorTile(dir,t,{query});
 const f=resolve(dir,'overture-vectors-v3',`${t.z}-${t.x}-${t.y}.json.traffic.json`), bytes=await readFile(f);
 const sidecar=JSON.parse(bytes);
 assert.equal(sidecar.laneVersion,TRAFFIC_LANE_VERSION);
 assert.equal(sidecar.simulationLinks.length,2);
 assert.equal(await readFile(f+'.sha256','utf8'),sha(bytes));
 delete sidecar.laneVersion;
 const old=Buffer.from(JSON.stringify(sidecar));
 await writeFile(f,old);await writeFile(f+'.sha256',sha(old));
 calls.length=0;
 assert.deepEqual(await vectorTile(dir,t,{query}),geom);
 assert.deepEqual(calls,['segment']); // refresh sidecar, no building re-download
 assert.equal(JSON.parse(await readFile(f)).simulationLinks.length,2);
}finally{await rm(dir,{recursive:true,force:true})}
console.log('PASS actual vector sidecar: left/right jurisdictions, both directions, curve/date line, one-way legal orientation, stale cache refresh, no lane guessed for unknown/reversible access');
