import assert from 'node:assert/strict';
import {mkdtemp,mkdir,rm,writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {sha} from './import-map.mjs';
import {inspectRPC} from './rpc-input.mjs';

const folder=await mkdtemp(join(tmpdir(),'night-relay-oneview-'));
try{
  const p={z:17,x:64721,y:44988},root=join(folder,'satellite-rpc');
  await mkdir(root,{recursive:true});
  const bytes=Buffer.from('test chip identity');
  const view={file:'oblique.tif',sha256:sha(bytes)};
  await writeFile(join(root,view.file),bytes);
  const d={schema:1, patch:p, datum:'WGS84-ellipsoid',
    rightsConfirmed:true,derivativesAllowed:true,registered:true,source:'Synthetic registered imagery',
    license:'CC0',noncommercial:false, minHeightM:0,maxHeightM:28,stepM:1,views:[view]};
  const file=join(root,'17-'+p.x+'-'+p.y+'.json');
  const test=async (metadata,state)=>{
    const bytes=Buffer.from(JSON.stringify(metadata));
    await writeFile(file,bytes);
    const r=await inspectRPC(folder,p,{nc:false});
    assert.equal(r.state,state);
    assert.equal(r.views,state==='registered'?sha(bytes):undefined);
  };
  await test(d,'registered');
  await test({...d,groundEllipsoidM:false},'invalid-ground-anchor');
  await test({...d,groundEllipsoidM:27},'invalid-ground-anchor');
  await test({...d,groundEllipsoidM:4,rightsConfirmed:false},'rights-or-registration');
  await test({...d,groundEllipsoidM:4},'registered');
  const eight=[view];
  for(let i=2;i<=8;i++){
    const content=Buffer.from('independent bytes '+i),file='view-'+i+'.tif';
    await writeFile(join(root,file),content);
    eight.push({file,sha256:sha(content)});
  }
  await test({...d,views:eight},'view-epoch-mismatch');
  const dates=eight.map(v=>({...v,captureDate:'2026-02-08'}));
  await test({...d,views:dates},'registered');
  await test({...d,views:dates.map((v,i)=>i===3?{...v,captureDate:'2025-02-08'}:v)},'registered');
  await test({...d,views:[...dates.slice(0,7),view]},'view-epoch-mismatch');
  await test({...d,views:dates.map(v=>({...v,captureDate:'2026-02-30'}))},'view-epoch-mismatch');
  await test({...d,views:[...dates,...dates.slice(0,1)]},'need-1-to-8-views');
  for(const source of ['NASA Blue Marble','EOxCloudless 2024','Sentinel-2 S2C_52SEB_20261002_0_L2A','SWISSIMAGE']) 
    await test({...d,source,views:dates},'rights-or-registration');

  const labels=Buffer.from('test mask identity');
  const surfaceMask={file:'labels.tif',imageSha256:view.sha256,sha256:sha(labels),domain:'rpc-native-rgb-v1'};
  await writeFile(join(root,surfaceMask.file),labels);
  const masked={...d,groundEllipsoidM:4,views:[{...view,surfaceMask}]};
  await test(masked,'registered');
  const r=await inspectRPC(folder,p);
  assert.equal(r.count,1);assert.deepEqual(r.files,[view.file,surfaceMask.file]);
  await test({...masked,views:[{...view,kind:'raw-geotiff',surfaceMask}]},'invalid-surface-mask-metadata');
  await test({...masked,views:[{...view,surfaceMask:{...surfaceMask,imageSha256:'0'.repeat(64)}}]},'invalid-surface-mask-metadata');
  await writeFile(join(root,surfaceMask.file),Buffer.from('swapped mask'));
  await test(masked,'view-hash-mismatch');
  await writeFile(join(root,view.file),Buffer.from('bytes changed'));
  await test({...d,groundEllipsoidM:4},'view-hash-mismatch');
  console.log('PASS automatic single ground candidate, malformed explicit ground rejected, permission and exact image hash enforced');
} finally {
  await rm(folder,{recursive:true,force:true});
}
