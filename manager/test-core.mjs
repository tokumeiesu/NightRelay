import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import {cli,makePackage,zipRead,zipWrite} from './core.mjs';
const tmp=fs.mkdtempSync(path.join(os.tmpdir(),'nr-manager-'));
const root=path.join(tmp,'installed'),src=path.join(tmp,'src');
const put=(n,s)=>{let p=path.join(src,n);fs.mkdirSync(path.dirname(p),{recursive:true});fs.writeFileSync(p,s)};
const call=(cmd,...args)=>cli([cmd,root,...args]);
try{
 for(const n of ['game/project.godot','game/Main.tscn','manager/core.mjs','manager/ManagerUI.ps1'])put(n,'source '+n);
 put('manager/__pycache__/fixture.cpython-313.pyc','generated');put('manager/old.pyc','generated');put('game/obsolete.gd','remove me');put('game/world/private.json','not managed');
 let full=path.join(tmp,'full.zip'),m1=makePackage(src,'0.2.1',full);assert.equal(m1.files['game/world/private.json'],undefined);assert(!Object.keys(m1.files).some(n=>/\.py[co]$|__pycache__/.test(n)));assert(![...zipRead(fs.readFileSync(full)).keys()].some(n=>n.endsWith('/')||/\.py[co]$|__pycache__/.test(n))); 
 assert.equal(call('inspect',full).changed,5);assert.equal(call('apply',full).id,m1.id);assert.equal(call('status').version,'0.2.1');console.log('PASS full install / exact inventory');
 const data=path.join(root,'Data','World','region.json');fs.mkdirSync(path.dirname(data),{recursive:true});fs.writeFileSync(data,'local only');
 let memo=path.join(tmp,'memo.txt');fs.writeFileSync(memo,'引き継ぎ');let hand=call('handoff',memo),z=zipRead(fs.readFileSync(hand));assert(z.get('HANDOFF.md').toString().includes('引き継ぎ'));assert(![...z.keys()].some(k=>/private|region|SDK/.test(k)));assert.equal(call('inspect',hand).id,m1.id);console.log('PASS handoff memo / exclusion / full verification');
 put('game/Main.tscn','new scene');put('manager/ManagerUI.ps1','new UI');fs.unlinkSync(path.join(src,'game/obsolete.gd'));let delta=path.join(tmp,'delta.zip'),m2=makePackage(src,'0.2.2',delta,hand);let review=call('inspect',delta);assert.equal(review.changed,2);assert.equal(review.removed,1);assert.throws(()=>call('apply',delta,'bad'),/changed after review/);assert.equal(call('status').id,m1.id);assert.equal(call('apply',delta,review.zipHash).id,m2.id);let s=call('status');assert(!fs.existsSync(path.join(s.dir,'game/obsolete.gd')));assert.equal(fs.readFileSync(path.join(s.dir,'manager/ManagerUI.ps1'),'utf8'),'new UI');assert.equal(fs.readFileSync(data,'utf8'),'local only');assert.equal(call('inspect',delta).alreadyApplied,true);assert.equal(call('apply',delta).alreadyApplied,true);assert.equal(call('status').id,m2.id);console.log('PASS delta / manager update / deletion / duplicate no-op / unchanged data');
 assert.throws(()=>cli(['inspect',path.join(tmp,'other-install'),delta]),/Exact-base mismatch/);let bad=zipRead(fs.readFileSync(delta));bad.set('payload/game/Main.tscn',Buffer.from('tampered'));let badPath=path.join(tmp,'bad.zip');fs.writeFileSync(badPath,zipWrite(bad));assert.throws(()=>call('apply',badPath),/Payload SHA mismatch/);assert.equal(call('status').id,m2.id);
 assert.throws(()=>zipWrite(new Map([['../bad',Buffer.from('x')]])),/Unsafe path/);assert.throws(()=>zipWrite(new Map([['payload/',Buffer.alloc(0)]])),/Unsafe path/);assert.throws(()=>zipRead(zipWrite(new Map([['A',Buffer.from('1')],['a',Buffer.from('2')]]))),/Duplicate ZIP/);
 let malformed=Buffer.from(fs.readFileSync(full));malformed[40]^=1;assert.throws(()=>zipRead(malformed));console.log('PASS tamper / traversal / duplicate / malformed rejection');
 assert.equal(call('history').length,2);assert.equal(call('restore',m1.id).id,m1.id);assert.equal(call('status').id,m1.id);assert.equal(call('apply',delta).id,m2.id);assert.equal(call('status').id,m2.id);console.log('PASS rollback / reapply');
 fs.writeFileSync(path.join(call('status').dir,'game/Main.tscn'),'modified');assert.throws(()=>call('status'),/Installed source SHA mismatch/);assert.equal(call('restore',m1.id).id,m1.id);console.log('PASS source tamper detection / recovery');
}finally{fs.rmSync(tmp,{recursive:true,force:true})}
