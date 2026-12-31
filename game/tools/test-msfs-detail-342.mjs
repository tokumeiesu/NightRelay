import assert from 'node:assert/strict';
import {mkdtemp,mkdir,writeFile,readFile,rm,readdir} from 'node:fs/promises';
import {join} from 'node:path';import {tmpdir} from 'node:os';import {execFileSync} from 'node:child_process';
import {tileAt,sha} from './import-map.mjs';import {jpegSize} from './window.mjs';
import {exportMSFS} from './msfs-runtime.mjs';import {importExternalDetail,loadDetail} from './detail.mjs';import {livePhoto} from './live-photo.mjs';
const dir=await mkdtemp(join(tmpdir(),'nr342-')),t=tileAt(0,0),jpg=Buffer.from('ffd8ffc0000b080100010001011100ffd9','hex');
const prev=process.env.NIGHTRELAY_NONCOMMERCIAL;delete process.env.NIGHTRELAY_NONCOMMERCIAL;
try{
 const cache=join(dir,'cache'),provider=join(dir,'provider.json'),out=join(dir,'out');await mkdir(cache);await mkdir(out);
 await writeFile(provider,JSON.stringify({allowGameUse:true,license:'fixture only',attribution:'authorized test imagery',keyTemplate:'https://example.invalid/{z}/{x}/{y}.jpg'}));
 await writeFile(join(dir,'msfs-source.json'),JSON.stringify({allowGameUse:true,cache,provider}));
 const python=process.env.NR_TEST_PYTHON||'python3';
 execFileSync(python,['-B','-c',`import sqlite3,sys\nc=sqlite3.connect(sys.argv[1]);c.execute('CREATE TABLE Cache (key TEXT,raw INTEGER,expire_time REAL,mode INTEGER,filename TEXT,value BLOB)')\nx,y=map(int,sys.argv[2:]);b=bytes.fromhex('ffd8ffc0000b080100010001011100ffd9')\nfor yy in range(y*16,y*16+16):\n for xx in range(x*16,x*16+16):c.execute('INSERT INTO Cache VALUES (?,1,NULL,1,NULL,?)',(f'https://example.invalid/18/{xx}/{yy}.jpg',b))\nc.commit();c.close()`,join(cache,'cache.db'),String(t.x),String(t.y)]);
 assert.equal(await exportMSFS(dir,t,{python,grid:8}),false);assert(await exportMSFS(dir,t,{python,grid:16}));
 const exchange=join(dir,'external-xyz'),pack=join(exchange,(await readdir(exchange))[0]),manifest=JSON.parse(await readFile(join(pack,'manifest.json'),'utf8'));assert.equal(Object.keys(manifest.tiles).length,256);
 const live=await livePhoto(dir,t,{grid:4,getBytes:async()=>{throw Error('No network allowed')}});assert.equal(live.ready,true);assert.equal(live.grid,16);assert.equal(live.attribution,'authorized test imagery');
 assert.deepEqual(await readFile(join(dir,'regions',`14-${t.x}-${t.y}`,'photo-hd18-15-15.jpg')),jpg);
 assert.equal(await importExternalDetail(exchange,out,t,jpegSize,{grid:16}),'authorized test imagery');
 process.env.NIGHTRELAY_NONCOMMERCIAL='0';await assert.rejects(()=>importExternalDetail(exchange,out,t,jpegSize,{grid:16}));delete process.env.NIGHTRELAY_NONCOMMERCIAL;
 const first=Object.keys(manifest.tiles)[0];await writeFile(join(pack,first),Buffer.from('bad'));await assert.rejects(()=>importExternalDetail(exchange,out,t,jpegSize,{grid:16}));
 await writeFile(join(pack,first),jpg);manifest.allowGameUse=false;await writeFile(join(pack,'manifest.json'),JSON.stringify(manifest));await assert.rejects(()=>importExternalDetail(exchange,out,t,jpegSize,{grid:16}));
 let inflight=0,peak=0,calls=0;const jp=tileAt(35.65,139.7);await loadDetail(out,jp,{grid:4,jpegSize,getBytes:async(u,h,max)=>{assert(u.includes('/16/'));assert(max>=jpg.length);calls++;peak=Math.max(peak,++inflight);await new Promise(r=>setTimeout(r,2));inflight--;return jpg;}});assert.equal(calls,16);assert.equal(peak,4);await loadDetail(out,jp,{grid:4,offline:true,jpegSize,getBytes:async()=>{throw Error('network')}});
 console.log('PASS 256 SQLite z18 children, direct jump from z16 request, incomplete/hash/license rejection, four concurrent regional requests, offline reuse');
}finally{if(prev===undefined)delete process.env.NIGHTRELAY_NONCOMMERCIAL;else process.env.NIGHTRELAY_NONCOMMERCIAL=prev;await rm(dir,{recursive:true,force:true});}
