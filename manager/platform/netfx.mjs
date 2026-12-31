// Windows .NET Framework SDK discovery (separate from the modern .NET runtime).
import fs from 'node:fs';
import path from 'node:path';
import {spawnSync} from 'node:child_process';
export const netfxAdvice='Choose Microsoft .NET Framework 4.8 Developer Pack in NIGHT RELAY, or use Visual Studio Installer > Modify > Individual components: install .NET Framework 4.8 SDK (Microsoft.Net.Component.4.8.SDK) and its targeting pack; 4.8.1 SDK can also be installed. Restart Night Relay and retry. The .NET runtime / modern .NET SDK alone is not sufficient.';
export function parseNetFxRegistry(text){
 // reg.exe /s also lists InstallationFolder for NETFX 4.x Tools. That
 // location can exist with no UE-loadable kit. Accept root kit records only.
 const found=[];let version=null;
 for(const line of String(text??'').split(/\r?\n/)){
  const k=line.match(/^\s*HKEY_.*\\NETFXSDK\\(\d+\.\d+(?:\.\d+)?)\s*$/i);
  if(/^\s*HKEY_/i.test(line)){version=k?.[1]??null;continue;}
  const v=line.match(/^\s*(KitsInstallationFolder|InstallationFolder)\s+REG_(?:SZ|EXPAND_SZ)\s+(.+?)\s*$/i);
  if(v&&version&&/^KitsInstallationFolder$/i.test(v[1])){const [major,minor]=version.split('.').map(Number);if(major>4||(major===4&&minor>=6))found.push({version,folder:v[2],value:v[1]});}
 }
 return found;
}
export const netfxMissingTag='NIGHTRELAY_NETFXSDK_MISSING';
function readRegistryText(value){
 // Redirected Japanese reg.exe can still write CP932 instead of UTF-8.
 if(!Buffer.isBuffer(value))return String(value??'');
 const utf=value.toString('utf8');
 if(!utf.includes('\uFFFD'))return utf;
 try{return new TextDecoder('shift_jis',{fatal:true}).decode(value);}catch{return utf;}
}
export function probeNetFx({host=process.platform,execute=spawnSync,isDirectory=p=>{try{return fs.statSync(p).isDirectory()}catch{return false}},isFile=p=>{try{const s=fs.statSync(p);return s.isFile()&&s.size>0}catch{return false}},env=process.env}={}){
 if(host!=='win32')return {status:'not-applicable',candidates:[],queries:[]};
 const exe=path.win32.join(env.SystemRoot||'C:\\Windows','System32','reg.exe');
 const queries=[],candidates=[];
 for(const view of ['64','32']){
  const r=execute(exe,['query','HKLM\\SOFTWARE\\Microsoft\\Microsoft SDKs\\NETFXSDK','/s','/reg:'+view],{encoding:'buffer',windowsHide:true,timeout:10000});
  // reg.exe uses code 1 for a missing key. Do not treat an explicit
  // access error or an executable/timeout failure as an absent component.
  const denied=/access is denied|permission denied|アクセスが拒否|アクセスを拒否/i.test(readRegistryText(r.stderr));
  const error=r.error?.message??(denied?'registry access denied':null);
  queries.push({view,status:r.status,error});
  if(r.status!==0||r.error)continue;
  for(const c of parseNetFxRegistry(readRegistryText(r.stdout))){
   const folder=c.folder.replace(/%([^%]+)%/g,(m,k)=>env[Object.keys(env).find(x=>x.toLowerCase()===k.toLowerCase())]??m);
   const exists=path.win32.isAbsolute(folder)&&isDirectory(folder);
   const include=exists&&isDirectory(path.win32.join(folder,'Include','um'));
   const lib64=exists&&isFile(path.win32.join(folder,'Lib','um','x64','mscoree.lib'));
   candidates.push({...c,folder,view,exists,include,lib64});
  }
 }
 const known=queries.every(q=>!q.error&&(q.status===0||q.status===1));
 const status=candidates.some(x=>x.exists&&x.include&&x.lib64)?'found':
  !known?'probe-unavailable':candidates.length?'invalid-path':'not-detected';
 return {status,candidates,queries,advice:status==='found'?null:netfxAdvice};
}
export function requireNetFxForBuild(info){
 if(info.status==='not-detected'||info.status==='invalid-path')
  throw Error(netfxMissingTag+'\n'+netfxAdvice);
 return info;
}
export function explainNetFxFailure(text){return /Could not find NetFxSDK install dir|Unable to instantiate module ['"]SwarmInterface['"][^\r\n]*NetFxSDK/i.test(text)?netfxAdvice:null;}
