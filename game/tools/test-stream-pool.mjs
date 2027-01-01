import assert from 'node:assert/strict';
import {orderedPool} from './stream-pool.mjs';
const events=[],releases=[];let active=0,peak=0;
const run=orderedPool([0,1,2,3,4,5],3,async n=>{active++;peak=Math.max(peak,active);events.push(n);await new Promise(resolve=>releases[n]=resolve);active--;if(n===4)throw Error('missing');return n*2;},done=>events.push('done'+done));
assert.deepEqual(events,[0,1,2]);
const flush=()=>new Promise(resolve=>setImmediate(resolve));
releases[1]();await flush();assert.equal(events.at(-1),3); // slow tile 0 must not block tile 3
releases[2]();await flush();assert.equal(events.at(-1),4);
releases[4]();await flush();assert.equal(events.at(-1),5);
releases[5]();releases[3]();releases[0]();const result=await run;
assert.equal(peak,3);assert.deepEqual(result.map(r=>r.value),[0,2,4,6,undefined,10]);assert.equal(result[4].status,'rejected');assert.equal(active,0);
assert.deepEqual(events.filter(e=>typeof e==='string'),['done1','done2','done3','done4','done5','done6']);
assert.deepEqual(await orderedPool([],3,()=>{throw Error('not called')}),[]);await assert.rejects(()=>orderedPool([1],0,()=>{}),RangeError);
console.log('PASS bounded rolling queue / no batch barrier / stable result order / failure isolation');
