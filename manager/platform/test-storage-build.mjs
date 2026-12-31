import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import {markGeneratedWorkspace} from './build.mjs';
const root=fs.mkdtempSync(path.join(os.tmpdir(),'nr-generated-stage-'));
try{
 const source='a'.repeat(64),tag='2'.repeat(24),createdAt=Date.now();
 const stage=path.join(root,'BuildWork',tag+'-0000aabb');
 const temp=path.join(root,'Releases','.ue-123456ab-12ab-12ab-12ab-123456abcdef');
 markGeneratedWorkspace(stage,{kind:'build-stage',source,target:'windows',tag,createdAt});
 markGeneratedWorkspace(temp,{kind:'build-output-temp',source,target:'windows',tag,createdAt});
 const file=path.join(stage,'nightrelay-generated-work.json');
 assert.deepEqual(JSON.parse(fs.readFileSync(file)),{schema:1,kind:'build-stage',source,target:'windows',tag,createdAt,folder:path.basename(stage)});
 assert.throws(()=>markGeneratedWorkspace(stage,{kind:'build-stage',source,target:'windows',tag,createdAt}),/EEXIST/);
 assert.throws(()=>markGeneratedWorkspace(path.join(root,'BuildWork',tag+'-0000aabc'),{kind:'build-stage',source,target:'unknown',tag,createdAt}),/Invalid/);
 assert.throws(()=>markGeneratedWorkspace(path.join(root,'Data',tag+'-0000aabc'),{kind:'build-stage',source,target:'windows',tag,createdAt}),/Invalid/);
 const external=fs.mkdtempSync(path.join(root,'fixture-outside-'));
 const linkRoot=fs.mkdtempSync(path.join(root,'fixture-link-'));
 fs.symlinkSync(external,path.join(linkRoot,'BuildWork'),'junction');
 assert.throws(()=>markGeneratedWorkspace(path.join(linkRoot,'BuildWork',tag+'-1234abcd'),{kind:'build-stage',source,target:'windows',tag,createdAt}));
 assert.deepEqual(fs.readdirSync(external),[]);
 console.log('PASS generated stage markers, duplicate roots, invalid targets and linked parent protection');
}finally{fs.rmSync(root,{recursive:true,force:true});}
