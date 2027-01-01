import assert from 'node:assert/strict';
import {mkdtemp,rm,mkdir,writeFile} from 'node:fs/promises';
import {resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {spotCatalogue} from './spot-runtime.mjs';
const dir=await mkdtemp(resolve(tmpdir(),'nr-spot')),p={z:17,x:112807,y:52863};
const prev=process.env.NIGHTRELAY_OFFLINE;let jobs=0;const launch=()=>{++jobs;return null;};
try{
 process.env.NIGHTRELAY_OFFLINE='1';assert.equal(await spotCatalogue(dir,p,{launch}),null);assert.equal(jobs,0);
 delete process.env.NIGHTRELAY_OFFLINE;
 await spotCatalogue(dir,p,{launch});await spotCatalogue(dir,{...p,x:p.x+1},{launch});assert.equal(jobs,1);
 const stamp=resolve(dir,'spot-catalog-v1','last.json');
 const stub={schema:1,x:p.x,y:p.y,saved:Date.now(),result:{status:'catalog-only',available:39,registeredViews:0}};
 await writeFile(stamp,JSON.stringify(stub));
 assert.equal((await spotCatalogue(dir,p,{launch})).available,39);
 assert.equal((await spotCatalogue(dir,p,{launch})).registeredViews,0);
 await writeFile(stamp,JSON.stringify({...stub,result:{...stub.result,registeredViews:39}}));
 assert.equal(await spotCatalogue(dir,p,{launch}),null,'catalogue-only metadata cannot impersonate calibrated cameras');
}finally{if(prev===undefined)delete process.env.NIGHTRELAY_OFFLINE;else process.env.NIGHTRELAY_OFFLINE=prev;await rm(dir,{recursive:true,force:true});}
console.log('PASS exact cell catalogue, separate registration count, offline and global request cooldown');
