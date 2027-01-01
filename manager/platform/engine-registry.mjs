// Discover installed engines independently of the tested project compatibility policy.
import fs from 'node:fs';
import path from 'node:path';
import {createHash,randomUUID} from 'node:crypto';
import {engineProfile,chooseAutomatic} from './engine-profile.mjs';
import {cesiumPlugin,earthSettings} from './earth.mjs';
const sha=b=>createHash('sha256').update(b).digest('hex');
const text=p=>fs.readFileSync(p,'utf8').replace(/^\uFEFF/,'');
const regular=p=>{try{return fs.statSync(p).isFile()}catch{return false}};
const integer=n=>Number.isSafeInteger(n)&&n>=0;
export function compatibility(b){
 // A newly released major version is discoverable, not automatically considered compatible.
 const profile=engineProfile(b.MajorVersion,b.MinorVersion);
 return {supported:profile.supported,profile,reason:profile.supported?'Configured build candidate; actual compiler/SDK/plugin checks still required.':'Engine version not yet enabled for this source. Update Night Relay compatibility before building.'};
}
export function inspectEngine(dir,host=process.platform){
 const root=fs.realpathSync(path.resolve(dir));
 const manifest=path.join(root,'Engine','Build','Build.version');
 const raw=fs.readFileSync(manifest), b=JSON.parse(raw.toString('utf8').replace(/^\uFEFF/,''));
 for(const k of ['MajorVersion','MinorVersion','PatchVersion'])if(!integer(b[k]))throw Error('Invalid engine version field: '+k);
 const uat=path.join(root,'Engine','Build','BatchFiles',host==='win32'?'RunUAT.bat':'RunUAT.sh');
 if(!regular(uat))throw Error('RunUAT missing: '+uat);
 const version=[b.MajorVersion,b.MinorVersion,b.PatchVersion].join('.');
 const components=['Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll','Engine/Binaries/Win64/UnrealEditor.modules','Engine/Binaries/Linux/UnrealEditor.modules','Engine/Binaries/Mac/UnrealEditor.modules'];
 const componentHashes=components.filter(n=>regular(path.join(root,n))).map(n=>[n,sha(fs.readFileSync(path.join(root,n)))]);
 const fingerprint=sha(JSON.stringify([sha(raw),sha(fs.readFileSync(uat)),componentHashes]));
 return {root,uat,version,association:`${b.MajorVersion}.${b.MinorVersion}`,major:b.MajorVersion,minor:b.MinorVersion,patch:b.PatchVersion,changelist:b.Changelist??0,fingerprint,...compatibility(b)};
}
// Launcher installations can omit editor/development components. Check these
// before downloading gigabytes of plugins. The actual UBT/Turnkey run remains authoritative.
export function windowsBuildReadiness(e){
 const required=['Engine/Binaries/Win64/UnrealEditor-Cmd.exe','Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll'];
 const missing=required.filter(n=>!regular(path.join(e.root,n)));
 return {ready:missing.length===0,missing,note:missing.length?'Missing UE editor/build components. In Epic Games Launcher, open this engine\'s Options/Verify and install the Windows development components.':'Required editor/build entry points present; actual SDK and compile checks pending.'};
}
export function engineInfo(dir,host=process.platform){const e=inspectEngine(dir,host);if(!e.supported)throw Error(`UE ${e.version}: ${e.reason}`);return e;}
function scanFolder(p){if(!p)return [];try{return fs.readdirSync(p,{withFileTypes:true}).filter(e=>e.isDirectory()||e.isSymbolicLink()).map(e=>path.join(p,e.name));}catch{return [];}}
function readPin(root){try{return text(path.join(root,'Data','UE-root.txt')).trim()}catch(e){if(e.code!=='ENOENT')throw e;return '';}}
export function discoverEngines(rootArg,{host=process.platform,env=process.env,extraRoots=[]}={}){
 const root=path.resolve(rootArg),pin=readPin(root),explicit=String(env.NIGHTRELAY_UE_ROOT??'').trim(),sources=[];
 const add=(p,source)=>{if(typeof p==='string'&&p.trim())sources.push({p:p.trim(),source});};
 add(explicit,'environment');add(pin,'saved');for(const p of extraRoots)add(p,'registry/manual');
 for(const p of scanFolder(path.join(root,'SDK','UE')))add(p,'SDK/UE');
 for(const p of scanFolder(path.join(root,'SDK')).filter(p=>/^UE[_-]?\d/i.test(path.basename(p))))add(p,'SDK legacy');
 if(host==='win32'){
  for(const p of scanFolder(env.ProgramFiles&&path.join(env.ProgramFiles,'Epic Games')))add(p,'Epic Games');
  if(env.ProgramData)try{const data=JSON.parse(text(path.join(env.ProgramData,'Epic','UnrealEngineLauncher','LauncherInstalled.dat')));for(const item of data.InstallationList??[]){if(/^UE[_-]/i.test(item.AppName??''))add(item.InstallLocation,'Epic Launcher');}}catch{}
 }
 const seen=new Map(),errors=[];
 for(const {p,source} of sources){try{const e=inspectEngine(p,host);const k=host==='win32'?e.root.toLowerCase():e.root;const prev=seen.get(k);if(prev){if(!prev.sources.includes(source))prev.sources.push(source);}else {let cesiumReady=false,cesiumVersion=null,cesiumNote='Not checked on this host';if(host==='win32'&&e.supported){try{const p=cesiumPlugin(e);cesiumReady=true;cesiumVersion=p.version;cesiumNote='Installed plugin passed descriptor/header/DLL checks';}catch(err){cesiumNote=err.message;}}seen.set(k,{...e,sources:[source],cesiumReady,cesiumVersion,cesiumNote,buildReadiness:host==='win32'?windowsBuildReadiness(e):null});}}catch(err){if(['environment','saved','registry/manual'].includes(source))errors.push({path:p,source,error:err.message});}}
 const engines=[...seen.values()].sort((a,b)=>b.major-a.major||b.minor-a.minor||b.patch-a.patch||a.root.localeCompare(b.root));
 const preferred=explicit?'environment':pin?'saved':null;
 // Never silently replace an explicit/persisted engine with another installation.
 let local=false;try{local=!earthSettings(root).enabled;}catch(err){errors.push({source:'world-mode',error:err.message});}
 const recommended=chooseAutomatic(engines,{local});
 const selected=preferred?engines.find(e=>e.sources.includes(preferred)&&e.supported)??null:recommended;
 return {engines,selected,recommended,preferred,errors,environmentOverride:!!explicit};
}
export function saveSelection(rootArg,dir,{host=process.platform,env=process.env}={}){
 const e=engineInfo(dir,host);
 if(String(env.NIGHTRELAY_UE_ROOT??'').trim()){
  const override=engineInfo(env.NIGHTRELAY_UE_ROOT.trim(),host);
  if(override.root!==e.root)throw Error('NIGHTRELAY_UE_ROOT overrides selection. Clear it or select that engine.');
 }
 const folder=path.join(path.resolve(rootArg),'Data');fs.mkdirSync(folder,{recursive:true});
 const file=path.join(folder,'UE-root.txt'),temp=path.join(folder,'.UE-root-'+randomUUID());
 try{fs.writeFileSync(temp,e.root,{flag:'wx'});fs.renameSync(temp,file);}finally{fs.rmSync(temp,{force:true});}
 return e;
}
export function buildIdentity(sourceId,e,target){return sha(JSON.stringify([sourceId,e.root,e.version,e.changelist,e.fingerprint,target])).slice(0,24);}
