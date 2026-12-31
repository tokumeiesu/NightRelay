import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {readFile} from 'node:fs/promises';
import {dirname,resolve} from 'node:path';
import {jpegSize} from './window.mjs';
const [exe,docName,imageName]=process.argv.slice(2);
assert(exe&&docName&&imageName,'usage: <native fixture executable> <ordinary world-composite result.json> <roof-evidence.jpg>');
const d=JSON.parse(await readFile(docName,'utf8')),p=d.patch;
const single=d.image.roofOnlyProvenance==='z17-aerial-base-tint',partial=d.image.roofOnlyProvenance==='partial-z18-aerial-base-tint';
assert(d.ready&&p.z===17&&d.image.grid===0&&(single||partial));
assert(d.source.includes(d.image.roofOnlyAttribution));
const proved=[];
if(d.image.roofOnlySha256)proved.push([imageName,d.image.roofOnlySha256]);
if(partial){
 assert(Array.isArray(d.image.roofOnlyParts)&&d.image.roofOnlyParts.length>=1&&d.image.roofOnlyParts.length<=4);
 for(const part of d.image.roofOnlyParts)proved.push([resolve(dirname(imageName),'roof-evidence-'+part.index+'.jpg'),part.sha256]);
}
assert(proved.length>=1);
const latitude=Math.atan(Math.sinh(Math.PI*(1-2*(p.y+.5)/131072)));
const span=40075016.68557849*Math.cos(latitude)/131072;
const h=['photo-footprint-estimate','mapped-floor-estimate','mapped-height-attribute','relative-lidar-envelope'];
const r=['orthophoto-roof-color','orthophoto-roof-ridge','lidar-fit'];
const rows=d.buildings.filter(b=>b.provenance==='nightrelay:building-recovery'&&
  b.recoveredBuilding&&b.visualOnly&&b.volumeEvidence==='mapped-footprint-optical-roof'&&b.roofImageEvidence&&!b.roofTextureEligible);
assert(rows.length>0);
const input=[rows.length,span,...rows.flatMap(b=>[b.ring.length,h.indexOf(b.heightEvidence),r.indexOf(b.roofEvidence),b.height,0,b.roofColor,b.facadeColor,...b.ring.flat(),...b.triangles])].join(' ');
for(const [file,proof] of proved){
 const size=jpegSize(await readFile(file));assert.equal(size.w,256);assert.equal(size.h,256);
 const result=spawnSync(exe,[file,proof],{encoding:'utf8',input});
 if(result.stdout)process.stdout.write(result.stdout);
 if(result.stderr)process.stderr.write(result.stderr);
 assert.equal(result.status,0);
 const stale=spawnSync(exe,[file,'0'.repeat(64)],{encoding:'utf8',input});
 assert.equal(stale.status,3,'tampered/superseded bytes admit no recovery');
}
