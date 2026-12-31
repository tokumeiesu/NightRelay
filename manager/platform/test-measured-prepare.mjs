import assert from 'node:assert/strict';
import fs from 'node:fs';import os from 'node:os';import path from 'node:path';
import {ensureMeasuredPlugin} from './build.mjs';
const root=fs.mkdtempSync(path.join(os.tmpdir(),'nr-prepare-')),log=path.join(root,'build.log'),e={root:path.join(root,'UE')},auto={mode:'auto'},preview={enabled:true,lat:35,lon:139};
try{
 let ready=false,calls=[];const plugin={version:'fixture'},probe=()=>{if(!ready)throw Error('missing');return plugin;};
 const execute=(bin,args,options)=>{calls.push({bin,args,options});if(args.includes('--version'))return {status:0};assert(args.includes('-B'));assert.equal(options.env.PYTHONDONTWRITEBYTECODE,'1');ready=true;return {status:0,stdout:'{"status":"ready"}'};};
 const opts={host:'win32',probe,execute,env:{}};
 assert.equal(ensureMeasuredPlugin(root,e,{mode:'local'},log,opts).plugin,null);assert.equal(calls.length,0);
 assert.equal(ensureMeasuredPlugin(root,e,auto,log,opts).plugin,null);assert.equal(calls.length,0);
 assert.equal(ensureMeasuredPlugin(root,e,preview,log,{...opts,host:'linux'}).plugin,null);assert.equal(calls.length,0);
 assert.equal(ensureMeasuredPlugin(root,e,preview,log,{...opts,env:{NIGHTRELAY_DISABLE_CESIUM_SETUP:'1'}}).plugin,null);assert.equal(calls.length,0);
 assert.equal(ensureMeasuredPlugin(root,e,preview,log,opts).plugin,plugin);assert.equal(calls.length,2);
 assert.equal(ensureMeasuredPlugin(root,e,preview,log,opts).prepared,false);assert.equal(calls.length,2);
 ready=false;const failed=ensureMeasuredPlugin(root,e,preview,log,{...opts,execute:(b,a)=>a.includes('--version')?{status:0}:{status:1,stdout:'{"status":"blocked","note":"native failed"}'}});assert.equal(failed.plugin,null);assert.match(failed.cesiumStatus,/native failed/);
 console.log('PASS direct CLI preparation / existing plugin / explicit local / disabled / failure / no bytecode');
}finally{fs.rmSync(root,{recursive:true,force:true});}
