import assert from 'node:assert/strict';import fs from 'node:fs';import os from 'node:os';import path from 'node:path';import {runUat,bundledUat,uatExitHex} from './build.mjs';
const root=fs.mkdtempSync(path.join(os.tmpdir(),'nr-uat-'));
try{
 const engine={root,uat:path.join(root,'Engine','Build','BatchFiles','RunUAT.bat')};const dir=path.join(root,'Engine','Binaries','DotNET','AutomationTool');const sdk=path.join(root,'Engine','Binaries','ThirdParty','DotNet','10.0','win-x64');fs.mkdirSync(dir,{recursive:true});fs.mkdirSync(sdk,{recursive:true});fs.writeFileSync(path.join(dir,'AutomationTool.dll'),'fixture');fs.writeFileSync(path.join(dir,'AutomationTool.runtimeconfig.json'),JSON.stringify({runtimeOptions:{framework:{name:'Microsoft.NETCore.App',version:'10.0.0'}}}));fs.writeFileSync(path.join(sdk,'dotnet.exe'),'fixture');const log=path.join(root,'uat.log');
 assert.equal(uatExitHex(3221225794),'0xC0000142');assert.equal(uatExitHex(-1073741502),'0xC0000142');assert.equal(bundledUat(engine).dir,sdk);
 const args=['BuildCookRun','-project=C:\\space dir\\game.uproject'];const run=(statuses,output=false,host='win32')=>{let i=0;const calls=[];const execute=(tool,argv,opts)=>{calls.push({tool,argv,opts});if(output)fs.writeSync(opts.stdio[1],'compiler output\n');return {status:statuses[i++]};};let error;try{runUat(engine,args,log,{host,execute,pause:()=>{}})}catch(e){error=e;}return {calls,error};};
 let r=run([3221225794,0]);assert.equal(r.error,undefined);assert.equal(r.calls.length,2);assert.equal(r.calls[1].tool,path.join(sdk,'dotnet.exe'));assert.deepEqual(r.calls[1].argv.slice(1),args);assert.equal(r.calls[1].opts.env.DOTNET_ROOT,sdk);
 r=run([-1073741502,6]);assert.equal(r.calls.length,2);assert.match(r.error.message,/failed \(6/);
 r=run([6,0]);assert.equal(r.calls.length,1);assert.ok(r.error);
 r=run([3221225794,0],true);assert.equal(r.calls.length,1);assert.ok(r.error);
 r=run([3221225794,0],false,'linux');assert.equal(r.calls.length,1);assert.ok(r.error);
 fs.unlinkSync(path.join(sdk,'dotnet.exe'));assert.equal(bundledUat(engine),null);r=run([3221225794,0]);assert.equal(r.calls.length,2);assert.equal(r.calls[0].tool,r.calls[1].tool);assert.equal(r.error,undefined);
 r=run([3221225794,3221225794,0]);assert.equal(r.calls.length,3);assert.equal(r.error,undefined);
 r=run(Array(4).fill(3221225794));assert.equal(r.calls.length,4);assert.match(r.error.message,/DLL initialization failed/);
 assert.match(fs.readFileSync(log,'utf8'),/outputBytes/);console.log('PASS UAT startup recovery, signed and unsigned status, real failures, no output gate, bounded retry, missing runtime and Linux');
}finally{fs.rmSync(root,{recursive:true,force:true});}
