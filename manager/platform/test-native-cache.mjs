import fs from 'node:fs';
import assert from 'node:assert/strict';
import os from 'node:os';
import path from 'node:path';
import {spawnSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {buildIdentity,engineInfo} from './engine-registry.mjs';
import {artifact} from './build.mjs';
import {findReusableRelease,manifestAt,nativeTag} from './native-cache.mjs';
import {makePackage,cli} from '../core.mjs';

if(process.platform!=='linux'){
 console.log('SKIP executable UAT invocation fixture requires Linux; not a real engine test');
 process.exit(0);
}
const dir=fs.mkdtempSync(path.join(os.tmpdir(),'nr-native-'));
const root=path.join(dir,'root'),engineRoot=path.join(dir,'UE'),calls=path.join(dir,'calls');
const game=path.join(dir,'source'),main=fileURLToPath(new URL('./build.mjs',import.meta.url));
const suffix=':simple-character:local:cpu:nomass:walk',target='linux';
function write(p,bytes){fs.mkdirSync(path.dirname(p),{recursive:true});fs.writeFileSync(p,bytes)}
try{
 write(path.join(engineRoot,'Engine/Build/Build.version'),JSON.stringify({MajorVersion:5,MinorVersion:9,PatchVersion:0,Changelist:77}));
 write(path.join(engineRoot,'Engine/Build/BatchFiles/RunUAT.sh'),'#!/bin/bash\nprintf "%s\\n" "$1" >> "$NR_FIXTURE_UAT"\nexit 17\n');
 const e=engineInfo(engineRoot),env={...process.env,NR_FIXTURE_UAT:calls,NIGHTRELAY_CHAOS:'0',
 NIGHTRELAY_MASS:'0',NIGHTRELAY_RDG:'0',NIGHTRELAY_GOOGLE_VISUAL:'0'};
 write(path.join(game,'game/NightRelay.uproject'),JSON.stringify({Plugins:[]}));
 for(const n of ['game/project.godot','game/Main.tscn','manager/core.mjs','manager/ManagerUI.ps1'])write(path.join(game,n),'fixture');

 write(path.join(game,'game/Source/NightRelay/Body.cpp'),'// original\n');
 write(path.join(game,'game/tools/surface-fit.py'),'# old worker\n');
 const p0=path.join(dir,'a.zip'),p1=path.join(dir,'b.zip'),p2=path.join(dir,'c.zip');
 const a=makePackage(game,'0.3.69',p0);
 cli(['apply',root,p0]);
 const old=manifestAt(root,a.id);
 const tag=buildIdentity(a.id+suffix,e,target);
 const key=nativeTag(old,suffix,e,target);
 const release=path.join(root,'Releases','UE-'+a.version+'-'+target+'-'+tag);
 const executable=path.join(release,'Linux','NightRelay');
 write(executable,Buffer.from('7f454c4601020304','hex'));
 const resultFile=path.join(release,'nightrelay-build.json');
 const receipt={tag,source:a.id,nativeInput:key,engine:e.version,engineRoot:e.root,
   engineFingerprint:e.fingerprint,target,transitAssets:{mode:'generated'},materialMode:'verified-cache'};
 write(resultFile,JSON.stringify(receipt));
 const run=(verb='launch',extra={})=>spawnSync(process.execPath,[main,verb,root,target,engineRoot],{env:{...env,...extra},encoding:'utf8',timeout:9000});
 const before=run();assert.equal(before.status,0,before.stderr);assert.equal(JSON.parse(before.stdout).reuseReason,'source');
 assert(!fs.existsSync(calls));
 const repeatedBuild=run('build');assert.equal(repeatedBuild.status,0,repeatedBuild.stderr);
 assert.equal(JSON.parse(repeatedBuild.stdout).packageSource,a.id);
 assert.equal(JSON.parse(repeatedBuild.stdout).reuseReason,'source');
 assert(!fs.existsSync(calls));assert.equal(fs.readdirSync(path.join(root,'Releases')).length,1);
 const force=run('build',{NIGHTRELAY_FORCE_REBUILD:'1'});assert.notEqual(force.status,0);assert(fs.readFileSync(calls,'utf8').includes('Turnkey'));
 fs.unlinkSync(calls);
 write(path.join(game,'game/tools/surface-fit.py'),'# optimized worker (binary inputs unchanged)\n');
 write(path.join(game,'README.md'),'New instructions\n');
 const b=makePackage(game,'0.3.70',p1,p0);cli(['apply',root,p1]);
 const m=manifestAt(root,b.id);
 assert.equal(nativeTag(m,suffix,e,target),key);
 const good=run();
 assert.equal(good.status,0,good.stderr);
 const launched=JSON.parse(good.stdout);
 assert.equal(launched.version,'0.3.70');assert.equal(launched.packageSource,a.id);
 assert.equal(launched.output,executable);assert.equal(launched.reuseReason,'identical-native-inputs');
 assert(!fs.existsSync(calls));
 assert.equal(nativeTag(m,':different-feature-flags',e,target)===key,false);
 assert.equal(nativeTag(m,suffix,{...e,fingerprint:'changed'},target)===key,false);
 const request={root,cache:path.join(root,'Releases','no'),tag:'different',active:{id:b.id},engine:e,target,suffix,digest:key,artifact};
 write(resultFile,JSON.stringify({...receipt,transitAssets:{mode:'runtime-fallback'}}));
 assert.equal(findReusableRelease(request),null);
 write(resultFile,JSON.stringify({...receipt,engineFingerprint:'other'}));
 assert.equal(findReusableRelease(request),null);
 write(resultFile,JSON.stringify(receipt));
 write(executable,Buffer.from('01020304','hex'));assert.equal(findReusableRelease(request),null);
 write(executable,Buffer.from('7f454c4601020304','hex'));
 console.log('PASS same-source repeat build and worker-only launch: zero Turnkey/UBT/Cook or duplicate release; forced build retries');
 const exactRebuild=run('build');assert.notEqual(exactRebuild.status,0);assert(fs.readFileSync(calls,'utf8').includes('Turnkey'));
 fs.unlinkSync(calls);
 write(path.join(game,'game/Source/NightRelay/Body.cpp'),'// different native source\n');
 const c=makePackage(game,'0.3.71',p2,p1);cli(['apply',root,p2]);assert.notEqual(nativeTag(manifestAt(root,c.id),suffix,e,target),key);
 const cold=run();assert.notEqual(cold.status,0);assert(fs.readFileSync(calls,'utf8').includes('Turnkey'));
 assert.match(cold.stderr,/Unreal AutomationTool failed/);
 const log=fs.readdirSync(path.join(root,'Logs')).filter(p=>/^UE-linux/.test(p)).sort().at(-1);
 const entries=fs.readFileSync(path.join(root,'Logs',log),'utf8');
 assert.match(entries,/"phase":"elapsed","step":"stage-project","ms":\d+,"completed":true/);
 assert.match(entries,/"phase":"elapsed","step":"turnkey","ms":\d+,"completed":false/);
 console.log('PASS source change and explicit different-source build reenter native build; engine/feature/asset corruption invalidates reuse and elapsed output is recorded');
}finally{fs.rmSync(dir,{recursive:true,force:true})}

