import assert from 'node:assert/strict';
import {mkdtemp,mkdir,writeFile,readFile,rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';import {join} from 'node:path';
import {tileAt,sha} from './import-map.mjs';import {jpegSize} from './window.mjs';
import {loadDetail,importExternalDetail} from './detail.mjs';import {exportMSFS} from './msfs-runtime.mjs';
const root=await mkdtemp(join(tmpdir(),'nr318-'));try{
const t=tileAt(35.65,139.7), jpg=Buffer.from('ffd8ffc0000b080100010001011100ffd9','hex'),folder=join(root,'photos');await mkdir(folder);let calls=0;
await loadDetail(folder,t,{grid:8,jpegSize,getBytes:async(u,h)=>{assert.match(u,/seamlessphoto\/17\//);assert.equal(h,'cyberjapandata.gsi.go.jp');calls++;return jpg;}});assert.equal(calls,64);assert.deepEqual(await readFile(join(folder,'photo-hd17-7-7.jpg')),jpg);await loadDetail(folder,t,{grid:8,offline:true,jpegSize});
const provider=join(root,'provider.json');await writeFile(provider,JSON.stringify({allowGameUse:true,license:'test permission',attribution:'test source',keyTemplate:'https://example.invalid/{z}/{x}/{y}.jpg'}));await writeFile(join(root,'msfs-source.json'),JSON.stringify({allowGameUse:true,provider,cache:join(root,'fixture-cache')}));let invoked=0;
const invoke=async args=>{invoked++;assert.match(args[0],/msfs-exporter[\\/]export_region.py$/);assert.equal(args[2],provider);const dest=args[3],tiles={};for(let dy=0;dy<4;dy++)for(let dx=0;dx<4;dx++){let x=t.x*4+dx,y=t.y*4+dy,k=`16/${x}/${y}.jpg`;await mkdir(join(dest,'16',String(x)),{recursive:true});await writeFile(join(dest,k),jpg);tiles[k]=sha(jpg);}await writeFile(join(dest,'manifest.json'),JSON.stringify({schema:1,allowGameUse:true,license:'test permission',attribution:'test source',tiles}));};
assert(await exportMSFS(root,t,{invoke}));assert(await exportMSFS(root,t,{invoke}));assert.equal(invoked,1);assert.equal(await importExternalDetail(join(root,'external-xyz'),folder,t,jpegSize),'test source');
process.env.NIGHTRELAY_NONCOMMERCIAL='0';assert.equal(await exportMSFS(root,t,{invoke}),false);await assert.rejects(importExternalDetail(join(root,'external-xyz'),folder,t,jpegSize));console.log('PASS zoom17 64 children / cache reuse / bundled MSFS invocation / permission mode');
}finally{await rm(root,{recursive:true,force:true});}
