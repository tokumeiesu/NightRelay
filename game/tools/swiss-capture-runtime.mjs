
import {readFile,lstat,mkdir,mkdtemp,rm,rename} from 'node:fs/promises';
import {resolve,isAbsolute} from 'node:path';
import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {fileURLToPath} from 'node:url';
import {atomic,sha,get} from './import-map.mjs';
import {discoverSwissCapture,swissFrameMetadata} from './swiss-capture.mjs';
const child=promisify(execFile),scale=2**17;
const prep=fileURLToPath(new URL('./swiss-capture-prep.py',import.meta.url));
const cache='swiss-photo-chips-v1';
const legacyPrep=new Set(['7bd0117e46a8970be9bc2f3aec56eb745af11ec6142dc59544660ec97f22e926','ee32c7ecf94a6eaa2f584e6f2ab84a39b82759d49f8b25e9eab5ff4e6f6d0182','ba09448388d5eb0fc6b24cf10457e16a04d0d6b3428a509a292232e8aebe9987']);
const key=p=>'17-'+p.x+'-'+p.y;
export function swissPhotoEligible(p){
 if(p?.z!==17||!Number.isInteger(p.x)||!Number.isInteger(p.y)||p.x<0||p.y<0||p.x>=scale||p.y>=scale)return false;
 const lon=(p.x+.5)/scale*360-180,lat=Math.atan(Math.sinh(Math.PI*(1-2*(p.y+.5)/scale)))*180/Math.PI;
 // Swiss collection envelope (includes edge coordinates in neighbouring
 // countries only if the official search returns verified overlap).
 return lat>=45.75&&lat<=47.87&&lon>=5.85&&lon<=10.55;
}
async function bounded(file,max){
 const s=await lstat(file);if(!s.isFile()||s.size<1||s.size>max)throw Error('capture cache file size');
 const b=await readFile(file);if(b.length!==s.size)throw Error('capture cache file changed size');return b;
}
function tag(frames){
 return 'survey '+frames.length+' source exposures';
}
async function run(name,out){
 const py=process.env.NIGHTRELAY_CAPTURE_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON;
 if(!py||!isAbsolute(py))return {status:'runtime missing'};
 try{await child(py,['-B',prep,name,out],{timeout:68000,maxBuffer:30000,windowsHide:true});return {}}
 catch(e){return {status:'original camera preparation failed',detail:String(e.stderr??e.message).slice(0,600)}}
}
export async function swissPrepared(dir,p,{readOnly=false,now=Date.now,fetch=get,validate=()=>true,execute=run,discover=discoverSwissCapture}={}){
 if(process.env.NIGHTRELAY_SWISS_RAW==='0'||!swissPhotoEligible(p))return {status:'no calibrated coverage'};
 const root=resolve(dir,cache),slot=resolve(root,key(p)),state=resolve(root,key(p)+'.state.json');
 let legacy=null;
 try{
  const fd=await bounded(resolve(slot,'descriptor.json'),24500),d=JSON.parse(fd);
  const stable=JSON.parse(await bounded(resolve(slot,'verified.json'),3000));
  if(stable.file===sha(fd)&&validate(d,p)&&stable.until>now()){
   const available={raw:fd,folder:slot,status:tag(d.views)};
   if(stable.logic===sha(await readFile(prep)))return available;
   if(legacyPrep.has(stable.logic))legacy=available;
  }
 }catch{}
 try{
  const rec=JSON.parse(await bounded(state,1500));
  if(typeof rec.status==='string'&&rec.until>now()&&rec.until<now()+86400001)
   return legacy??{status:rec.status};
 }catch{}
 if(process.env.NIGHTRELAY_OFFLINE==='1')return legacy??{status:'no cached original camera coverage'};
 if(readOnly)return {pending:true,status:'original aerial catalog pending'};
 await mkdir(root,{recursive:true});let temp=null;
 const stop=async(status,minutes=45)=>{
  await atomic(state,JSON.stringify({status,until:now()+minutes*60000}));
  return legacy??{status};
 };
 try{
  const result=await discover(dir,p,{fetch,now});
  const options=result?.groups??[],group=options[0],mixed=result?.temporal;
  const date=mixed?.date??group?.date;
  if(!date||!(mixed?.frames?.length>=3||group?.frames?.length>=2))
   return stop(result?.state==='no calibrated coverage'?'no oriented original photo overlap':'original aerial catalog unavailable',result?.state==='no calibrated coverage'?540:90);
  temp=await mkdtemp(resolve(root,'.prepare-'));
  const name=resolve(temp,'request.json');
  const older=options.find(g=>g?.frames?.length>=2&&g.date.slice(0,4)!==date.slice(0,4)&&g.date<date);
  const ranked=(mixed?.frames?.length>=3?mixed.frames:[...group.frames.slice(0,older?6:8),...(older?.frames?.slice(0,2)??[])]).slice(0,8);
  const candidates=await Promise.allSettled(ranked.map(async f=>({...f,
     metadataBase64:(await swissFrameMetadata(dir,f,{fetch})).toString('base64')})));
  let frames=candidates.filter(r=>r.status==='fulfilled').map(r=>r.value);
  const first=frames.filter(f=>f.date===date),validMixed=mixed&&first.length>=1&&frames.length>=3&&frames.some(f=>f.date<date);
  if(!validMixed&&first.length<2)return stop('could not read confirmed camera calibration',20);
  const haveEarlier=older&&frames.filter(f=>f.date===older.date).length>=2;
  if(!validMixed&&!haveEarlier)frames=first;
  await atomic(name,JSON.stringify({patch:p,date,...(validMixed?{coordinateEpochs:true}:haveEarlier?{alternateDate:older.date}:{}),frames}));
  const progress=await execute(name,temp);
  if(progress?.status){if(progress.detail)console.warn(progress.detail);return stop(progress.status,30);}
  const path=resolve(temp,'descriptor.json'),b=await bounded(path,24500),d=JSON.parse(b);
  if(!validate(d,p)||d?.framing!=='image-crop-v1'||!Array.isArray(d.views)||d.views.length<2||d.views.length>8||!d.views.every(v=>/^view-[0-7]\.jpg$/.test(v.file)))
    return stop('original camera calibration failed validation');
  for(const row of d.views)
   if(sha(await bounded(resolve(temp,row.file),8*1024*1024))!==row.sha256)throw Error('image chip SHA-256');
  await rm(resolve(temp,'support'),{recursive:true,force:true});
  await rm(name,{force:true});
  await atomic(resolve(temp,'verified.json'),JSON.stringify({file:sha(b),logic:sha(await readFile(prep)),until:now()+14*86400000}));
  await rm(slot,{recursive:true,force:true});
  await rename(temp,slot);temp=null;await rm(state,{force:true});
  return {raw:b,folder:slot,status:tag(d.views)};
 }catch{return stop('could not obtain oriented original photos',30);}
 finally{if(temp)await rm(temp,{recursive:true,force:true}).catch(()=>{});}
}
