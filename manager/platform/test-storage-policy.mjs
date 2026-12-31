import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import os from 'node:os';
import {makePackage,cli,zipRead} from '../core.mjs';
import {planStorageRetention,applyStorageRetention} from './storage-policy.mjs';
const tmp=fs.mkdtempSync(path.join(os.tmpdir(),'nr-storage-fixture-'));
const root=path.join(tmp,'NightRelay'),downloads=path.join(tmp,'Downloads'),source=path.join(tmp,'source');
const day=86400000,now=Date.now(),write=(p,b)=>{fs.mkdirSync(path.dirname(p),{recursive:true});fs.writeFileSync(p,b);};
const json=(p,v)=>write(p,JSON.stringify(v));
const aged=p=>fs.utimesSync(p,new Date(now-3*day),new Date(now-3*day));
const fixture=(version,base)=>{
 write(path.join(source,'game','Main.tscn'),version);
 for(const k of ['project.godot','NightRelay.uproject'])write(path.join(source,'game',k),'{}');
 for(const k of ['core.mjs','ManagerUI.ps1'])write(path.join(source,'manager',k),version);
 const archive=path.join(tmp,version+'.zip'),m=makePackage(source,version,archive,base?.archive);
 cli(['apply',root,archive]);return {...m,archive};
};
const release=(m,tag,opts={})=>{
 const version=m.version,cache=path.join(root,'Releases',`UE-${version}-windows-${tag}`+(opts.duplicate?'-old-ffff1111':''));
 const output=path.join(cache,'Windows','NightRelay.exe');
 json(path.join(cache,'nightrelay-build.json'),{source:m.id,engine:'5.8.0',engineRoot:path.join(tmp,'SDK','Unreal'),engineFingerprint:'7'.repeat(64),tag,target:'windows'});
 write(output,Buffer.from('MZ12345'));
 if(opts.save)write(path.join(cache,'Windows','NightRelay','Saved','SaveGames','user.sav'),'never delete');
 aged(cache);
 return {cache,output,source:m.id};
};
const marked=(n,m)=>{
 const f=path.join(root,'BuildWork',n),tag=n.slice(0,24);
 json(path.join(f,'nightrelay-generated-work.json'),{schema:1,kind:'build-stage',source:m.id,target:'windows',tag,folder:n,createdAt:now-3*day});
 json(path.join(f,'Project','NightRelay.uproject'),{Modules:[{Name:'NightRelay'}]});
 write(path.join(f,'Project','Intermediate','readme.tmp'),'temporary risk free');
 aged(f);return f;
};
try{
 const v0=fixture('0.3.88'),v1=fixture('0.3.89',v0),v2=fixture('0.3.90',v1),v3=fixture('0.3.91',v2);
 const active=path.join(root,'active.json');
 assert.equal(JSON.parse(fs.readFileSync(active)).previous,v2.id);
 const current=release(v3,'4'.repeat(24)),previous=release(v2,'3'.repeat(24)),old=release(v1,'2'.repeat(24)),protectedSave=release(v0,'1'.repeat(24),{save:true});
 const stage=marked('a'.repeat(24)+'-beef0193',v0);
 const oldUnmarked=path.join(root,'BuildWork','b'.repeat(24)+'-beef0194');
 json(path.join(oldUnmarked,'Project','NightRelay.uproject'),{Modules:[{Name:'NightRelay'}]});aged(oldUnmarked);
 const unexpected=marked('e'.repeat(24)+'-beef0199',v2);
 write(path.join(unexpected,'user-notes.txt'),'not part of a known input');
 aged(unexpected);
 const linked=marked('c'.repeat(24)+'-beef0195',v2);
 write(path.join(tmp,'outside','important.txt'),'external');
 fs.symlinkSync(path.join(tmp,'outside'),path.join(linked,'Project','linked'),'junction');
 const legacy=path.join(root,'BuildWork','d'.repeat(24)+'-beef0196');
 json(path.join(legacy,'Project','NightRelay.uproject'),{Modules:[{Name:'NightRelay'}]});aged(legacy);
 write(path.join(root,'Logs','UE-windows-070912.log'),'UE error; retained build workspace: '+legacy+'; log: details');
 // .91's previous core did not persist previous; its trusted paired tool
 // logs did record exact lineage and old command source. Simulate the old pointer.
 json(active,{id:v3.id});
 const logId='20261217-173515-bbbcc422';
 json(path.join(root,'Logs',logId+'.out.log'),{id:v3.id,version:v3.version,changed:1,removed:0,previous:v2.id});
 write(path.join(root,'Logs',logId+'.command.log'),[
  'Label: apply','Arguments: "'+path.join(root,'History','Versions',v2.id,'manager','core.mjs')+'" "apply" "'+root+'" "'+v3.archive+'"','Exit code: 0'
 ].join('\n'));
 write(path.join(root,'Data','World','save.raw'),'do not touch');
 write(path.join(root,'SDK','license.lic'),'do not touch');
 write(path.join(downloads,'NightRelay-manual-unrelated.zip'),'manual sample');
 const before=planStorageRetention(root,{downloads,verifiedBuild:current,now});
 assert.equal(before.previousVersion,v2.version);
 assert.equal(before.readyForRemoval,true);
 const names=before.candidates.map(q=>q.relative);
 assert(names.includes(path.relative(root,old.cache)));
 assert(names.includes(path.relative(root,stage)));
 assert(names.includes(path.relative(root,legacy)));
 assert(!names.includes(path.relative(root,oldUnmarked)));
 assert(!names.includes(path.relative(root,protectedSave.cache)));
 assert(!names.includes(path.relative(root,linked)));
 assert(!names.includes(path.relative(root,unexpected)));
 assert.equal(before.candidateFolders,4);  // old release, old source, and two known stages
 assert(!names.includes(path.join('History','Versions',v0.id))); // still used by saved build

 const args={downloads,verifiedBuild:current,now,busy:()=>false,planToken:before.planToken};
 assert.throws(()=>applyStorageRetention(root,{...args,busy:()=>true}),/running build or game/);
 fs.mkdirSync(path.join(root,'.manager-lock'));
 assert.throws(()=>applyStorageRetention(root,args),/Manager is performing/);
 fs.rmdirSync(path.join(root,'.manager-lock'));
 // A byte change and new timestamp within the candidate is not hidden by the top dir mtime.
 write(path.join(stage,'Project','Intermediate','readme.tmp'),'modified input file');
 assert.throws(()=>applyStorageRetention(root,args),/Preview changed/);
 const ready=planStorageRetention(root,{downloads,verifiedBuild:current,now});
 assert.notEqual(before.planToken,ready.planToken);
 const result=applyStorageRetention(root,{...args,planToken:ready.planToken});
 assert.equal(result.removedFolders,4);
 assert(result.removedBytes>0);
 assert(path.dirname(result.backup).startsWith(downloads));
 assert.equal(JSON.parse(zipRead(fs.readFileSync(result.backup)).get('package.json')).id,v2.id);
 const restored=path.join(tmp,'previous-standalone-restore');
 assert.equal(cli(['apply',restored,result.backup]).id,v2.id); // truly standalone, no base required
 for(const f of [linked,protectedSave.cache,oldUnmarked,previous.cache,current.output,
  path.join(root,'Data','World','save.raw'),path.join(root,'SDK','license.lic'),path.join(downloads,'NightRelay-manual-unrelated.zip'),path.join(tmp,'outside','important.txt')])assert(fs.existsSync(f),f);
 for(const f of [old.cache,stage,legacy])assert(!fs.existsSync(f),f);
 // The following real managed version saves the next rollback ZIP and rotates
 // only its own previous ZIP; a manually created ZIP in the same folder stays.
 const manual=path.join(path.dirname(result.backup),'user-custom-copy.zip');write(manual,'must not touch');
 const v4=fixture('0.3.92',v3),nowBuild=release(v4,'5'.repeat(24));
 const next=applyStorageRetention(root,{downloads,verifiedBuild:nowBuild,now,auto:true,busy:()=>false});
 assert(fs.existsSync(next.backup));assert(!fs.existsSync(result.backup));assert(fs.existsSync(manual));
 assert.equal(next.previousVersion,v3.version);
 assert.equal(JSON.parse(fs.readFileSync(active)).previous,v3.id);
 console.log('PASS previous-only standalone Downloads ZIP, legacy apply recovery, modified preview/in-use stops, save/world/SDK/symlink/manual protection, old known package and work cleanup, automatic rotation');
}finally{fs.rmSync(tmp,{recursive:true,force:true});}
