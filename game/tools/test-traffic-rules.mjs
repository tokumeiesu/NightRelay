import assert from 'node:assert/strict';import {edgeRules,canTransition} from './traffic-rules.mjs';import {graphFromSegments,previewRoute,directedEdges} from './traffic-graph.mjs';
const deny={access_type:'denied',when:{heading:'backward',mode:['motor_vehicle']}};
assert.equal(edgeRules({access_restrictions:[deny]},'forward',0,1).allowed,true);assert.equal(edgeRules({access_restrictions:[deny]},'backward',0,1).allowed,false);
assert.equal(edgeRules({access_restrictions:[{...deny,between:[.5,1]}]},'backward',0,.4).allowed,true);
assert.equal(edgeRules({speed_limits:[{max_speed:{value:10,unit:'mph'}}]},'forward',0,1).speedKph,16.09344);
assert.equal(edgeRules({access_restrictions:[{access_type:'allowed',when:{during:'unknown'}}]},'forward',0,1).allowed,false);
const a={from:'a',to:'b',turns:[{connector:'b',segment:'B',heading:'forward'}]};assert.equal(canTransition(a,{from:'b',to:'c',segment:'B',heading:'forward'}),false);assert.equal(canTransition(a,{from:'b',to:'c',segment:'B',heading:'backward'}),true);
let f={type:'FeatureCollection',features:[{id:'A',properties:{subtype:'road',class:'residential',connectors:[{connector_id:'a',at:0},{connector_id:'b',at:1}],access_restrictions:[deny]},geometry:{type:'LineString',coordinates:[[0,0],[.001,0]]}}]};let g=graphFromSegments(f);assert.equal(directedEdges(g).length,1);assert.equal(previewRoute(g,'b').route.length,0);assert.equal(previewRoute(g,'a').route.length,1);console.log('PASS scoped access, directional topology, speed units and turns');
