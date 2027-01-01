import assert from 'node:assert/strict';
import fs from 'node:fs';
import {parseNetFxRegistry,probeNetFx,explainNetFxFailure,requireNetFxForBuild} from './netfx.mjs';
const data='HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Microsoft SDKs\\NETFXSDK\\4.8\r\n    KitsInstallationFolder    REG_SZ    C:\\Program Files (x86)\\Windows Kits\\NETFXSDK\\4.8\\\r\nHKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Microsoft SDKs\\NETFXSDK\\4.5\r\n    KitsInstallationFolder    REG_SZ    C:\\old\\\r\n';
assert.equal(parseNetFxRegistry(data).length,1);
let calls=[];let r=probeNetFx({host:'win32',execute:(exe,args)=>{calls.push(args);return {status:args.at(-1)==='/reg:64'?1:0,stdout:data}},isDirectory:p=>p.includes('4.8'),isFile:p=>p.endsWith('Lib\\um\\x64\\mscoree.lib')});assert.equal(r.status,'found');assert.equal(calls.length,2);assert.equal(r.candidates[0].view,'32');
assert.equal(probeNetFx({host:'win32',execute:()=>({status:1}),isDirectory:()=>false}).status,'not-detected');
assert.equal(probeNetFx({host:'win32',execute:()=>({status:0,stdout:data}),isDirectory:()=>false}).status,'invalid-path');
assert.equal(probeNetFx({host:'win32',execute:()=>({status:null,error:new Error('timeout')})}).status,'probe-unavailable');
assert.equal(probeNetFx({host:'linux',execute:()=>{throw Error('unexpected')}}).status,'not-applicable');
assert.match(explainNetFxFailure("Unable to instantiate module 'SwarmInterface': Could not find NetFxSDK install dir"),/4\.8 SDK/);assert.equal(explainNetFxFailure('Other failure'),null);
console.log('PASS NetFxSDK registry views, versions, missing/invalid paths, timeout, diagnostic mapping (fixtures)');

assert.throws(()=>requireNetFxForBuild({status:'not-detected'}),/NIGHTRELAY_NETFXSDK_MISSING/);
assert.throws(()=>requireNetFxForBuild({status:'invalid-path'}),/4\.8 SDK/);
assert.equal(requireNetFxForBuild({status:'probe-unavailable'}).status,'probe-unavailable');
assert.equal(probeNetFx({host:'win32',execute:()=>({status:1,stderr:'ERROR: Access is denied.'})}).status,'probe-unavailable');
assert.equal(requireNetFxForBuild({status:'found'}).status,'found');

const build=fs.readFileSync(new URL('./build.mjs',import.meta.url),'utf8');
assert(build.includes('if(!output){ensureToolchain();ensureBuildNetFx();const stage='));
assert(build.indexOf('requireNetFxForBuild(info)')<build.indexOf("if(!output){ensureToolchain();"));
const env=fs.readFileSync(new URL('./BuildEnvironment.ps1',import.meta.url),'utf8');
assert.match(env,/Get-AuthenticodeSignature/);
assert.match(env,/Windows \.NET Framework SDK verification/);
console.log('PASS mandatory SDK check occurs before staging/material generation and preserves the original build-cache path');

// Only root KitsInstallationFolder with real headers and the 64-bit import
// library is a usable Win64 SDK; a tools folder alone is not.
const toolsOnly=String.raw
  `HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Microsoft SDKs\NETFXSDK\4.8
    InstallationFolder    REG_SZ    C:\SDK tools\
HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Microsoft SDKs\NETFXSDK\4.8\WinSDK-NetFx40Tools-x64
    InstallationFolder    REG_SZ    C:\Tools\
    KitsInstallationFolder    REG_SZ    C:\Unexpected`;
assert.equal(parseNetFxRegistry(toolsOnly).length,0);
const probe=(text,isDirectory,isFile)=>probeNetFx({host:'win32',execute:()=>({status:0,stdout:text}),isDirectory,isFile});
assert.equal(probe(toolsOnly,()=>true,()=>true).status,'not-detected');
assert.equal(probe(data,p=>!p.endsWith('Include\\um'),()=>true).status,'invalid-path');
assert.equal(probe(data,()=>true,()=>false).status,'invalid-path');
assert.equal(probe(data,()=>true,p=>p.endsWith('x64\\mscoree.lib')).status,'found');
assert.equal(probe(data.replace(/4\.8/g,'4.8.1'),()=>true,()=>true).status,'found');
console.log('PASS root NetFxSDK registry, UM include and x64 import library distinguish partial installations');

const jpDenied=Buffer.from('83478389815b3a208341834e835a835882aa8b9194db82b382ea82dc82b582bd8142','hex');
assert.equal(probeNetFx({host:'win32',execute:()=>({status:1,stderr:jpDenied})}).status,'probe-unavailable');
assert.equal(probe(Buffer.from(data),()=>true,()=>true).status,'found');
console.log('PASS raw redirected output and Japanese CP932 registry denial are distinct from missing SDK');
