import fs from 'node:fs';import path from 'node:path';import {spawnSync} from 'node:child_process';import {randomUUID,createHash} from 'node:crypto';import {cli} from '../core.mjs';import {plan,uatArgs,targets,buildConfig} from './targets.mjs';import {fileURLToPath} from 'node:url';
import {earthSettings,setEarth,cesiumPlugin,requireMeasuredPlugin} from './earth.mjs';
import {engineInfo,discoverEngines,saveSelection,buildIdentity,windowsBuildReadiness} from './engine-registry.mjs';
import {probeNetFx,explainNetFxFailure,netfxMissingTag,requireNetFxForBuild} from './netfx.mjs';
import {stageCharacter} from "./character-assets.mjs";
import {discoverVehicle,stageVehicle} from "./vehicle-assets.mjs";
import {generatedKey,restoreGenerated,storeGenerated} from './generated-cache.mjs';
import {checkCompileSource,compilerDiagnostics} from './compile-preflight.mjs';
import {compatibleLegacy,findReusableRelease,manifestAt,nativeTag} from './native-cache.mjs';
export {engineInfo};

function hostPython(root,execute){
 const configured=process.env.NIGHTRELAY_GEO_PYTHON;
 const sdk=path.join(root,'SDK','Overture','Scripts','python.exe');
 const order=[...[configured,sdk].filter(p=>p&&fs.existsSync(p)).map(p=>[p,[]]),['py.exe',['-3']],['python.exe',[]],['python3.exe',[]]];
 for(const [bin,args] of order){const r=execute(bin,[...args,'--version'],{stdio:'ignore',windowsHide:true});if(!r.error&&r.status===0)return {bin,args};}
 return null;
}
function parseLastJson(text){
 const lines=String(text??'').trim().split(/\r?\n/).reverse();
 for(const line of lines){try{return JSON.parse(line);}catch{}}
 return null;
}
// Direct CLI builds need the same gate as the PowerShell Manager. Reuse its
// configured Python and do not write bytecode into the immutable source tree.
export function ensureMeasuredPlugin(root,e,earth,log,{host=process.platform,execute=spawnSync,probe=cesiumPlugin,env=process.env}={}){
 let plugin=null,cesiumStatus='available';
 if(earth.enabled!==true)return {plugin:null,cesiumStatus:'Generic realtime compositor (Cesium not required)',prepared:false};
 try{plugin=probe(e);return {plugin,cesiumStatus,prepared:false};}catch(err){cesiumStatus=err.message;}
 if(host!=='win32')return {plugin:null,cesiumStatus,prepared:false};
 if(env.NIGHTRELAY_DISABLE_CESIUM_SETUP==='1')return {plugin:null,cesiumStatus:'Automatic Cesium setup disabled',prepared:false};
 const diagnostic=path.join(root,'Logs','Cesium-setup-latest.log');
 fs.mkdirSync(path.dirname(diagnostic),{recursive:true});
 const python=hostPython(root,execute);
 if(!python){const note='Cesium plugin missing and Python launcher not available for automatic setup';fs.appendFileSync(diagnostic,note+'\n');return {plugin:null,cesiumStatus:note,prepared:false,diagnostic};}
 const script=path.join(path.dirname(fileURLToPath(import.meta.url)),'cesium_prepare.py');
 const cache=path.join(root,'Data','BuildCache','Cesium');
 progress('Preparing measured-world plugin / Cesium',diagnostic);
 fs.appendFileSync(log,JSON.stringify({phase:'cesium-prepare-start',script,engine:e.root,diagnostic})+'\n');
 const argv=[...python.args,'-B',script,e.root,cache,diagnostic];
 const r=execute(python.bin,argv,{encoding:'utf8',windowsHide:true,maxBuffer:8*1024*1024,env:{...env,PYTHONDONTWRITEBYTECODE:'1'}});
 fs.appendFileSync(log,JSON.stringify({phase:'cesium-prepare-result',status:r.status,error:r.error?.message??null,stdout:r.stdout?.slice(-4000)??'',stderr:r.stderr?.slice(-4000)??''})+'\n');
 const detail=parseLastJson(r.stdout)||{};
 try{plugin=probe(e);return {plugin,cesiumStatus:'prepared:'+String(detail.status||'ready'),prepared:true,diagnostic};}catch(err){
 const status=r.error?.message||detail.note||detail.status||err.message;
 return {plugin:null,cesiumStatus:'Automatic Cesium setup did not complete: '+status,prepared:true,diagnostic};
 }
}
// Only a concrete Mass-specific diagnostic warrants retrying without the plugin.
export function isMassBuildFailure(text){
 return text.split(/\r?\n/).some(l=>/\berror\s+C\d+|\bfatal error\b|\bERROR:|\bError:/i.test(l)&&(/(?:[\\/]NRMassTraffic[\\/]|[\\/]NRMassTraffic[^\\/]*\.(?:cpp|h)\(|['"](?:MassEntity|MassCommon|MassSimulation|MassMovement|MassCrowd|MassTraffic|NRMassTraffic)[^'"]*\.h['"])/i.test(l)||/\b(?:plugin|module)\s+['"]?(?:NRMassTraffic|MassEntity|MassSimulation|MassMovement|MassCrowd|MassTraffic)\b/i.test(l)));
}
const materialNames=['M_Surface','M_NRFinish','M_NRActionLight','M_NRCityHardware','M_NRShopSurface','M_NRWindowGlass','M_NRMirror',
 'M_NRJapanSigns','T_NRJapanSigns','M_NRJapanGuides','T_NRJapanGuides',
 'MPC_NRWeather','M_NRRain','M_NRLiving','M_NRStudio','M_NRStudioWire','M_NRStudioGlass','M_NRPortrait','M_NRSignal','M_NREnamel','M_NRTransitGlass','M_NRWalkSurface','T_NRWalkSurface','M_NRUnderstory',
 'M_NRPolyhouse','M_NRSolarGlass','T_NRSolarSurface','M_NRMappedFacade','M_NRCladding','M_NRGlazing','M_NRRoof','M_NRSign','M_NRStreetKit','M_NRMeshFence','T_NRSignAtlas','M_Water','M_Facade','T_White','T_Facade','T_Asphalt','T_NRAggregate','M_NRAsphalt','M_Road','M_Marking','M_Walk','M_Bark','M_Leaf','M_Grass','M_WindowDetail','M_DoorDetail'].map(n=>n+'.uasset');
const transitNames=['SM_TransitBus','SM_TransitRail','SM_TransitAircraft','SM_TransitBoat'].map(n=>n+'.uasset');
const sha256Hex=b=>createHash('sha256').update(b).digest('hex');
function shaFile(p){
 const h=createHash('sha256'),fd=fs.openSync(p,'r'),buf=Buffer.allocUnsafe(4*1024*1024);
 try{for(;;){const n=fs.readSync(fd,buf,0,buf.length,null);if(!n)break;h.update(n===buf.length?buf:buf.subarray(0,n));}}
 finally{fs.closeSync(fd);}
 return h.digest('hex');
}
function writeFileIfChanged(p,data){
 const buf=Buffer.isBuffer(data)?data:Buffer.from(String(data),'utf8');
 if(fs.existsSync(p)){
  try{const st=fs.statSync(p);if(st.isFile()&&st.size===buf.length&&shaFile(p)===sha256Hex(buf))return false;}catch{}
 }
 fs.mkdirSync(path.dirname(p),{recursive:true});
 const tmp=p+'.'+randomUUID().slice(0,8)+'.tmp';
 fs.writeFileSync(tmp,buf);fs.renameSync(tmp,p);
 return true;
}
function syncFileIfChanged(src,dst,stats=null){
 const s=fs.statSync(src);
 if(fs.existsSync(dst)){
  try{
   const d=fs.statSync(dst);
   if(d.isFile()&&d.size===s.size&&shaFile(src)===shaFile(dst)){
    if(stats)stats.unchanged++;return false;
   }
  }catch{}
 }
 const existed=fs.existsSync(dst);
 fs.mkdirSync(path.dirname(dst),{recursive:true});
 const tmp=dst+'.'+randomUUID().slice(0,8)+'.tmp';
 fs.copyFileSync(src,tmp);fs.renameSync(tmp,dst);
 if(stats){if(existed)stats.updated++;else stats.added++;}
 return true;
}
function syncOverlayTree(srcDir,dstDir){
 const stats={added:0,updated:0,unchanged:0};
 const walkOverlay=(cur,relBase)=>{
  for(const ent of fs.readdirSync(cur,{withFileTypes:true})){
   const rel=relBase?relBase+'/'+ent.name:ent.name;
   const sp=path.join(cur,ent.name),dp=path.join(dstDir,rel);
   if(ent.isDirectory()){fs.mkdirSync(dp,{recursive:true});walkOverlay(sp,rel);}
   else if(ent.isFile()){syncFileIfChanged(sp,dp,stats);}
  }
 };
 fs.mkdirSync(dstDir,{recursive:true});
 walkOverlay(srcDir,'');
 return stats;
}
function syncTreeIncremental(srcDir,dstDir,{skipNames=new Set(),preserveRelDirs=new Set()}={}){
 const stats={added:0,updated:0,removed:0,unchanged:0};
 const isSkipped=(rel,name)=>skipNames.has(name)||preserveRelDirs.has(rel);
 fs.mkdirSync(dstDir,{recursive:true});
 const srcFiles=new Set();
 const walkSrc=(cur,relBase)=>{
  for(const ent of fs.readdirSync(cur,{withFileTypes:true})){
   const rel=relBase?relBase+'/'+ent.name:ent.name;
   if(isSkipped(rel,ent.name))continue;
   const sp=path.join(cur,ent.name),dp=path.join(dstDir,rel);
   if(ent.isDirectory()){fs.mkdirSync(dp,{recursive:true});walkSrc(sp,rel);}
   else if(ent.isFile()){srcFiles.add(rel);syncFileIfChanged(sp,dp,stats);}
  }
 };
 walkSrc(srcDir,'');
 const walkDst=(cur,relBase)=>{
  for(const ent of fs.readdirSync(cur,{withFileTypes:true})){
   const rel=relBase?relBase+'/'+ent.name:ent.name;
   if(skipNames.has(ent.name)||preserveRelDirs.has(rel))continue;
   const dp=path.join(cur,ent.name);
   if(ent.isDirectory()){
    walkDst(dp,rel);
    try{if(fs.readdirSync(dp).length===0)fs.rmdirSync(dp);}catch{}
   }else if(!srcFiles.has(rel)){
    try{fs.rmSync(dp,{force:true});stats.removed++;}catch{}
   }
  }
 };
 walkDst(dstDir,'');
 return stats;
}
function userModelsCacheKey(sourceDir,scriptPath,e){
 const inv=[];
 const walkInv=(cur,relBase)=>{
  for(const ent of fs.readdirSync(cur,{withFileTypes:true}).sort((a,b)=>a.name.localeCompare(b.name))){
   if(ent.name.startsWith('_blender_')||ent.name.endsWith('.tmp'))continue;
   const rel=relBase?relBase+'/'+ent.name:ent.name;
   const full=path.join(cur,ent.name);
   if(ent.isDirectory())walkInv(full,rel);
   else if(ent.isFile()){const s=fs.statSync(full);inv.push([rel,s.size,Math.round(s.mtimeMs)]);}
  }
 };
 walkInv(sourceDir,'');
 return sha256Hex(JSON.stringify(['nr-usermodels-v1',e.root,e.version,e.fingerprint,shaFile(scriptPath),inv]));
}
export function prepareGeneratedAssets(root,stage,e,log,{materials=generateMaterials,transit=generateTransitAssets,host=process.platform}={}){
 const dest=path.join(stage,'Project','Content','NightRelayGenerated'),scripts=path.join(stage,'Project','BuildAssets'),cache=path.join(root,'Data','BuildCache','GeneratedAssets'),editor=materialPlan(stage,e,host).editor;
 const use=process.env.NIGHTRELAY_DISABLE_ASSET_CACHE!=='1';
 const note=(phase,extra={})=>fs.appendFileSync(log,JSON.stringify({phase,...extra})+'\n');
 const key=(group,names)=>{if(!use)return null;try{return generatedKey(group,e,editor,names.map(n=>path.join(scripts,n)),compatibleLegacy);}catch(err){note('generated-cache-key-unavailable',{group,reason:err.message});return null;}};
 const foliage=path.join(scripts,'Foliage');
 const foliageInputs=fs.existsSync(foliage)?fs.readdirSync(foliage,{withFileTypes:true}).filter(x=>x.isFile()&&/\.(glb|txt)$/i.test(x.name)).map(x=>'Foliage/'+x.name).sort():[];
 const mk=key('materials',['generate.py','architectural_materials.py','surface_water.py','TrafficSigns/T_NRJapanSigns.jpg','TrafficSigns/T_NRJapanGuides.png']),tk=key('transit',['transit_import.py','transit_geometry.py',...foliageInputs]);
 const hasAll=required=>required.every(n=>{try{const s=fs.statSync(path.join(dest,n));return s.isFile()&&s.size>0;}catch{return false;}});
 const markerFile=group=>path.join(dest,'.'+group+'.cachekey');
 const hit=(k,required,group)=>{
  if(!k)return false;
  try{if(fs.existsSync(markerFile(group))&&fs.readFileSync(markerFile(group),'utf8').trim()===k&&hasAll(required)){note('generated-workspace-hit',{group,key:k});progress('Reused workspace assets / '+group,log);return true;}}catch{}
  const tmpRestore=path.join(stage,'.restore-'+group+'-'+randomUUID().slice(0,8));
  try{
   const ok=restoreGenerated(cache,k,tmpRestore,required);
   if(ok){
    fs.mkdirSync(dest,{recursive:true});
    syncOverlayTree(tmpRestore,dest);
    writeFileIfChanged(markerFile(group),k);
    progress('Verified generated asset cache / '+group,log);
   }
   note('generated-cache-'+(ok?'hit':'miss'),{group,key:k});
   return ok;
  }finally{fs.rmSync(tmpRestore,{recursive:true,force:true});}
 };
 const save=(k,dir,required,group)=>{if(!k)return;try{storeGenerated(cache,k,dir,required);writeFileIfChanged(markerFile(group),k);note('generated-cache-stored',{group,key:k});}catch(err){note('generated-cache-write-warning',{group,reason:err.message});}};
 let materialMode,transitAssets;
 if(hit(mk,materialNames,'materials'))materialMode='verified-cache';
 else{materialMode=materials(stage,e,log);if(materialMode==='rendering-enabled')save(mk,path.join(stage,'MaterialProject','Content','NightRelayGenerated'),materialNames,'materials');}
 if(hit(tk,transitNames,'transit'))transitAssets={mode:'generated',reused:true};
 else{
  fs.rmSync(markerFile('transit'),{force:true});
  for(const n of transitNames)fs.rmSync(path.join(dest,n),{force:true});
  for(const d of ['Foliage','FoliageMaterialBases'])fs.rmSync(path.join(dest,d),{recursive:true,force:true});
  if(fs.existsSync(dest))for(const ent of fs.readdirSync(dest,{withFileTypes:true}))if(ent.isFile()&&/^SM_NR[A-Za-z0-9_.-]*\.(uasset|uexp|ubulk|uptnl)$/.test(ent.name))fs.rmSync(path.join(dest,ent.name),{force:true});
  transitAssets=transit(stage,e,log);
  if(transitAssets.mode==='generated'){
   if(tk)writeFileIfChanged(markerFile('transit'),tk);
   save(tk,path.join(stage,'TransitProject','Content','NightRelayGenerated'),transitNames,'transit');
  }
 }
 const userModels=generateUserModels(stage,e,log,{host,root});
 return {materialMode,transitAssets,userModels};
}
// Real stage information, not a fabricated percentage. Manager tails the live UAT log.
function phaseTime(log,phase,action){
 const started=performance.now();
 let completed=false;
 try{const result=action();completed=true;return result;}
 finally{try{fs.appendFileSync(log,JSON.stringify({phase:'elapsed',step:phase,ms:Math.round(performance.now()-started),completed})+'\n');}catch{}}
}
function progress(phase,log=''){const f=process.env.NIGHTRELAY_PROGRESS_FILE;if(f){try{fs.writeFileSync(f,JSON.stringify({phase,log,time:new Date().toISOString()}));}catch{}}}

function walk(dir){return fs.readdirSync(dir,{withFileTypes:true}).flatMap(e=>{const p=path.join(dir,e.name);return e.isDirectory()?walk(p):[p]});}
function hasMagic(p,hex){const fd=fs.openSync(p,'r');try{const b=Buffer.alloc(hex.length/2);return fs.readSync(fd,b,0,b.length,0)===b.length&&b.toString('hex')===hex;}finally{fs.closeSync(fd);}}
export function artifact(target,out){const files=walk(out).sort((a,b)=>a.length-b.length||a.localeCompare(b));const f=files.find(p=>target==='windows'?path.basename(p)==='NightRelay.exe'&&hasMagic(p,'4d5a'):target==='linux'?path.basename(p)==='NightRelay'&&hasMagic(p,'7f454c46'):target==='android'?p.endsWith('.apk')&&hasMagic(p,'504b0304'):target==='ios'?p.endsWith('.ipa')&&hasMagic(p,'504b0304'):p.includes('.app'+path.sep+'Contents'+path.sep+'MacOS'+path.sep)&&path.basename(p)==='NightRelay');if(!f)throw Error('Expected packaged artifact not found: '+target);return f;}
// cmd.exe is required by Windows RunUAT.bat. Reject shell metacharacters in all arguments.
export function winCommand(uat,args){const q=s=>{if(/["%\r\n!^&|<>]/.test(s))throw Error('Unsafe shell character in UE path/argument');return '"'+s+'"';};return '"'+[uat,...args].map(q).join(' ')+'"';}
// A Windows loader failure can occur before RunUAT prints anything. Only retry
// that narrow case; never treat real compiler/Cook errors as success.
export function uatExitHex(status){return Number.isInteger(status)?'0x'+(status>>>0).toString(16).padStart(8,'0').toUpperCase():null;}
export function bundledUat(engine){
 const base=path.join(engine.root,'Engine','Binaries'),dll=path.join(base,'DotNET','AutomationTool','AutomationTool.dll');
 const config=path.join(path.dirname(dll),'AutomationTool.runtimeconfig.json'),sdk=path.join(base,'ThirdParty','DotNet');
 try{
  if(!fs.statSync(dll).isFile())return null;
  const ro=JSON.parse(fs.readFileSync(config,'utf8')).runtimeOptions;
  const frameworks=ro.frameworks??(ro.framework?[ro.framework]:[]);
  const runtime=frameworks.find(f=>f.name==='Microsoft.NETCore.App');
  if(!runtime||!/^\d+\.\d+\.\d+(?:[-.][a-zA-Z0-9.-]+)?$/.test(runtime.version))return null;
  const [major,minor]=runtime.version.split('.').map(Number);
  const candidates=fs.readdirSync(sdk,{withFileTypes:true}).filter(x=>x.isDirectory()&&/^\d+\.\d+(?:\.\d+)?$/.test(x.name)).map(x=>x.name).filter(x=>{const v=x.split('.').map(Number);return v[0]===major&&v[1]===minor;}).sort((a,b)=>b.localeCompare(a,undefined,{numeric:true}));
  for(const v of candidates){const dir=path.join(sdk,v,'win-x64'),exe=path.join(dir,'dotnet.exe');if(fs.existsSync(exe))return {exe,dll,dir};}
 }catch{}
 return null;
}
export function runUat(e,args,log,{host=process.platform,execute=spawnSync,pause=ms=>Atomics.wait(new Int32Array(new SharedArrayBuffer(4)),0,0,ms)}={}){
 const phase=args[0]==='Turnkey'?'SDK verification / Turnkey':'C++ build / Cook / package';progress(phase,log);
 const fd=fs.openSync(log,'a');
 try{
  const attempt=(mode,direct=null)=>{
   const tool=direct?direct.exe:host==='win32'?(process.env.ComSpec||'cmd.exe'):'bash';
   const argv=direct?[direct.dll,...args]:host==='win32'?['/d','/s','/c',winCommand(e.uat,args)]:[e.uat,...args];
   const env=direct?{...process.env,DOTNET_ROOT:direct.dir,DOTNET_ROOT_X64:direct.dir,DOTNET_MULTILEVEL_LOOKUP:'0',PATH:direct.dir+path.delimiter+(process.env.PATH??'')}:process.env;
   fs.writeSync(fd,JSON.stringify({phase:'uat-start',mode,tool,args:argv})+'\n');
   const begin=fs.fstatSync(fd).size;
   const r=execute(tool,argv,{stdio:['ignore',fd,fd],env,...(direct?{cwd:path.dirname(e.uat)}:host==='win32'?{windowsVerbatimArguments:true}:{})});
   const bytes=fs.fstatSync(fd).size-begin,hex=uatExitHex(r.status);
   fs.writeSync(fd,JSON.stringify({phase:'uat-result',mode,status:r.status,hex,outputBytes:bytes,signal:r.signal??null,error:r.error?.message??null})+'\n');
   return {r,hex,bytes};
  };
  let a=attempt('wrapper');
  if(host==='win32'){
   let direct;
   for(const delay of [1500,5000,12000]){
    if(a.r.error||a.r.signal||a.hex!=='0xC0000142'||a.bytes!==0)break;
    direct??=bundledUat(e)??false;
    progress(phase+' / DLL initialization recovery',log);
    fs.writeSync(fd,JSON.stringify({phase:'uat-loader-retry',delayMs:delay,reason:'STATUS_DLL_INIT_FAILED before output'})+'\n');
    pause(delay);a=attempt(direct?'bundled-dotnet-recovery':'wrapper-retry',direct||null);
   }
  }
  if(a.r.error||a.r.status!==0)throw Error('Unreal AutomationTool failed ('+a.r.status+(a.hex?' / '+a.hex:'')+'): '+log+' '+(a.r.error??'')+(a.hex==='0xC0000142'?' Windows DLL initialization failed; check Application event log for the failing executable/module.':''));
 }finally{fs.closeSync(fd);}
}

// Manifest is the only production version source. Mutate only the isolated
// build input, never the installed source tree or user configuration.
export function stampProjectVersion(stage,version){
 if(typeof version!=='string'||!/^\d+\.\d+\.\d+(?:-[A-Za-z0-9-]+)?$/.test(version)||version.length>24)throw Error('Invalid active release version');
 const p=path.join(stage,'Config','DefaultGame.ini');
 const ini=fs.readFileSync(p,'utf8'),match=/(^\[\/Script\/EngineSettings\.GeneralProjectSettings\][ \t]*\r?\n)([\s\S]*?)(?=^\[|(?![\s\S]))/m.exec(ini);
 if(!match)throw Error('Missing UE general project settings section');
 const section=match[2].replace(/^ProjectVersion[ \t]*=[^\r\n]*(?:\r?\n|$)/gmi,'');
 fs.writeFileSync(p,ini.slice(0,match.index)+match[1]+'ProjectVersion='+version+'\n'+section+ini.slice(match.index+match[0].length),'utf8');
}
export function stageProject(source,stage,e,plugin=null,vehicle=process.env.NIGHTRELAY_CHAOS==='0'?null:discoverVehicle(e.root),character=null,version=null){
 const syncStats=syncTreeIncremental(path.join(source,'game'),stage,{
  skipNames:new Set(['project.godot','Main.tscn','tools','Binaries','Intermediate','Saved','DerivedDataCache']),
  preserveRelDirs:new Set(['Content','Binaries','Intermediate','Saved','DerivedDataCache'])
 });
 if(version!==null){
  const pIni=path.join(stage,'Config','DefaultGame.ini');
  const ini=fs.readFileSync(pIni,'utf8'),match=/(^\[\/Script\/EngineSettings\.GeneralProjectSettings\][ \t]*\r?\n)([\s\S]*?)(?=^\[|(?![\s\S]))/m.exec(ini);
  if(!match)throw Error('Missing UE general project settings section');
  const section=match[2].replace(/^ProjectVersion[ \t]*=[^\r\n]*(?:\r?\n|$)/gmi,'');
  let nextIni=ini.slice(0,match.index)+match[1]+'ProjectVersion='+version+'\n'+section+ini.slice(match.index+match[0].length);
  if(plugin)nextIni+='\n[/Script/UnrealEd.ProjectPackagingSettings]\n+DirectoriesToAlwaysCook=(Path="/CesiumForUnreal")\n';
  writeFileIfChanged(pIni,nextIni);
 }
 const p=path.join(stage,'NightRelay.uproject');
 const doc=JSON.parse(fs.readFileSync(p,'utf8'));doc.EngineAssociation=e.association;
 const syncFlag=(name,val)=>{const fp=path.join(stage,'Source','NightRelay',name);if(val!==null)writeFileIfChanged(fp,val);else if(fs.existsSync(fp))fs.rmSync(fp,{force:true});};
 if(process.env.NIGHTRELAY_EOS==='1'){
  const eos=doc.Plugins.find(x=>x.Name==='OnlineSubsystemEOS');
  if(!eos)throw Error('This project does not define an optional EOS client.');
  eos.Enabled=true;syncFlag('EnableEOS.buildflag','1');
  const engIni=path.join(stage,'Config','DefaultEngine.ini');
  const curEng=fs.readFileSync(engIni,'utf8');
  if(!curEng.includes('[OnlineSubsystemEOS]'))writeFileIfChanged(engIni,curEng+'\n[OnlineSubsystemEOS]\nbEnabled=true\n[/Script/OnlineSubsystemEOS.EOSSettings]\nbUseEAS=true\nbUseEOSConnect=true\nbUseEOSRTC=false\nbEnableOverlay=false\nbEnableSocialOverlay=false\nbPreferPersistentAuth=false\n');
 }
 if(process.env.NIGHTRELAY_STEAM==='1'){
  const stm=doc.Plugins.find(x=>x.Name==='OnlineSubsystemSteam');
  if(!stm)throw Error('This project does not define an optional Steam client.');
  stm.Enabled=true;syncFlag('EnableSteam.buildflag','1');
  const appId=/^\d+$/.test(process.env.NIGHTRELAY_STEAM_APPID??'')?process.env.NIGHTRELAY_STEAM_APPID:'480';
  const engIni=path.join(stage,'Config','DefaultEngine.ini');
  const curEng=fs.readFileSync(engIni,'utf8');
  if(!curEng.includes('[OnlineSubsystemSteam]'))writeFileIfChanged(engIni,curEng+`\n[OnlineSubsystem]\nDefaultPlatformService=Steam\n[OnlineSubsystemSteam]\nbEnabled=true\nSteamDevAppId=${appId}\n[/Script/OnlineSubsystemUtils.IpNetDriver]\nNetConnectionClassName=OnlineSubsystemSteam.SteamNetConnection\n`);
 }
 if(process.env.NIGHTRELAY_MASS==='1'){doc.Plugins.find(x=>x.Name==='NRMassTraffic').Enabled=true;syncFlag('EnableMass.buildflag','1');}
 if(process.env.NIGHTRELAY_CHAOS==='1'||vehicle){doc.Plugins.find(x=>x.Name==='ChaosVehiclesPlugin').Enabled=true;syncFlag('EnableChaos.buildflag','1');}
 if(process.env.NIGHTRELAY_RDG==='1'){doc.Plugins.find(x=>x.Name==='NRRepairCompute').Enabled=true;syncFlag('EnableRDG.buildflag','1');}
 if(plugin){doc.Plugins.find(x=>x.Name==='CesiumForUnreal').Enabled=true;syncFlag('EnableCesium.buildflag',plugin.fingerprint);}
 writeFileIfChanged(p,JSON.stringify(doc,null,2));
 fs.mkdirSync(path.join(stage,'Content'),{recursive:true});
 stageVehicle(stage,vehicle);stageCharacter(stage,character);
 return p;
}
// Generate cooked materials in a content-only project; never modify engine or canonical source.
export function materialPlan(stage,e,host=process.platform){const base=path.join(stage,'MaterialProject');const editor=host==='win32'?path.join(e.root,'Engine','Binaries','Win64','UnrealEditor-Cmd.exe'):host==='darwin'?path.join(e.root,'Engine','Binaries','Mac','UnrealEditor.app','Contents','MacOS','UnrealEditor'):path.join(e.root,'Engine','Binaries','Linux','UnrealEditor');return {base,editor,project:path.join(base,'Materials.uproject'),script:path.join(stage,'Project','BuildAssets','generate.py')};}
// A material graph needs rendering enabled for explicit RecompileMaterial. If the
// editor cannot do that, save the graphs in a fresh project and let Cook compile them.
export function materialArgs(p,deferred=false){return [p.project,'-run=pythonscript',`-script=${p.script}`,'-unattended','-nop4','-nosplash','-culture=en','-language=en',deferred?'-nullrhi':'-AllowCommandletRendering','-utf8output'];}
export function generateMaterials(stage,e,log,{execute=spawnSync,host=process.platform}={}){
 const original=materialPlan(stage,e,host);
 if(!fs.existsSync(original.editor))throw Error('Unreal Editor missing for generated materials: '+original.editor);
 const fd=fs.openSync(log,'a');let last;
 try{
  for(const deferred of [false,true]){
   const base=deferred?path.join(stage,'MaterialProjectDeferred'):original.base;
   const p={...original,base,project:path.join(base,'Materials.uproject')};
   const mode=deferred?'deferred-to-cook':'rendering-enabled';progress('Material generation / '+mode,log);
   fs.rmSync(path.join(base,'Content','NightRelayGenerated'),{recursive:true,force:true});
   fs.mkdirSync(base,{recursive:true});
   fs.writeFileSync(p.project,JSON.stringify({FileVersion:3,EngineAssociation:e.association,Plugins:[{Name:'PythonScriptPlugin',Enabled:true},{Name:'EditorScriptingUtilities',Enabled:true}]}));
   const args=materialArgs(p,deferred);const marker=path.join(base,'nightrelay-materials.ok'),graphError=path.join(base,'nightrelay-material-graph.error');
   fs.rmSync(marker,{force:true});fs.rmSync(graphError,{force:true});
   fs.writeSync(fd,JSON.stringify({phase:'material-generation',mode,tool:p.editor,args})+'\n');
   try{
    const r=execute(p.editor,args,{stdio:['ignore',fd,fd],env:{...process.env,NIGHTRELAY_DEFER_MATERIAL_COMPILE:deferred?'1':'0',NIGHTRELAY_MATERIAL_MARKER:marker,NIGHTRELAY_MATERIAL_GRAPH_ERROR:graphError}});
    const signed=typeof r.status==='number'?r.status|0:r.status;
    fs.writeSync(fd,JSON.stringify({phase:'material-generation-result',mode,status:r.status,signedStatus:signed,signal:r.signal??null,error:r.error?.message??null})+'\n');
    if(fs.existsSync(graphError))throw Error('Material graph compatibility: '+fs.readFileSync(graphError,'utf8').slice(0,2000));
    if(r.error||r.status!==0)throw Error('Generated materials commandlet failed: '+signed+' (raw '+r.status+') '+(r.error??''));
    if(!fs.existsSync(marker)||fs.readFileSync(marker,'utf8').trim()!==mode)throw Error('Generated material completion marker missing or incorrect');
    const dir=path.join(base,'Content','NightRelayGenerated');
    for(const name of materialNames){const f=path.join(dir,name);if(!fs.existsSync(f)||!fs.statSync(f).isFile()||fs.statSync(f).size===0)throw Error('Generated asset missing or empty: '+name);}
    fs.cpSync(dir,path.join(stage,'Project','Content','NightRelayGenerated'),{recursive:true});
    if(deferred)fs.writeSync(fd,'WARNING: explicit editor material compilation deferred; Cook must succeed before packaging is accepted.\n');
    return mode;
   }catch(err){last=err;fs.writeSync(fd,mode+': '+err.message+'\n');if(fs.existsSync(graphError))throw err;if(!deferred)fs.writeSync(fd,'Retrying material generation in isolated deferred-compile project.\n');}
  }
  throw Error('Both material generation attempts failed: '+last?.message);
 }finally{fs.closeSync(fd);}
}

// Optional transit import is a distinct editor invocation. Native UE ensures can
// return failure after Python finishes; never accept a marker alone or copy partial meshes.
export function generateTransitAssets(stage,e,log,{execute=spawnSync,host=process.platform}={}){
 const original=materialPlan(stage,e,host),base=path.join(stage,'TransitProject');
 const p={...original,base,project:path.join(base,'Transit.uproject'),script:path.join(stage,'Project','BuildAssets','transit_import.py')};
 const marker=path.join(base,'nightrelay-transit.ok'),dir=path.join(base,'Content','NightRelayGenerated');
 const dest=path.join(stage,'Project','Content','NightRelayGenerated');
 const names=['SM_TransitBus','SM_TransitRail','SM_TransitAircraft','SM_TransitBoat'];
 progress('Optional transit mesh import',log);
 const fd=fs.openSync(log,'a');
 try{
  let files;
  try{
   fs.rmSync(dir,{recursive:true,force:true});
   fs.mkdirSync(base,{recursive:true});
   fs.writeFileSync(p.project,JSON.stringify({FileVersion:3,EngineAssociation:e.association,Plugins:[{Name:'PythonScriptPlugin',Enabled:true},{Name:'EditorScriptingUtilities',Enabled:true}]}));
   const args=materialArgs(p,false);
   fs.writeSync(fd,JSON.stringify({phase:'transit-import',tool:p.editor,args})+'\n');
   const r=execute(p.editor,args,{stdio:['ignore',fd,fd],env:{...process.env,NIGHTRELAY_TRANSIT_MARKER:marker}});
   if(r.error||r.status!==0)throw Error('Transit commandlet failed: '+r.status+' '+(r.error??''));
   if(!fs.existsSync(marker)||fs.readFileSync(marker,'utf8').trim()!=='transit-assets-ok')throw Error('Transit completion marker missing or incorrect');
   for(const name of names){const f=path.join(dir,name+'.uasset');if(!fs.existsSync(f)||!fs.statSync(f).isFile()||!fs.statSync(f).size)throw Error('Transit asset missing or empty: '+name);}
   files=walk(dir).map(f=>[f,path.join(dest,path.relative(dir,f))]);
   for(const [src,dst] of files){if(!fs.statSync(src).isFile()||!fs.statSync(src).size||fs.existsSync(dst))throw Error('Invalid or conflicting transit asset: '+src);}
  }catch(err){fs.writeSync(fd,'WARNING: optional transit meshes unavailable; using runtime fallback; '+err.message+'\n');return {mode:'runtime-fallback',reason:err.message};}
  // A destination I/O failure is a real packaging failure; never cook a partially copied set.
  for(const [src,dst] of files){fs.mkdirSync(path.dirname(dst),{recursive:true});fs.copyFileSync(src,dst,fs.constants.COPYFILE_EXCL);}
  fs.writeSync(fd,'Transit meshes verified and staged.\n');return {mode:'generated'};
 }finally{fs.closeSync(fd);}
}


export function generateUserModels(stage,e,log,{execute=spawnSync,host=process.platform,root=null}={}){
 const original=materialPlan(stage,e,host),base=path.join(stage,'UserModelsProject');
 const p={...original,base,project:path.join(base,'UserModels.uproject'),script:path.join(stage,'Project','BuildAssets','user_models_import.py')};
 const marker=path.join(base,'nightrelay-usermodels.ok'),dir=path.join(base,'Content','NightRelayGenerated','UserModels');
 const dest=path.join(stage,'Project','Content','NightRelayGenerated','UserModels');
 const manifestDest=path.join(stage,'Project','Content','NightRelayGenerated','UserModelsManifest');
 const wsKeyFile=path.join(dest,'.usermodels.cachekey');
 const resolvedRoot=root||path.dirname(path.dirname(stage));
 const rootDataDir=path.join(resolvedRoot,'Data','UserModels');
 const sourceDir=process.env.NIGHTRELAY_USER_MODELS_DIR||(fs.existsSync(rootDataDir)?rootDataDir:'C:\\Users\\syumi\\Documents\\NightRelay\\Data\\UserModels');
 if(!fs.existsSync(p.script)||!fs.existsSync(sourceDir))return {mode:'skipped',reason:'no-local-user-models'};
 const useCache=process.env.NIGHTRELAY_DISABLE_USERMODEL_CACHE!=='1'&&process.env.NIGHTRELAY_DISABLE_ASSET_CACHE!=='1';
 let cacheKey=null;
 try{if(useCache)cacheKey=userModelsCacheKey(sourceDir,p.script,e);}catch{}
 const cacheRoot=path.join(resolvedRoot,'Data','BuildCache','UserModels');
 const cacheEntry=cacheKey?path.join(cacheRoot,cacheKey):null;
 const fd=fs.openSync(log,'a');
 try{
  // Fast path 1: already synced into persistent workspace (0 ms!).
  if(cacheKey&&fs.existsSync(wsKeyFile)&&fs.existsSync(path.join(manifestDest,'manifest.json'))){
   try{
    if(fs.readFileSync(wsKeyFile,'utf8').trim()===cacheKey){
     fs.writeSync(fd,JSON.stringify({phase:'user-models-workspace-hit',key:cacheKey})+'\n');
     progress('Reused workspace user models (skip import)',log);
     return {mode:'generated',reused:true,source:'workspace'};
    }
   }catch{}
  }
  // Fast path 2: verified cache in Data/BuildCache/UserModels/<key> (skips 8-min import!).
  if(cacheEntry&&fs.existsSync(path.join(cacheEntry,'nightrelay-usermodels.ok'))&&fs.existsSync(path.join(cacheEntry,'UserModels','manifest.json'))){
   try{
    const st=syncTreeIncremental(path.join(cacheEntry,'UserModels'),dest,{skipNames:new Set(['.usermodels.cachekey'])});
    syncFileIfChanged(path.join(cacheEntry,'UserModels','manifest.json'),path.join(manifestDest,'manifest.json'));
    writeFileIfChanged(wsKeyFile,cacheKey);
    fs.writeSync(fd,JSON.stringify({phase:'user-models-cache-hit',key:cacheKey,sync:st})+'\n');
    progress('Restored cached user models (skip import)',log);
    return {mode:'generated',reused:true,source:'cache'};
   }catch(err){fs.writeSync(fd,'WARNING: user models cache restore failed; re-importing: '+err.message+'\n');}
  }
  const hasMarker=()=>fs.existsSync(marker)&&fs.existsSync(path.join(dir,'manifest.json'));
  // Also accept an already-finished import inside the persistent workspace if its inputs match (or no prior cache exists yet).
  if(cacheKey&&hasMarker()&&fs.existsSync(path.join(base,'.usermodels.cachekey'))){
   try{
    if(fs.readFileSync(path.join(base,'.usermodels.cachekey'),'utf8').trim()===cacheKey){
     const st=syncTreeIncremental(dir,dest,{skipNames:new Set(['.usermodels.cachekey'])});
     syncFileIfChanged(path.join(dir,'manifest.json'),path.join(manifestDest,'manifest.json'));
     writeFileIfChanged(wsKeyFile,cacheKey);
     fs.writeSync(fd,JSON.stringify({phase:'user-models-workspace-recovered',key:cacheKey,sync:st})+'\n');
     progress('Reused completed workspace user models (skip import)',log);
     return {mode:'generated',reused:true,source:'workspace-recovered'};
    }
   }catch{}
  }
  progress('Optional Sketchfab user model import',log);
  try{
   fs.mkdirSync(base,{recursive:true});
   writeFileIfChanged(p.project,JSON.stringify({FileVersion:3,EngineAssociation:e.association,Plugins:[{Name:'PythonScriptPlugin',Enabled:true},{Name:'EditorScriptingUtilities',Enabled:true},{Name:'InterchangeEditor',Enabled:true}]}));
   const args=materialArgs(p,false);
   fs.writeSync(fd,JSON.stringify({phase:'user-models-import',tool:p.editor,args,sourceDir,cacheKey})+'\n');
   const r=execute(p.editor,args,{stdio:['ignore',fd,fd],env:{...process.env,NIGHTRELAY_USER_MODELS_DIR:sourceDir,NIGHTRELAY_USER_MODELS_MARKER:marker}});
   // UE commandlets return exit code 1 on any non-fatal Interchange mesh warning/error even after Python finishes and writes marker + manifest.json.
   if(r.error)throw Error('UserModels commandlet spawn failed: '+r.error);
   if(!hasMarker()){
    throw Error('UserModels commandlet failed: '+r.status+' (marker/manifest missing)');
   }
   if(r.status!==0){
    fs.writeSync(fd,'WARNING: UserModels commandlet exited '+r.status+' (non-fatal Interchange asset warnings), but marker + manifest.json are present; proceeding.\n');
   }
   if(cacheKey)writeFileIfChanged(path.join(base,'.usermodels.cachekey'),cacheKey);
   const st=syncTreeIncremental(dir,dest,{skipNames:new Set(['.usermodels.cachekey'])});
   syncFileIfChanged(path.join(dir,'manifest.json'),path.join(manifestDest,'manifest.json'));
   if(cacheKey&&cacheEntry){
    writeFileIfChanged(wsKeyFile,cacheKey);
    try{
     fs.mkdirSync(cacheRoot,{recursive:true});
     const tmpCache=cacheEntry+'.tmp-'+randomUUID().slice(0,8);
     fs.mkdirSync(tmpCache,{recursive:true});
     fs.cpSync(dir,path.join(tmpCache,'UserModels'),{recursive:true,force:true});
     fs.copyFileSync(marker,path.join(tmpCache,'nightrelay-usermodels.ok'));
     if(fs.existsSync(cacheEntry))fs.rmSync(cacheEntry,{recursive:true,force:true});
     fs.renameSync(tmpCache,cacheEntry);
     for(const old of fs.readdirSync(cacheRoot))if(old!==cacheKey){try{fs.rmSync(path.join(cacheRoot,old),{recursive:true,force:true});}catch{}}
     fs.writeSync(fd,JSON.stringify({phase:'user-models-cache-stored',key:cacheKey})+'\n');
    }catch(cerr){fs.writeSync(fd,'WARNING: user models cache store skipped: '+cerr.message+'\n');}
   }
   fs.writeSync(fd,JSON.stringify({phase:'user-models-staged',sync:st})+'\n');
   return {mode:'generated'};
  }catch(err){fs.writeSync(fd,'WARNING: optional user models skipped; '+err.message+'\n');return {mode:'skipped',reason:err.message};}
 }finally{fs.closeSync(fd);}
}


const uhtLinePattern=/\b(?:UCLASS|USTRUCT|UENUM|UINTERFACE|UPROPERTY|UFUNCTION|GENERATED_BODY|GENERATED_UCLASS_BODY|GENERATED_USTRUCT_BODY)\b|^\s*#\s*include\s+"[^"]*\.generated\.h"/;
function reflectionSignature(text){
 return text.split(/\r?\n/).filter(l=>uhtLinePattern.test(l)).map(l=>l.trim()).join('\n');
}
function hashTreeEntries(baseDir,relPrefix,out,{skipDirNames=new Set(),includeFile=()=>true,transform=null}={}){
 if(!fs.existsSync(baseDir))return;
 const walkTree=(cur,relBase)=>{
  for(const ent of fs.readdirSync(cur,{withFileTypes:true}).sort((a,b)=>a.name<b.name?-1:a.name>b.name?1:0)){
   const rel=relBase?relBase+'/'+ent.name:ent.name;
   const full=path.join(cur,ent.name);
   if(ent.isDirectory()){
    if(skipDirNames.has(ent.name))continue;
    walkTree(full,rel);
   }else if(ent.isFile()&&includeFile(rel,ent.name)){
    const key=relPrefix+'/'+rel;
    if(transform){out.push([key,sha256Hex(transform(fs.readFileSync(full,'utf8')))]);}
    else{out.push([key,shaFile(full)]);}
   }
  }
 };
 walkTree(baseDir,'');
}
export function computeCookInput({sourceDir,suffix,engine,target,root=null}){
 const gameDir=path.join(sourceDir,'game');
 const entries=[];
 hashTreeEntries(path.join(gameDir,'Config'),'Config',entries);
 hashTreeEntries(path.join(gameDir,'Content'),'Content',entries);
 hashTreeEntries(path.join(gameDir,'BuildAssets'),'BuildAssets',entries);
 hashTreeEntries(path.join(gameDir,'Source'),'Source',entries,{includeFile:(rel,name)=>/\.(Build\.cs|Target\.cs)$/i.test(name)});
 hashTreeEntries(path.join(gameDir,'Source'),'SourceReflect',entries,{includeFile:(rel,name)=>/\.h$/i.test(name),transform:reflectionSignature});
 hashTreeEntries(path.join(gameDir,'Plugins'),'Plugins',entries,{skipDirNames:new Set(['Binaries','Intermediate','Saved']),includeFile:(rel,name)=>!/\.cpp$/i.test(name)&&!/\.h$/i.test(name)});
 hashTreeEntries(path.join(gameDir,'Plugins'),'PluginsReflect',entries,{skipDirNames:new Set(['Binaries','Intermediate','Saved']),includeFile:(rel,name)=>/\.h$/i.test(name),transform:reflectionSignature});
 const uproject=path.join(gameDir,'NightRelay.uproject');
 if(fs.existsSync(uproject))entries.push(['NightRelay.uproject',shaFile(uproject)]);
 let userModelsKey='none';
 if(root){
  const rootDataDir=path.join(root,'Data','UserModels');
  const umDir=process.env.NIGHTRELAY_USER_MODELS_DIR||(fs.existsSync(rootDataDir)?rootDataDir:null);
  const umScript=path.join(gameDir,'BuildAssets','user_models_import.py');
  if(umDir&&fs.existsSync(umDir)&&fs.existsSync(umScript)){
   try{userModelsKey=userModelsCacheKey(umDir,umScript,engine);}catch{userModelsKey='unreadable';}
  }
 }
 entries.sort(([a],[b])=>a<b?-1:a>b?1:0);
 return sha256Hex(JSON.stringify(['nr-cook-input-v1',target,engine.version,engine.root,engine.fingerprint,suffix,userModelsKey,entries]));
}
export function bundledUbt(engine){
 const base=path.join(engine.root,'Engine','Binaries'),dll=path.join(base,'DotNET','UnrealBuildTool','UnrealBuildTool.dll');
 const config=path.join(path.dirname(dll),'UnrealBuildTool.runtimeconfig.json'),sdk=path.join(base,'ThirdParty','DotNet');
 try{
  if(!fs.statSync(dll).isFile())return null;
  const ro=JSON.parse(fs.readFileSync(config,'utf8')).runtimeOptions;
  const frameworks=ro.frameworks??(ro.framework?[ro.framework]:[]);
  const runtime=frameworks.find(f=>f.name==='Microsoft.NETCore.App');
  if(!runtime||!/^\d+\.\d+\.\d+(?:[-.][a-zA-Z0-9.-]+)?$/.test(runtime.version))return null;
  const [major,minor]=runtime.version.split('.').map(Number);
  const candidates=fs.readdirSync(sdk,{withFileTypes:true}).filter(x=>x.isDirectory()&&/^\d+\.\d+(?:\.\d+)?$/.test(x.name)).map(x=>x.name).filter(x=>{const v=x.split('.').map(Number);return v[0]===major&&v[1]===minor;}).sort((a,b)=>b.localeCompare(a,undefined,{numeric:true}));
  for(const v of candidates){const dir=path.join(sdk,v,'win-x64'),exe=path.join(dir,'dotnet.exe');if(fs.existsSync(exe))return {exe,dll,dir};}
 }catch{}
 return null;
}
function runFastUbt(e,project,log,{execute=spawnSync}={}){
 const ubt=bundledUbt(e);
 if(!ubt)throw Error('Bundled UnrealBuildTool dotnet runtime not found');
 const args=[ubt.dll,'NightRelay','Win64','Development',`-Project=${project}`,'-WaitMutex','-NoHotReloadFromIDE'];
 progress('Fast C++ build / UBT (skip Cook & Editor)',log);
 const fd=fs.openSync(log,'a');
 try{
  const env={...process.env,DOTNET_ROOT:ubt.dir,DOTNET_ROOT_X64:ubt.dir,DOTNET_MULTILEVEL_LOOKUP:'0',PATH:ubt.dir+path.delimiter+(process.env.PATH??'')};
  fs.writeSync(fd,JSON.stringify({phase:'fast-ubt-start',tool:ubt.exe,args})+'\n');
  const r=execute(ubt.exe,args,{stdio:['ignore',fd,fd],env,cwd:path.dirname(ubt.dll)});
  const hex=uatExitHex(r.status);
  fs.writeSync(fd,JSON.stringify({phase:'fast-ubt-result',status:r.status,hex,signal:r.signal??null,error:r.error?.message??null})+'\n');
  if(r.error||r.status!==0)throw Error('UnrealBuildTool fast build failed ('+r.status+(hex?' / '+hex:'')+'): '+log+' '+(r.error??''));
 }finally{fs.closeSync(fd);}
}
export function canRunFastCpp({target,host,useIncremental,runtimeDir,prevReceipt,cookInput,engine,stage}){
 if(process.env.NIGHTRELAY_FULL_BUILD==='1'||!useIncremental||target!=='windows'||host!=='win32')return false;
 if(!prevReceipt||!cookInput)return false;
 if(prevReceipt.target!==target||prevReceipt.engine!==engine.version||prevReceipt.engineFingerprint!==engine.fingerprint||prevReceipt.engineRoot!==engine.root)return false;
 if(prevReceipt.cookInput!==cookInput)return false;
 if(prevReceipt.transitAssets?.mode!=='generated'||!['rendering-enabled','verified-cache','deferred-to-cook'].includes(prevReceipt.materialMode))return false;
 const paksDir=path.join(runtimeDir,'NightRelay','Content','Paks');
 for(const req of ['NightRelay-Windows.pak','NightRelay-Windows.utoc','NightRelay-Windows.ucas']){
  try{if(!fs.statSync(path.join(paksDir,req)).isFile())return false;}catch{return false;}
 }
 try{
  if(!fs.statSync(path.join(stage,'Project','NightRelay.uproject')).isFile())return false;
  if(!fs.statSync(path.join(stage,'Project','Binaries','Win64')).isDirectory())return false;
 }catch{return false;}
 return true;
}

export function markGeneratedWorkspace(folder,{kind,source,target,tag,createdAt=Date.now()}){
 const name=path.basename(folder),parent=path.dirname(folder);
 if(!['build-stage','build-output-temp'].includes(kind)||!/^[0-9a-f]{64}$/.test(source)||
    !Object.hasOwn(targets,target)||!/^[0-9a-f]{24}$/.test(tag)||!Number.isSafeInteger(createdAt)||createdAt<0||
    (kind==='build-stage'?(path.basename(parent)!=='BuildWork'||name.slice(0,24)!==tag||!/^[0-9a-f]{24}-[0-9a-f]{8}$/.test(name)):
    (path.basename(parent)!=='Releases'||!/^\.ue-[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}$/.test(name))))throw Error('Invalid generated workspace');
 fs.mkdirSync(parent,{recursive:true});
 const stat=fs.lstatSync(parent);
 if(!stat.isDirectory()||stat.isSymbolicLink())throw Error('Generated workspace parent is not a regular directory');
 fs.mkdirSync(folder);
 fs.writeFileSync(path.join(folder,'nightrelay-generated-work.json'),JSON.stringify({schema:1,kind,source,target,tag,createdAt,folder:name}),{flag:'wx'});
}
function runBuildCommand(args){
 if(!['build','launch'].includes(args[0])||!args[1])return main(args);
 const root=path.resolve(args[1]),lock=path.join(root,'.manager-lock');
 // Shared with apply/restore/storage. Do not clear another process' or stale lock.
 fs.mkdirSync(lock);
 try{return main(args);}finally{fs.rmdirSync(lock);}
}
function main([verb,rootArg,target,engineArg,...extraRoots]){if(verb==='netfx-probe')return probeNetFx();if(verb==='earth-probe')return cesiumPlugin(engineInfo(target));if(verb==='earth-mode')return setEarth(rootArg,target,engineArg,extraRoots[0]);if(verb==='earth-status')return earthSettings(rootArg);if(verb==='list')return Object.keys(targets).map(t=>plan(t));if(verb==='plan')return plan(target);if(verb==='engine')return engineInfo(rootArg);if(verb==='windows-build-readiness')return windowsBuildReadiness(engineInfo(rootArg));if(verb==='engines')return discoverEngines(rootArg,{extraRoots:[target,engineArg,...extraRoots].filter(Boolean)});if(verb==='select-engine')return saveSelection(rootArg,target);if(!['build','launch'].includes(verb))throw Error('Expected build or launch');const p=plan(target);if(!p.supportedHost)throw Error(p.requirements);const root=path.resolve(rootArg),a=cli(['status',root]);if(!a)throw Error('No active source');const e=engineInfo(engineArg);const earth=earthSettings(root);const logs=path.join(root,'Logs');fs.mkdirSync(logs,{recursive:true});const log=path.join(logs,'UE-'+target+'-'+Date.now()+'.log');
let checkedToolchain=false;
const ensureToolchain=()=>{
 if(process.platform!=='win32'||checkedToolchain)return;
 const ready=phaseTime(log,'windows-toolchain',()=>windowsBuildReadiness(e));
 if(!ready.ready)throw Error(ready.note+'\n'+ready.missing.join('\n'));
 checkedToolchain=true;
};
let ranNetfx=false;
const ensureBuildNetFx=()=>{
 if(ranNetfx||process.platform!=='win32')return;
 progress('Windows .NET Framework SDK preflight',log);
 const info=phaseTime(log,'windows-framework-sdk',()=>probeNetFx());
 fs.appendFileSync(log,JSON.stringify({phase:'netfx-preflight',...info})+'\n');
 requireNetFxForBuild(info);
 if(info.status==='probe-unavailable')fs.appendFileSync(log,'WARNING: NetFx SDK registry check unavailable; UBT will check actual rules.\n');
 ranNetfx=true;
};
let installedPlugin=null;
if(process.platform==='win32'&&(earth.enabled===true)){
 // If measured-world setup would download or build anything, fail early on
 // an incomplete toolchain. A valid already-packaged launch skips the check.
 try{installedPlugin=cesiumPlugin(e);}catch{ensureToolchain();ensureBuildNetFx();}
}
const measured=installedPlugin?{plugin:installedPlugin,cesiumStatus:'available',prepared:false}:ensureMeasuredPlugin(root,e,earth,log);let plugin=measured.plugin,cesiumStatus=measured.cesiumStatus;requireMeasuredPlugin(target,earth,plugin,cesiumStatus);const vehicle=process.env.NIGHTRELAY_CHAOS==='0'?null:discoverVehicle(e.root,root);const character=null;const cfg=buildConfig();
const suffix=(cfg==='Shipping'?':shipping':'')+(process.env.NIGHTRELAY_EOS==='1'?':eos-client-v1':'')+(process.env.NIGHTRELAY_STEAM==='1'?':steam-v1':'')+(character?':character:'+character.fingerprint:':rocketbox-gnm-479')+(plugin?':cesium:'+plugin.fingerprint:':local')+(process.env.NIGHTRELAY_RDG==='1'?':rdg':':cpu')+(process.env.NIGHTRELAY_MASS==='1'?':mass':':nomass')+(vehicle?':vehicle:'+vehicle.fingerprint:process.env.NIGHTRELAY_CHAOS==='1'?':chaos':':walk');
const tag=buildIdentity(a.id+suffix,e,target),digest=nativeTag(manifestAt(root,a.id),suffix,e,target);
const useIncremental=process.env.NIGHTRELAY_CLEAN_BUILD!=='1';
const runtimeDir=path.join(root,'Runtime',target);
let prevReceipt=null;
if(useIncremental&&fs.existsSync(path.join(runtimeDir,'nightrelay-build.json'))){
 try{prevReceipt=JSON.parse(fs.readFileSync(path.join(runtimeDir,'nightrelay-build.json'),'utf8'));}catch{}
}
let cache=useIncremental?runtimeDir:path.join(root,'Releases','UE-'+a.version+'-'+target+'-'+tag);
let reuse=null,buildMode='reused';
if(useIncremental&&process.env.NIGHTRELAY_FORCE_REBUILD!=='1'&&prevReceipt){
 try{
  if(prevReceipt.target===target&&prevReceipt.engine===e.version&&prevReceipt.engineFingerprint===e.fingerprint&&prevReceipt.engineRoot===e.root&&prevReceipt.source===a.id&&prevReceipt.tag===tag&&prevReceipt.nativeInput===digest){
   reuse={output:artifact(target,runtimeDir),cache:runtimeDir,source:prevReceipt.source,reason:'runtime-exact',transitAssets:prevReceipt.transitAssets};
  }
 }catch{}
}
if(!reuse&&process.env.NIGHTRELAY_FORCE_REBUILD!=='1'){
 reuse=findReusableRelease({root,cache:path.join(root,'Releases','UE-'+a.version+'-'+target+'-'+tag),tag,active:a,engine:e,target,suffix,digest,artifact,exactOnly:verb==='build'});
}
let output=reuse?.output,transitAssets=reuse?.transitAssets;
if(reuse)cache=reuse.cache;
if(!output){
 ensureToolchain();ensureBuildNetFx();
 const stage=useIncremental?path.join(root,'Data','BuildWorkspace',target):path.join(root,'BuildWork',tag+'-'+randomUUID().slice(0,8));
 const out=useIncremental?path.join(stage,'StagedOut'):path.join(root,'Releases','.ue-'+randomUUID());
 if(useIncremental){fs.mkdirSync(stage,{recursive:true});fs.mkdirSync(out,{recursive:true});}
 else markGeneratedWorkspace(stage,{kind:'build-stage',source:a.id,target,tag});
 let failureLogOffset=0;
 try{
  if(!useIncremental)markGeneratedWorkspace(out,{kind:'build-output-temp',source:a.id,target,tag});
  progress(useIncremental?'Syncing incremental project deltas':'Preparing isolated project',log);
  const project=phaseTime(log,'stage-project',()=>stageProject(a.dir,path.join(stage,'Project'),e,plugin,vehicle,character,a.version));
  fs.appendFileSync(log,JSON.stringify({phase:'build-mode',incremental:useIncremental,workspace:stage,runtimeDir:cache})+'\n');
  fs.appendFileSync(log,JSON.stringify({phase:'observed-world',cesium:plugin?.version??null,cesiumStatus,character:character?.mesh??'Rocketbox-GNM'})+'\n');
  fs.appendFileSync(log,JSON.stringify({phase:'vehicle-template',template:vehicle?.folder??null,pawn:vehicle?.classPath??null})+'\n');
  progress('Checking installed UE header compatibility',log);
  const preflight=checkCompileSource(path.dirname(project),e.root);
  fs.appendFileSync(log,JSON.stringify({phase:'compile-preflight',...preflight})+'\n');
  if(preflight.errors.length)throw Error('UE source preflight failed:\n'+preflight.errors.join('\n'));
  const cookInput=phaseTime(log,'cook-input',()=>computeCookInput({sourceDir:a.dir,suffix,engine:e,target,root}));
  const fastCpp=canRunFastCpp({target,host:process.platform,useIncremental,runtimeDir,prevReceipt,cookInput,engine:e,stage});
  fs.appendFileSync(log,JSON.stringify({phase:'fast-cpp-decision',fastCpp,cookInput,prevCookInput:prevReceipt?.cookInput??null,fullOverride:process.env.NIGHTRELAY_FULL_BUILD==='1'})+'\n');
  if(fastCpp){
   buildMode='fast-cpp';
   failureLogOffset=fs.statSync(log).size;
   phaseTime(log,'fast-cpp-ubt',()=>runFastUbt(e,project,log));
   const srcBin=path.join(stage,'Project','Binaries','Win64'),dstBin=path.join(runtimeDir,'NightRelay','Binaries','Win64');
   const builtExe=path.join(srcBin,'NightRelay.exe');
   if(!fs.existsSync(builtExe)||!hasMagic(builtExe,'4d5a'))throw Error('Fast C++ build did not produce a valid NightRelay.exe');
   if(cli(['status',root]).id!==a.id)throw Error('Active source changed during fast build');
   progress('Mirroring compiled binary into Runtime folder',log);
   const synced=[];
   phaseTime(log,'mirror-binary',()=>{
    fs.mkdirSync(dstBin,{recursive:true});
    for(const binName of ['NightRelay.exe','NightRelay.pdb','tbb12.dll','tbbmalloc.dll']){
     const sp=path.join(srcBin,binName),dp=path.join(dstBin,binName);
     if(fs.existsSync(sp)&&syncFileIfChanged(sp,dp))synced.push(binName);
    }
   });
   fs.appendFileSync(log,JSON.stringify({phase:'fast-cpp-mirror',synced})+'\n');
   transitAssets=prevReceipt.transitAssets;
   const receipt=JSON.stringify({tag,source:a.id,version:a.version,nativeInput:digest,cookInput,buildMode:'fast-cpp',engine:e.version,engineRoot:e.root,engineFingerprint:e.fingerprint,target,cesium:plugin,materialMode:prevReceipt.materialMode,transitAssets},null,2);
   writeFileIfChanged(path.join(runtimeDir,'nightrelay-build.json'),receipt);
   cache=runtimeDir;output=artifact(target,runtimeDir);
  }else{
   buildMode='full';
   failureLogOffset=fs.statSync(log).size;
   phaseTime(log,'turnkey',()=>runUat(e,['Turnkey','-command=VerifySdk',`-platform=${p.ue}`,`-project=${project}`,'-unattended','-utf8output'],log));
   failureLogOffset=fs.statSync(log).size;
   const generated=phaseTime(log,'generated-assets',()=>prepareGeneratedAssets(root,stage,e,log));
   const materialMode=generated.materialMode;transitAssets=generated.transitAssets;
   failureLogOffset=fs.statSync(log).size;
   phaseTime(log,'build-cook-package',()=>runUat(e,uatArgs(target,process.platform,project,out,cfg),log));
   artifact(target,out);
   if(cli(['status',root]).id!==a.id)throw Error('Active source changed during build');
   const receipt=JSON.stringify({tag,source:a.id,version:a.version,nativeInput:digest,cookInput,buildMode:'full',engine:e.version,engineRoot:e.root,engineFingerprint:e.fingerprint,target,cesium:plugin,materialMode,transitAssets},null,2);
   if(useIncremental){
    progress('Mirror-syncing deltas into Runtime folder',log);
    const mirrorStats=phaseTime(log,'mirror-runtime',()=>syncTreeIncremental(out,runtimeDir,{skipNames:new Set(['nightrelay-build.json'])}));
    fs.appendFileSync(log,JSON.stringify({phase:'runtime-mirror-sync',runtimeDir,...mirrorStats})+'\n');
    writeFileIfChanged(path.join(runtimeDir,'nightrelay-build.json'),receipt);
    cache=runtimeDir;output=artifact(target,runtimeDir);
   }else{
    fs.writeFileSync(path.join(out,'nightrelay-build.json'),receipt);
    if(fs.existsSync(cache)){const backup=cache+'-old-'+randomUUID().slice(0,8);fs.renameSync(cache,backup);}
    fs.renameSync(out,cache);output=artifact(target,cache);
    for(const cleanup of [path.join(cache,'nightrelay-generated-work.json'),stage]){try{fs.rmSync(cleanup,{recursive:cleanup===stage,force:true});}catch(cleanupError){fs.appendFileSync(log,JSON.stringify({phase:'generated-work-cleanup-deferred',folder:path.basename(cleanup),code:cleanupError.code??'unknown'})+'\n');}}
   }
  }
 }catch(err){const buildText=fs.existsSync(log)?fs.readFileSync(log).subarray(failureLogOffset).toString('utf8'):'';const compiler=compilerDiagnostics(buildText);if(compiler.count)fs.appendFileSync(log,'\n'+JSON.stringify({phase:'compiler-diagnostics',...compiler})+'\n');const brief=compiler.items.map(x=>`${x.file}${x.line?':'+x.line:''} ${x.code}: ${x.message}${x.hint?' ['+x.hint+']':''}`).join('\n');const diagnostic=explainNetFxFailure(buildText);const massFailure=process.env.NIGHTRELAY_MASS==='1'&&isMassBuildFailure(buildText);throw Error((massFailure?'NIGHTRELAY_MASS_BUILD_FAILURE\n':'')+(diagnostic?netfxMissingTag+'\n'+diagnostic+'\n':'')+(brief?'Compiler diagnostics ('+compiler.count+' unique):\n'+brief+'\n':'')+err.message+'; retained build workspace: '+stage+'; log: '+log);}
}
progress(reuse?'Verified existing package / '+reuse.reason:'Packaged artifact verified',fs.existsSync(log)?log:'');return {output,cache,log,version:a.version,engine:e.version,engineRoot:e.root,engineFingerprint:e.fingerprint,cesium:plugin?.version??null,cesiumStatus,earthPreview:earth.enabled,transitAssets,measuredWorld:{requested:earth.enabled===true,prepared:measured.prepared,diagnostic:measured.diagnostic??path.join(root,'Logs','Cesium-setup-latest.log')},status:'packaged-artifact-present',buildMode,reused:!!reuse,reuseReason:reuse?.reason??null,packageSource:reuse?.source??a.id};}
if(process.argv[1]&&path.resolve(process.argv[1])===fileURLToPath(import.meta.url)){try{console.log(JSON.stringify(runBuildCommand(process.argv.slice(2))));}catch(e){console.error(e.stack);process.exitCode=1;}}
