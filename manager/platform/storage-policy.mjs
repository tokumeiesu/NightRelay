// Verified, bounded reclamation of Night Relay's own immutable builds.
// Nothing outside the named areas is walked, repurposed or removed.
import fs from 'node:fs';
import path from 'node:path';
import {createHash,randomUUID} from 'node:crypto';
import {spawnSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {zipRead,zipWrite} from '../core.mjs';
import {manifestAt} from './native-cache.mjs';
const HEX=/^[a-f0-9]{64}$/;
const VERSION=/^\d{1,7}\.\d{1,7}\.\d{1,7}(?:-[A-Za-z0-9-]{1,24})?$/;
const RELEASE=/^UE-(\d{1,7}\.\d{1,7}\.\d{1,7}(?:-[A-Za-z0-9-]{1,24})?)-(windows|linux|macos|ios|android)-([a-f0-9]{24})(?:-old-([a-f0-9]{8}))?$/;
const STAGE=/^([a-f0-9]{24})-[a-f0-9]{8}$/;
const TEMP=/^\.ue-[a-f0-9]{8}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{12}$/;
const OWN='nightrelay-generated-work.json';
const STATE='.storage-retention.json';
const MB=1024*1024, DAY=86400000;
const same=(a,b)=>process.platform==='win32'?a.toLowerCase()===b.toLowerCase():a===b;
const hash=b=>createHash('sha256').update(b).digest('hex');
const fail=s=>{throw Error(s);};
const tryl=p=>{try{return fs.lstatSync(p);}catch(e){if(e.code==='ENOENT')return null;throw e;}};
const sameID=(a,b)=>a&&b&&a.ino===b.ino&&a.dev===b.dev&&a.mode===b.mode;
const inside=(base,p)=>{const r=path.relative(base,p);return !!r&&!path.isAbsolute(r)&&r!=='..'&&!r.startsWith('..'+path.sep);};
function lst(p,type){const s=fs.lstatSync(p);if(s.isSymbolicLink()||!(type==='dir'?s.isDirectory():s.isFile()))
 fail('Protected or unsupported path: '+p);return s;}
function pathChain(p,type='dir'){
 const absolute=path.resolve(p),base=path.parse(absolute).root;
 let at=base;const seg=absolute.slice(base.length).split(path.sep).filter(Boolean);
 for(let i=0;i<seg.length;i++){at=path.join(at,seg[i]);lst(at,i===seg.length-1?type:'dir');}
 if(!same(fs.realpathSync.native(absolute),absolute))fail('Path does not resolve to itself: '+absolute);
 return absolute;
}
function plainJSON(f,limit=MB){
 const a=lst(f,'file');if(a.nlink!==1||a.size<2||a.size>limit)fail('Untrusted receipt '+f);
 const b=fs.readFileSync(f);if(b.length!==a.size)fail('Receipt changed '+f);
 return JSON.parse(b);
}
function managedOpen(base,p){if(!inside(base,p))fail('Outside managed root');return pathChain(p,'file');}
function byteDigest(p){const h=createHash('sha256');const fd=fs.openSync(p,'r');
 try{const a=Buffer.allocUnsafe(MB);for(let n;(n=fs.readSync(fd,a))>0;)h.update(a.subarray(0,n));return h.digest('hex');}
 finally{fs.closeSync(fd);}
}
function winAudit(roots,deep=false,{processes=false}={}){
 if(process.platform!=='win32')return;
 const exe=path.join(process.env.SystemRoot??'C:\\Windows','System32','WindowsPowerShell','v1.0','powershell.exe');
 const s=`$ErrorActionPreference='Stop'
try{
  $j=[Console]::In.ReadToEnd()|ConvertFrom-Json
  if($j.processes){
    $u=Get-Process -ErrorAction Stop | Where-Object { $_.ProcessName -match '^(NightRelay(?:-.*)?|UnrealEditor(?:-.*)?|UnrealBuildTool|AutomationTool|ShaderCompileWorker|RunUAT)$' }
    if($u){ exit 87 }
    $w=Get-CimInstance Win32_Process -Filter "Name = 'node.exe' OR Name = 'dotnet.exe'" -ErrorAction Stop |
      Where-Object { $_.CommandLine -match 'platform[\\\\/]build\\.mjs|UnrealBuildTool\\.dll|AutomationTool\\.dll' }
    if($w){ exit 87 }
  }
  $todo=New-Object 'System.Collections.Generic.Stack[string]'
  foreach($q in @($j.roots)){ if($q){$todo.Push([string]$q)} }
  $n=0
  while($todo.Count){
    $q=$todo.Pop(); $n++
    if($n -gt 60000){exit 88}
    $a=[IO.File]::GetAttributes($q)
    if($a -band [IO.FileAttributes]::ReparsePoint){exit 88}
    if($j.deep -and ($a -band [IO.FileAttributes]::Directory)){
      foreach($k in [IO.Directory]::EnumerateFileSystemEntries($q)){$todo.Push($k)}
    }
  }
}catch{ exit 88 }
exit 0`;
 const r=spawnSync(exe,['-NoLogo','-NoProfile','-NonInteractive','-EncodedCommand',Buffer.from(s,'utf16le').toString('base64')],
  {input:JSON.stringify({roots,deep,processes}),encoding:'utf8',windowsHide:true,timeout:45000,maxBuffer:64*1024});
 if(r.error||r.status!==0)fail(r.status===87?'A Night Relay / Unreal process is active':'Windows reparse-point/process safety check not confirmed');
}
function busyDefault(root){
 for(const name of ['.build-lock','.nightrelay-build-lock','.nightrelay-build-active','.nr-build-lock'])
  if(tryl(path.join(root,name)))return true;
 if(process.platform==='win32'){winAudit([],false,{processes:true});return false;}
 if(process.platform==='linux'){
  for(const p of fs.readdirSync('/proc').filter(n=>/^\d+$/.test(n)).slice(0,30000)){
   try{
    const name=fs.readFileSync('/proc/'+p+'/comm','utf8').trim();
    if(/^(NightRelay|UnrealEditor|UnrealBuildTool|ShaderCompile|AutomationTool)/i.test(name))return true;
    if(/^(node|dotnet|bash|sh)$/.test(name)){
     const a=fs.readFileSync('/proc/'+p+'/cmdline').toString().split('\0');
     if(a.some(v=>/(?:^|[\\/])manager[\\/]platform[\\/]build\.mjs$|(?:^|[\\/])(?:UnrealBuildTool|AutomationTool)\.dll$/.test(v))&&a.includes(root))return true;
    }
   }catch(e){if(e.code!=='ENOENT'&&e.code!=='ESRCH')return true;}
  }
  return false;
 }
 const q=spawnSync('/bin/ps',['-A','-o','comm='],{encoding:'utf8',timeout:4000,maxBuffer:MB});
 if(q.status!==0||q.error)return true;
 return q.stdout.split('\n').some(s=>/(NightRelay|UnrealEditor|UnrealBuildTool|ShaderCompileWorker|AutomationTool)(?:[- .]|$)/i.test(s));
}
const protectedName=n=>/^(?:SaveGames?|UserSaves?|SaveData|world|SDK|Handoffs|credentials?|secrets?|\.git)$/i.test(n)||
 /^(?:NightRelay-state.*\.json|.*\.(?:sav|pem|key|pfx|keystore|lic))$/i.test(n);
function walk(dir,{contents=false,protect=true,cap=45000}={}){
 const top=lst(dir,'dir'),entries=[],identity=createHash('sha256');let total=0;
 const go=(at,rel)=>{
  for(const e of fs.readdirSync(at,{withFileTypes:true})){
   if(entries.length>=cap)fail('Directory exceeds verification limit');
   if((protect&&protectedName(e.name))||(/[\x00-\x1f]/.test(e.name)))fail('Unknown or personal content protected: '+e.name);
   const n=rel?rel+'/'+e.name:e.name;
   const f=path.join(at,e.name),s=fs.lstatSync(f);
   if(s.isSymbolicLink()||s.dev!==top.dev||(!s.isDirectory()&&!s.isFile())||(s.isFile()&&s.nlink!==1))
    fail('Linked, mounted or non-regular content protected: '+f);
   if(protect&&/(^|\/)Saved\/[^/]+/i.test(n)&&!/(^|\/)Saved\/(?:Cooked|StagedBuilds|Logs|Crashes|Metadata|Temp|Automation)(?:\/|$)/i.test(n))
    fail('Potential user settings protected: '+n);
   identity.update(JSON.stringify([n,s.dev,s.ino,s.mode,s.size,s.mtimeMs]));
   entries.push({p:f,n,s,dir:s.isDirectory()});
   if(s.isDirectory()){go(f,n);}
   else {total+=s.size;if(!Number.isSafeInteger(total))fail('File size overflow');}
  }
 };
 go(dir,'');
 return {stamp:top,bytes:total,inventory:identity.digest('hex'),entries:contents?entries:[]};
}
function natural(a,b){
 const ax=a.split('-')[0].split('.').map(Number),bx=b.split('-')[0].split('.').map(Number);
 for(let i=0;i<3;i++)if(ax[i]!==bx[i])return ax[i]-bx[i];
 return a===b?0:a.includes('-')&&b.includes('-')?0:a.includes('-')?-1:1;
}
function verRoot(root,id){return path.join(root,'History','Versions',id);}
function installed(root,id,{content=false}={}){
 const v=verRoot(root,id),m=manifestAt(root,id);
 const list=walk(v,{contents:true,protect:false,cap:12000});
 const files=list.entries.filter(q=>!q.dir);
 if(files.length!==Object.keys(m.files).length+1||!m.files['game/NightRelay.uproject']||
    !m.files['manager/core.mjs']||!m.files['manager/ManagerUI.ps1'])fail('Unmanaged source files remain protected');
 let archive;
 if(content)archive=new Map([['package.json',Buffer.from(JSON.stringify({schema:1,kind:'full',base:null,version:m.version,files:m.files,id:m.id},null,2))]]);
 let size=0;
 for(const f of files){
  if(f.n==='package.json')continue;
  if(!m.files[f.n]||!sameID(f.s,lst(f.p,'file'))||f.s.size>512*MB)fail('Source inventory does not match disk');
  if(content){size+=f.s.size;if(size>512*MB)fail('Source ZIP out of bounds');
   const b=fs.readFileSync(f.p);if(hash(b)!==m.files[f.n])fail('Source changed: '+f.n);archive.set('payload/'+f.n,b);}
  else if(byteDigest(f.p)!==m.files[f.n])fail('Source changed: '+f.n);
 }
 return {m,list,archive};
}
function checkArchive(file,expected){
 const a=lst(file,'file');if(a.nlink!==1||a.size<22||a.size>512*MB)fail('Previous ZIP size');
 const b=fs.readFileSync(file),entries=zipRead(b),m=JSON.parse(entries.get('package.json')??'null');
 if(!m||m.schema!==1||m.kind!=='full'||m.base!==null||m.id!==expected.id||m.version!==expected.version||
    JSON.stringify(m.files)!==JSON.stringify(expected.files)||entries.size!==Object.keys(m.files).length+1)
  fail('Previous ZIP manifest mismatch');
 for(const [rel,sha] of Object.entries(expected.files))
  if(!entries.has('payload/'+rel)||hash(entries.get('payload/'+rel))!==sha)fail('Previous ZIP content mismatch');
 return hash(b);
}
function previousFromLegacyLog(root,current){
 const logs=path.join(root,'Logs');
 if(!tryl(logs))return null;pathChain(logs);
 const match=new Set();
 for(const n of fs.readdirSync(logs).filter(f=>/^\d{8}-\d{6}-[a-f0-9]{8}\.out\.log$/.test(f)).sort().slice(-500)){
  try{
   const out=path.join(logs,n), cmd=out.replace(/\.out\.log$/,'.command.log');
   if(lst(out,'file').size>8192||lst(cmd,'file').size>16384)continue;
   const row=plainJSON(out,8192);
   if(row.id!==current||!HEX.test(row.previous)||row.previous===current||row.alreadyApplied===true||
      !Number.isInteger(row.changed)||!Number.isInteger(row.removed))continue;
   const c=fs.readFileSync(cmd,'utf8');
   if(!/^Label: apply\r?$/m.test(c)||!/^Exit code: 0\r?$/m.test(c))continue;
   const args=/^Arguments: "([^"\r\n]+)" "apply" "([^"\r\n]+)" /m.exec(c);
   if(!args||!same(path.resolve(args[2]),root))continue;
   const expected=path.join(root,'History','Versions',row.previous,'manager','core.mjs');
   if(!same(path.resolve(args[1]),expected))continue;
   manifestAt(root,row.previous);
   match.add(row.previous);
  }catch{}
 }
 // Reinstalling the same active package from several different bases is
 // ambiguous. Never infer a previous point from mtime or version numbers.
 return match.size===1?[...match][0]:null;
}
function processSnapshot(root,previousId){
 root=pathChain(root);
 const a=plainJSON(path.join(root,'active.json'),4096);
 if(!HEX.test(a?.id))fail('Invalid active pointer');
 const id=previousId??a.previous??previousFromLegacyLog(root,a.id);
 if(id!=null&&(!HEX.test(id)||id===a.id||(a.previous!=null&&id!==a.previous)))fail('Previous version pointer mismatch');
 pathChain(path.join(root,'History','Versions'));
 const active=manifestAt(root,a.id),previous=id?manifestAt(root,id):null;
 return {root,active,previous,cut:previous&&natural(previous.version,active.version)<0?previous.version:active.version};
}
function receipt(cache){
 const m=RELEASE.exec(path.basename(cache));if(!m)return null;
 const r=plainJSON(path.join(cache,'nightrelay-build.json'),MB);
 if(r?.tag!==m[3]||r.target!==m[2]||!HEX.test(r.source)||!VERSION.test(r.engine)||
    typeof r.engineRoot!=='string'||!path.isAbsolute(r.engineRoot)||!HEX.test(r.engineFingerprint))return null;
 return {rec:r,version:m[1],backup:!!m[4]};
}
function artifactOK(file,target){
 const name=path.basename(file);
 if(target==='windows'&&name!=='NightRelay.exe'||(target==='linux'||target==='macos')&&name!=='NightRelay'||
    target==='android'&&!name.endsWith('.apk')||target==='ios'&&!name.endsWith('.ipa'))return false;
 const f=fs.openSync(file,'r');
 try{const b=Buffer.alloc(4);if(fs.readSync(f,b)!==4)return false;
  return target==='windows'?b.subarray(0,2).toString('ascii')==='MZ':
  target==='linux'?b.toString('hex')==='7f454c46':
  target==='android'||target==='ios'?b.toString('hex')==='504b0304':
  ['cffaedfe','feedfacf','cafebabe','cafebabf','bebafeca'].includes(b.toString('hex'));
 }finally{fs.closeSync(f);}
}
function verified(root,s,build){
 if(!build||!path.isAbsolute(build.cache??'')||!path.isAbsolute(build.output??''))fail('Verified build required before cleanup');
 const cache=pathChain(build.cache),out=pathChain(build.output,'file');
 if(!same(path.dirname(cache),path.join(root,'Releases'))||!inside(cache,out))fail('Verified release is outside manager storage');
 const r=receipt(cache);
 if(!r||r.backup||![s.active.id,s.previous?.id].includes(r.rec.source)||
    r.rec.source!==(build.source??r.rec.source)||!artifactOK(out,r.rec.target)||
    (r.rec.source===s.previous?.id&&!build.reusedVerified))fail('Build receipt does not match the active or freshly verified reused package');
 winAudit([root,cache,out]);
 return {cache,out,source:r.rec.source,target:r.rec.target};
}
function stale(f,now,age){return lst(f,'dir').mtimeMs<=now-age;}
function stageOwner(f,s,now){
 const n=path.basename(f),r=plainJSON(path.join(f,OWN),4096);
 const tag=STAGE.exec(n)?.[1];
 return r?.schema===1&&r.folder===n&&HEX.test(r.source)&&
  (['windows','linux','macos','android','ios']).includes(r.target)&&
  /^[a-f0-9]{24}$/.test(r.tag)&&Number.isSafeInteger(r.createdAt)&&r.createdAt<=now-DAY&&
  (tag?r.kind==='build-stage'&&r.tag===tag:TEMP.test(n)&&r.kind==='build-output-temp');
}
function legacyStage(root,f){
 // Legacy generated work was not stamped. Require the matching exact build
 // path in Night Relay's own failure logs and the known Unreal project.
 const unreal=path.join(f,'Project','NightRelay.uproject');
 const p=plainJSON(unreal,256*1024);
 if(!Array.isArray(p?.Modules)||!p.Modules.some(m=>m.Name==='NightRelay'))return false;
 const dir=pathChain(path.join(root,'Logs'));
 for(const e of fs.readdirSync(dir).filter(n=>/^(UE-.+\.log|[\w-]+\.(?:err|error)\.log)$/.test(n)).slice(-100)){
  try{const q=path.join(dir,e),a=lst(q,'file');if(a.size>8*MB)continue;
   let text=fs.readFileSync(q,'utf8');if(text.includes('retained build workspace: '+f+';'))return true;
  }catch{}
 }
 return false;
}
function generatedLayout(f,kind){
 const names=fs.readdirSync(f);
 if(kind==='stage'){
  if(!names.every(n=>/^(?:Project|MaterialProject(?:Deferred)?|TransitProject|nightrelay-generated-work\.json)$/.test(n)))
   fail('Unrecognized files in generated staging are protected');
  return;
 }
 if(!names.every(n=>/^(?:nightrelay-build\.json|nightrelay-generated-work\.json|Engine|NightRelay(?:\.exe|\.app)?|Windows(?:NoEditor)?|Linux(?:NoEditor|Arm64)?|Mac(?:NoEditor)?|IOS|Android(?:_[A-Z0-9_]+)?|Manifest_(?:UFS|NonUFS|Debug)Files_[A-Za-z0-9_-]+\.txt|[A-Za-z0-9_.-]+\.(?:apk|ipa))$/.test(n)))
  fail('Unrecognized files in packaged workspace are protected');
}
function candidate(root,p,category,why,owned=true,snap=null){
 const stamp=lst(p,'dir');
 if(category==='failed-staging')generatedLayout(p,'stage');
 if(category==='packaged-build'||category==='failed-package')generatedLayout(p,'release');
 const measured=snap??walk(p);
 return {relative:path.relative(root,p),category,reason:why,owned,bytes:measured.bytes,inventory:measured.inventory,stamp};
}
function collect(snapshot,{now,auto,build=null}){
 const {root,active,previous,cut}=snapshot, keep=[active.id,previous?.id], items=[], protectedRows=[];
 const protect=(p,why)=>protectedRows.push({relative:path.relative(root,p),reason:why});
 const releases=path.join(root,'Releases'), heldSources=new Set();
 for(const n of tryl(releases)?fs.readdirSync(pathChain(releases)):[]){
  const f=path.join(releases,n);
  try{
   if(TEMP.test(n)&&stale(f,now,DAY)&&stageOwner(f,snapshot,now)){items.push(candidate(root,f,'failed-package','abandoned signed-off manager work'));continue;}
   if(!RELEASE.test(n)){protect(f,'not a recognized build');continue;}
   lst(f,'dir');const m=receipt(f);
   if(!m){protect(f,'ownership or package receipt missing');continue;}
   const {rec,backup,version}=m;
   const old=natural(version,cut)<0&&!keep.includes(rec.source);
   const duplicate=backup&&build&&rec.source===build.source&&rec.target===build.target&&build.cache!==f&&stale(f,now,DAY);
   if((old||duplicate)&&build?.cache!==f){
    // Verify the build identity against an installed source before deleting
    // anything, keeping that source if a protected package cannot be removed.
    if(manifestAt(root,rec.source).version!==version)fail('release source version mismatch');
    const snap=walk(f,{contents:true});
    if(!snap.entries.some(q=>!q.dir&&artifactOK(q.p,rec.target)))fail('missing verified package artifact');
    items.push(candidate(root,f,'packaged-build',duplicate?'superseded duplicate packaged build':'older verified package',true,snap));
    continue;
   }
   heldSources.add(rec.source);protect(f,'current, previous, newer, or in active use');
  }catch(e){
   try{const m=receipt(f);if(m)heldSources.add(m.rec.source);}catch{}
   protect(f,String(e.message));
  }
 }
 const work=path.join(root,'BuildWork');
 for(const n of tryl(work)?fs.readdirSync(pathChain(work)):[]){
  const f=path.join(work,n);
  try{
   if(!STAGE.test(n)||!stale(f,now,DAY)){protect(f,'unrecognized or recently failed staging');continue;}
   let owned=false;try{owned=stageOwner(f,snapshot,now);}catch{}
   if(owned||(!auto&&legacyStage(root,f)))items.push(candidate(root,f,'failed-staging',owned?'stamped abandoned staging project':'legacy Night Relay failure log + project marker',owned));
   else protect(f,'no trusted manager ownership');
  }catch(e){protect(f,String(e.message));}
 }
 const generated=path.join(root,'Data','BuildCache','GeneratedAssets');
 try{
  if(tryl(generated)){
   pathChain(generated);
   const sorted=fs.readdirSync(generated).filter(n=>HEX.test(n)).map(n=>{
    const f=path.join(generated,n);try{return {n,f,age:lst(f,'dir').mtimeMs};}catch{return null;}
   }).filter(Boolean).sort((a,b)=>b.age-a.age);
   for(const {n,f,age} of sorted.slice(6)){
    if(age>now-DAY)continue;
    try{
     const rec=plainJSON(path.join(f,'receipt.json'),65536),assets=walk(f,{contents:true,cap:1000});
     const files=assets.entries.filter(q=>!q.dir&&q.n!=='receipt.json');
     if(rec.key!==n||!rec.files||typeof rec.files!=='object'||Array.isArray(rec.files)||
        !files.length||files.length!==Object.keys(rec.files).length||assets.entries.some(q=>q.dir&&q.n!=='assets')||
        files.some(q=>!/^assets\/[A-Za-z0-9_][A-Za-z0-9_.-]*\.(uasset|uexp|ubulk|uptnl)$/.test(q.n)||
         !HEX.test(rec.files[q.n.slice(7)])||byteDigest(q.p)!==rec.files[q.n.slice(7)]))fail('Generated asset cache changed');
     items.push(candidate(root,f,'generated-cache','older content-addressed generated assets; keep six recent sets',true,assets));
    }catch(e){protect(f,String(e.message));}
   }
  }
 }catch(e){protect(generated,String(e.message));}
 if(previous){
  for(const id of fs.readdirSync(path.join(root,'History','Versions')).filter(n=>HEX.test(n))){
   if(keep.includes(id))continue;
   const f=verRoot(root,id);
   try{
    const m=manifestAt(root,id);
    if(natural(m.version,cut)>=0){protect(f,'version is not strictly older than rollback window');continue;}
    // If a package still has this source, retain it for package validation
    // unless every receipt for it is in this same approved cleanup plan.
    if(heldSources.has(id)){
     protect(f,'source is still used by a protected package');continue;
    }
    const inv=installed(root,id);
    items.push(candidate(root,f,'source-version','verified source older than the one-version rollback window',true,inv.list));
   }catch(e){protect(f,String(e.message));}
  }
 }
 return {items,protected:protectedRows.slice(0,180)};
}
export function planStorageRetention(root,{previousId,verifiedBuild,now=Date.now(),auto=false,downloads}={}){
 const s=processSnapshot(root,previousId);
 const build=verifiedBuild?verified(s.root,s,verifiedBuild):null;
 const {items,protected:protectedRows}=collect(s,{now,auto,build});
 const files=items.map(({stamp,inventory,...q})=>q);
 return {state:'preview',planToken:token(s,items,build),activeVersion:s.active.version,previousVersion:s.previous?.version??null,
  candidateBytes:files.reduce((a,q)=>a+q.bytes,0),candidateFolders:files.length,candidates:files,protected:protectedRows,
  downloads:downloads??null,readyForRemoval:Boolean(s.previous&&build)};
}
function token(snapshot,items,build){
 const r=items.map(q=>[q.relative,q.category,q.bytes,q.inventory,q.stamp.dev,q.stamp.ino,q.stamp.mtimeMs])
  .sort((a,b)=>a[0].localeCompare(b[0]));
 return hash(JSON.stringify([snapshot.active.id,snapshot.previous?.id??null,build?.cache??null,r]));
}
function writeNew(f,b){
 const fd=fs.openSync(f,'wx');
 try{fs.writeFileSync(fd,b);fs.fsyncSync(fd);}finally{fs.closeSync(fd);}
}
function updateJSON(f,data){
 const tmp=f+'.'+randomUUID()+'.tmp';
 try{writeNew(tmp,Buffer.from(JSON.stringify(data)));fs.renameSync(tmp,f);}
 finally{if(tryl(tmp))fs.unlinkSync(tmp);}
}
function previousBackup(snapshot,downloads){
 const {root,previous}=snapshot;
 downloads=pathChain(downloads);
 if(same(downloads,root)||inside(root,downloads))fail('Downloads backup destination overlaps the game');
 winAudit([downloads,root]);
 const statePath=path.join(root,STATE);
 let state=null;
 if(tryl(statePath)){
  state=plainJSON(statePath,16384);
  if(state?.schema!==1||!HEX.test(state.owner)||
     !/^NightRelay-Automatic-Backups-[a-f0-9]{12}$/.test(state.folder)||
     typeof state.downloads!=='string'||!path.isAbsolute(state.downloads)||
     !Array.isArray(state.entries)||state.entries.length>8||state.entries.some(r=>!r||!HEX.test(r.id)||!HEX.test(r.sha256)||
      !/^NightRelay-Previous-[0-9.]+(?:-[A-Za-z0-9-]+)?-[a-f0-9]{12}\.zip$/.test(r.name)))fail('Storage ownership record requires review');
  if(!same(state.downloads,downloads))fail('Downloads moved; old backups are left untouched');
 }
 if(state&&!tryl(path.join(downloads,state.folder))){
  // Previously recorded Downloads backup folder no longer exists (e.g. removed manually).
  // Re-initialize a fresh policy-owned folder instead of failing permanently with ENOENT.
  state=null;
 }
 if(!state){
  const owner=hash(randomUUID()+root);
  const folder='NightRelay-Automatic-Backups-'+owner.slice(0,12);
  state={schema:1,owner,folder,downloads,entries:[]};
  const f=path.join(downloads,folder);fs.mkdirSync(f); // no pre-existing folders are adopted
  writeNew(path.join(f,'.nightrelay-owner.json'),Buffer.from(JSON.stringify({schema:1,owner})));
  updateJSON(statePath,state);
 }
 const dest=pathChain(path.join(downloads,state.folder));
 if(plainJSON(path.join(dest,'.nightrelay-owner.json'),512)?.owner!==state.owner)
  fail('Downloads folder ownership changed; no files removed');
 winAudit([dest,path.join(dest,'.nightrelay-owner.json')]);
 const priorFiles=installed(root,previous.id,{content:true});
 const name='NightRelay-Previous-'+previous.version+'-'+previous.id.slice(0,12)+'.zip';
 const backup=path.join(dest,name);
 const priorOwner=state.entries.find(r=>r.name===name&&r.id===previous.id);
 if(tryl(backup)&&!priorOwner)fail('A manually placed file already occupies the verified backup filename');
 let digest;
 if(priorOwner&&tryl(backup)){
  digest=checkArchive(backup,priorFiles.m);
  if(digest!==priorOwner.sha256)fail('Existing backup was changed; no files removed');
 }else{
  const temp=path.join(dest,'.nightrelay-'+randomUUID()+'.tmp');
  try{
   writeNew(temp,zipWrite(priorFiles.archive));
   digest=checkArchive(temp,priorFiles.m);
   fs.copyFileSync(temp,backup,fs.constants.COPYFILE_EXCL); // existing user files never overwritten
   if(checkArchive(backup,priorFiles.m)!==digest)fail('Copied Downloads ZIP checksum mismatch');
  }finally{if(tryl(temp))fs.unlinkSync(temp);}
 }
 const latest={id:previous.id,name,sha256:digest};
 // Save proof of ownership before any rotation, even if a later operation
 // cannot continue. Only byte-identical policy-owned older ZIPs are removed.
 state.entries=[latest,...state.entries.filter(r=>r.name!==name)];
 updateJSON(statePath,state);
 const leftover=[latest], warnings=[];
 for(const old of state.entries.slice(1)){
  const f=path.join(dest,old.name);if(!tryl(f))continue;
  try{
   pathChain(f,'file');winAudit([dest,f]);
   const a=lst(f,'file');
   if(a.nlink!==1||a.size<22||a.size>512*MB||byteDigest(f)!==old.sha256)
    fail('older ZIP changed or is not policy owned');
   fs.unlinkSync(f);
  }catch(e){leftover.push(old);warnings.push({relative:old.name,reason:String(e.message)});}
 }
 if(leftover.length!==state.entries.length)updateJSON(statePath,{...state,entries:leftover});
 return {path:backup,sha256:digest,warnings};
}
function removeOne(root,q){
 const p=path.join(root,q.relative);
 if(!inside(root,p)||!sameID(q.stamp,lst(p,'dir')))fail('Candidate changed since preview');
 // Audit the real folder and every nested item, including Windows reparse
 // points not recognized as Node reparse links. Do not follow arbitrary mounts.
 pathChain(p);if(walk(p,{protect:q.category!=='source-version'}).inventory!==q.inventory)fail('Managed inventory changed since review');winAudit([p],true);
 const staging=path.join(root,'.storage-remove-'+randomUUID());
 fs.renameSync(p,staging);
 try{
  if(!sameID(q.stamp,lst(staging,'dir')))fail('Candidate replaced during filesystem move');
  walk(staging,{protect:q.category!=='source-version'});winAudit([staging],true);
  fs.rmSync(staging,{recursive:true,force:false,maxRetries:1});
 }catch(e){
  if(tryl(staging)&&!tryl(p))try{fs.renameSync(staging,p);}catch{}
  throw e;
 }
}
export function applyStorageRetention(root,{downloads,previousId,verifiedBuild,busy=busyDefault,
 now=Date.now(),auto=false,planToken}={}){
 const s=processSnapshot(root,previousId);
 if(!s.previous)fail('No independently identified previous version; deletion stopped');
 if(!downloads||!path.isAbsolute(downloads))fail('An approved Downloads folder is required');
 if(!auto&&!(typeof planToken==='string'&&HEX.test(planToken)))fail('Review the current cleanup preview before applying');
 const lock=path.join(s.root,'.manager-lock');
 try{fs.mkdirSync(lock);}catch{fail('Manager is performing a build or update; nothing removed');}
 try{
  if(busy(s.root)!==false)fail('A running build or game was not ruled out; nothing removed');
  const locked=processSnapshot(s.root,previousId);
  if(locked.active.id!==s.active.id||locked.previous?.id!==s.previous.id)fail('Active version changed; nothing removed');
  const build=verified(s.root,locked,verifiedBuild);
  // Verify every file of the current installed version before pruning
  // older sources; a valid pointer alone cannot authorize cleanup.
  installed(s.root,s.active.id);
  const {items,protected:held}=collect(locked,{now,auto,build});
  if(!auto&&token(locked,items,build)!==planToken)fail('Preview changed; nothing removed');
  const backup=previousBackup(locked,downloads);
  const result={state:'applied',activeVersion:s.active.version,previousVersion:s.previous.version,
   backup:backup.path,backupSha256:backup.sha256,removedBytes:0,removedFolders:0,errors:backup.warnings,protected:held};
  // A failed package must not lose its old manifest used for provenance
  // before the operator can reclaim it safely.
  let failedBuild=false;
  for(const q of items){
   if(q.category==='source-version'&&failedBuild)continue;
   if(busy(s.root)!==false){result.errors.push({reason:'A build or game started during cleanup'});break;}
   try{removeOne(s.root,q);result.removedBytes+=q.bytes;result.removedFolders++;}
   catch(e){if(q.category==='packaged-build')failedBuild=true;result.errors.push({relative:q.relative,reason:String(e.message)});}
  }
  return result;
 }finally{fs.rmdirSync(lock);}
}
if(process.argv[1]&&same(path.resolve(process.argv[1]),fileURLToPath(import.meta.url))){
 try{
  const [command,root,downloads,cache,output,...flags]=process.argv.slice(2),at=flags.indexOf('--plan');
  const build=cache&&output?{cache,output,reusedVerified:flags.includes('--reused-verified')}:undefined;
  if(command==='preview')console.log(JSON.stringify(planStorageRetention(root,{downloads,verifiedBuild:build})));
  else if(command==='apply')console.log(JSON.stringify(applyStorageRetention(root,{downloads,verifiedBuild:build,
    auto:flags.includes('--auto'),planToken:at>=0?flags[at+1]:undefined})));
  else fail('Storage command must be preview or apply');
 }catch(e){console.error(String(e?.message??e));process.exitCode=1;}
}
