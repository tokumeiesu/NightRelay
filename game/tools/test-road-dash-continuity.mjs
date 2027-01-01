import assert from 'node:assert/strict';
import {bbox,normalizeRoadFixtures} from './road-fixtures.mjs';
import {tileAt} from './import-map.mjs';
for(const [lat,lon] of [[35.7031,139.7456],[51.494,-.04788],[-33.868,151.209]]){
 const a=tileAt(lat,lon),b={...a,x:a.x+1}, west=bbox(a),edge=west[2],y=(west[1]+west[3])/2;
 const row=(id,properties)=>({id:'way/'+id,geometry:{type:'LineString',coordinates:[[edge-.00022,y-.00003],[edge-.00008,y],[edge+.00022,y]]},properties});
 const base={road_marking:'lane_divider',colour:'white',stroke:'dashed'};
 const collection={type:'FeatureCollection',features:[row(300,base),row(301,{...base,stroke:'solid',colour:'yellow'}),row(302,{...base,bridge:'yes'}),row(303,{...base,tunnel:'yes'}),row(304,{...base,layer:'1'})]};
 const get=t=>normalizeRoadFixtures(t,collection).marks;
 const W=get(a),E=get(b),dash=x=>x.filter(v=>v.kind==='white-lane-dashed'), d=(x,y)=>Math.hypot((x[0]-y[0])*Math.cos((x[1]+y[1])*Math.PI/360),x[1]-y[1])*11131949;
 assert.ok(W.length>=2&&E.length>=2);
 assert.ok([...W,...E].every(m=>!m.id.match(/w30[234]:/)));
 assert.ok([...W,...E].filter(m=>m.kind==='yellow-lane-solid').every(m=>m.dashPhaseCm===undefined));
 const L=dash(W).at(-1),R=dash(E)[0];
 assert.ok(Math.abs(L.shape[1][0]-R.shape[0][0])<1.e-8);
 const gap=((R.dashPhaseCm-L.dashPhaseCm-d(...L.shape)+9000)%600);
 assert.ok(gap<4||gap>596,[lat,lon,gap]);
 console.log('PASS fixed dash cadence across adjacent tiles',lat,lon,'phase residual cm',Math.min(gap,600-gap).toFixed(2));
}
