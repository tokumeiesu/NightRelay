import assert from 'node:assert/strict';
import {sceneInfrastructure} from './scene-infrastructure.mjs';
import {continuousDeck} from './bridge-policy.mjs';
const box=[139,35,139.01,35.01], left=[139.0002,35.0002], a=[139.001,35.001], b=[139.0012,35.0012], right=[139.002,35.002];
const w=(id,coordinates,patch={})=>({id:'way/'+id,properties:{highway:'trunk',oneway:'no',lanes:'4',ref:'Synthetic-1',...patch},geometry:{type:'LineString',coordinates}});
const deck=w(2,[a,b],{bridge:'yes',layer:'1'}), roads=[w(1,[left,a]),deck,w(3,[b,right])];
const marks=(roads,side)=>sceneInfrastructure(box,roads,{grounds:[]},[],{code:'',side}).marks;
for(const side of ['left','right']){
 const full=marks(roads,side);
 const d=full.filter(x=>x.kind==='orange-opposing-deck-layout');
 assert(d.length>=1&&d.every(x=>x.grade===1&&x.deckWay==='2'&&x.id.startsWith('osm:w2:')));
 assert.deepEqual(d[0].shape[0],a);assert.deepEqual(d.at(-1).shape[1],b);
 assert(full.filter(x=>x.kind==='white-lane-layout').every(x=>!x.id.startsWith('osm:w2:')));
 for(const candidates of [[roads[0],deck],[roads[0],deck,w(3,[b,right],{ref:'Synthetic-2'})],
  [roads[0],deck,w(3,[b,right],{lanes:'2'})],[roads[0],deck,w(3,[b,right],{oneway:'yes'})],
  [...roads,w(4,[b,[139.0012,35.003]])],[roads[0],deck,w(3,[b,[139.0012,35.003]])],
  [roads[0],deck,w(3,[b,right],{bridge:'yes',layer:'2'})]]){
    assert.equal(marks(candidates,side).filter(x=>x.kind==='orange-opposing-deck-layout').length,0);
 }
}
assert(!continuousDeck({verifiedBridge:false,grade:1,start:[{}],end:[{}]}));
console.log('PASS same-road deck continuation LHT/RHT and unknown, junction, one-way, role and level rejection');
