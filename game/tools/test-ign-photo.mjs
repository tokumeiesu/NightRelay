import assert from 'node:assert/strict';
import {mkdir,mkdtemp,readFile,rm,writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {execFileSync} from 'node:child_process';
import {tileAt,sha} from './import-map.mjs';
import {ignRoofTile,ignRoofURL,IGN_HOST} from './ign-photo.mjs';
import {recoveryPhoto,ROOF_ONLY} from './recovery-photo.mjs';
const p=tileAt(48.859,2.345,17),japan=tileAt(35.739,139.75,17),cross=tileAt(50.972,2.2,17);
const prefix=await mkdtemp(resolve(tmpdir(),'nr-ign-')),out=resolve(prefix,'out');
const py=process.env.NR_TEST_PYTHON??process.env.NIGHTRELAY_GEO_PYTHON??'/usr/bin/python3';
let requests=0;
const fixture=execFileSync(py,['-B','-c',[
 'from PIL import Image,ImageDraw',
 'from sys import stdout',
 'im=Image.new("RGB",(256,256),(60,131,92))',
 'd=ImageDraw.Draw(im)',
 'for i in range(9):',
 ' for j in range(9):',
 '  d.rectangle([i*29,j*32,i*29+13,j*32+16],fill=(80+i*13,63+j*15,115+j*8))',
 'im.save(stdout.buffer,format="JPEG",quality=88)'
].join('\n')]);
try{
 await mkdir(out);
 assert.equal(ignRoofURL(japan),null);assert.equal(ignRoofURL({...p,z:18}),null);
 const asked=async(url,host,cap)=>{
  requests++;assert.equal(host,IGN_HOST);
  const u=new URL(url);assert.equal(u.hostname,IGN_HOST);assert.equal(u.searchParams.get('LAYER'),'HR.ORTHOIMAGERY.ORTHOPHOTOS');
  assert.equal(u.searchParams.get('TILEMATRIXSET'),'PM');assert.equal(u.searchParams.get('TILECOL'),String(p.x));
  assert.equal(u.searchParams.get('TILEROW'),String(p.y));assert.equal(cap,512*1024);return fixture;
 };
 const i=await recoveryPhoto(prefix,p,out,{getBytes:asked});
 assert.equal(i.roofOnlyProvenance,ROOF_ONLY);assert.equal(i.roofOnlySha256,sha(fixture));assert.match(i.roofOnlyAttribution,/IGN France/);
 assert.equal(i.grid,undefined);assert.equal(i.photoId,undefined);
 assert.equal((await readFile(resolve(out,'roof-evidence.jpg'))).compare(fixture),0);
 assert.equal((await ignRoofTile(prefix,p,{offline:true,getBytes:asked})).bytes.compare(fixture),0);assert.equal(requests,1);
 const path=resolve(prefix,'ign-roof-ortho-v1','17-'+p.x+'-'+p.y+'.jpg.sha256');await writeFile(path,'0'.repeat(64));
 assert.equal(await ignRoofTile(prefix,p,{offline:true,getBytes:asked}),null);
 assert.equal(await ignRoofTile(prefix,cross,{getBytes:async()=>Buffer.from('<not a JPEG>')}),null);
 console.log('PASS France IGN licensed roof-only entry, exact WMTS index, RGB bytes and SHA, offline cache, malformed image and geographic guard');
}finally{await rm(prefix,{recursive:true,force:true});}
