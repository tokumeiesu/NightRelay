// Only downloadable original exposures from the GSI survey may pass here.
// Catalogue centres and orthorectified reference tiles never supply stereo.
import {isJapanPhoto} from './jp-photo-region.mjs';
import {lstat,readFile,mkdir,mkdtemp,rename,rm} from 'node:fs/promises';
import {resolve,isAbsolute} from 'node:path';
import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {fileURLToPath} from 'node:url';
import {get,sha,atomic} from './import-map.mjs';
import {gsiOriginalCatalogue} from './gsi-original-catalog.mjs';
import {gsiBuildingFootprints} from './gsi-building-footprints.mjs';
import {tileCenter,jpegSize} from './window.mjs';
import {swissPrepared,swissPhotoEligible} from './swiss-capture-runtime.mjs';
const prep=fileURLToPath(new URL('./gsi-ground-calibrate.py',import.meta.url));
const api='service.gsi.go.jp',tiles='cyberjapandata.gsi.go.jp', png=Buffer.from([137,80,78,71,13,10,26,10]);
const pathBase='https://'+api+'/map-photos/';
const valid=p=>p?.z===17&&[p.x,p.y].every(x=>Number.isInteger(x)&&x>=2&&x<131070);
const tier=(p)=>{const c=tileCenter(p);return isJapanPhoto(c.lat,c.lon);};
const maxOriginal=30, maxDownloadBytes=112*1024*1024;
const pending={pending:true,status:'GSI original photographs pending'};
const size=(v,l,h)=>Number.isFinite(v)&&l<=v&&v<=h;
async function bytes(path,max){const s=await lstat(path);if(!s.isFile()||!size(s.size,1,max))throw Error('GSI file size');const b=await readFile(path);if(s.size!==b.length)throw Error('GSI changing file');return b;}
export function originalDimensions(b){
 if(!Buffer.isBuffer(b)||b.length<12||b.length>8e6||b[0]!==255||b[1]!==216||b.at(-2)!==255||b.at(-1)!==217)return null;
 for(let i=2;i+9<b.length;){
  if(b[i++]!==255)return null;
  while(i<b.length&&b[i]===255)i++;
  const token=b[i++];if(token===0xda||token===0xd9||i+2>b.length)return null;
  const n=b.readUInt16BE(i);if(n<2||i+n>b.length)return null;
  if([0xc0,0xc1,0xc2].includes(token)&&n>=8){
    const h=b.readUInt16BE(i+3),w=b.readUInt16BE(i+5);
    return w>=950&&h>=950&&w*h<=32000000?{w,h}:null;
  }
  i+=n;
 }
 return null;
}
export function officialSource(item,raw){
 const d=JSON.parse(raw)?.results;
 if(!d||d.specification_id!==item.id||d.search_date!==item.date||d.planning_organization!=='国土地理院'||
   d.is_image_standard!==true||d.picture_type_id!==2||d.color_type_id!==2||!size(d.photo_altitude,200,9999)||
   (d.focus_distance!=null&&!size(Number(d.focus_distance),20,250))||
   (d.ground_pixel!=null&&!size(Number(d.ground_pixel),8,60))||
   !['left_top','left_bottom','right_top','right_bottom'].every(k=>{const q=d['geom_image_'+k+'_pos'];return Array.isArray(q)&&q.length===2&&size(q[0],120,150)&&size(q[1],23,47);}))return null;
 const path=d.url_image_standard;
 if(typeof path!=='string'||!/^aerialphotograph\/空中写真\/[A-Z0-9-]{4,24}\/standard\/[A-Z0-9-]{1,14}\/[A-Z0-9-]{5,56}\.jpg$/.test(path))return null;
 return pathBase+'contents/screen/mapphoto/img/'+path.split('/').map(encodeURIComponent).join('/')+'?download';
}
export function verifiedGround(q){
 const ok=g=>g?.accepted===true&&g.points>=12&&g.cells>=4&&size(g.medianM,-.75,.75)&&
 size(g.p90M,0,2)&&size(g.xyP90M,0,2)&&size(g.reprojectionP90Px,0,.67);
 if(q?.visualOnly===true){
  const g=q.selectedGround;
  return q.ready===true&&size(q.admittedViews,2,maxOriginal)&&g?.accepted===false&&g.points>=4&&g.cells>=3&&size(g.reprojectionP90Px,0,1.4)&&size(g.xyP90M,0,8)&&
    size(g.medianM,-80,80)&&size(g.p90M,0,120);
 }
 return q?.ready===true&&q.admittedViews===2&&Array.isArray(q.heldoutPairs)&&
    (q.selectedGround?ok(q.selectedGround)&&q.heldoutPairs.some(p=>[p,p.orientationOnly].some(x=>x&&x.accepted&&['points','cells','medianM','p90M','xyP90M','reprojectionP90Px'].every(k=>x[k]===q.selectedGround[k]))):q.heldoutPairs.some(ok));
}
async function execute(file,out){
 const py=process.env.NIGHTRELAY_CAPTURE_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON;
 if(!py||!isAbsolute(py))throw Error('GSI camera runtime missing');
 const r=await promisify(execFile)(py,['-B',prep,file,out],{timeout:330000,maxBuffer:300000,windowsHide:true});
 return JSON.parse(r.stdout);
}
const limited=async(rows,f,n=5)=>{for(let i=0;i<rows.length;i+=n)await Promise.allSettled(rows.slice(i,i+n).map(f));};
export async function gsiPrepared(dir,p,{readOnly=false,now=Date.now,fetch=get,validate=()=>false,
 catalogue=gsiOriginalCatalogue,outlines=gsiBuildingFootprints,prepare=execute}={}){
 if(!valid(p)||!tier(p)||process.env.NIGHTRELAY_GSI_RAW==='0')return {status:'no calibrated coverage'};
 const k='17-'+p.x+'-'+p.y,root=resolve(dir,'gsi-camera-local-v4'),slot=resolve(root,k),state=resolve(root,k+'.json');
 const logic=sha(await bytes(prep,65000));
 try{
  const raw=await bytes(resolve(slot,'descriptor.json'),96000),d=JSON.parse(raw),receipt=JSON.parse(await bytes(resolve(slot,'verified.json'),300000));
  if(receipt.sha===sha(raw)&&receipt.logic===logic&&verifiedGround(receipt.audit)&&validate(d,p)&&d.datum==='JGD-orthometric-local-v1'&&size(d.views.length,2,maxOriginal)&&
     (await Promise.all(d.views.map(v=>/^view-(?:[0-9]|[12][0-9])\.png$/.test(v.file)?bytes(resolve(slot,v.file),8e6).then(b=>sha(b)===v.sha256):false))).every(Boolean))
     return {raw,folder:slot,status:receipt.audit.visualOnly?'GSI visual evaluation only':'GSI ground-verified original aerial cameras',groundAudit:receipt.audit};
 }catch{}
 try{
  const r=JSON.parse(await bytes(state,300000));
  if(r.logic===logic&&r.until>now()&&r.until<now()+864e5)return {status:r.status,groundAudit:r.audit};
 }catch{}
 if(process.env.NIGHTRELAY_OFFLINE==='1')return {status:'GSI no cached ground-verified aerial cameras'};
 if(readOnly)return pending;
 await mkdir(root,{recursive:true});
 const tmp=await mkdtemp(resolve(root,'.staging-'));
 let imageDownloads=0, downloadBytes=0;const sourceOutcomes=[];
 const stop=async(status,audit={},minutes=45)=>{
  audit={...audit,imageDownloads,sourceOutcomes};
  await atomic(state,JSON.stringify({logic,status,audit,until:now()+minutes*60000}));
  return {status,groundAudit:audit};
 };
 try{
  const c=await catalogue(dir,p);
  const dated=new Map();
  for(const row of c?.records??[]){if(!dated.has(row.date))dated.set(row.date,[]);dated.get(row.date).push(row);}
  const groups=[...dated.values()],picked=[];
  if(!c?.sourceTiles&&c?.state?.includes('unavailable'))return stop('GSI original catalogue connection unavailable',{},15);
  const knownYears=new Set();
  for(const [date,g] of dated){const year=date.slice(0,4);if(!knownYears.has(year)&&picked.length<maxOriginal){picked.push(g[0]);knownYears.add(year);}}
  for(let i=0;groups.some(g=>i<g.length);i++){
   for(const g of groups)if(g[i]&&!picked.includes(g[i])&&picked.length<maxOriginal)picked.push(g[i]);
   if(picked.length>=maxOriginal)break;
  }
  if(picked.length<2)return stop('GSI original catalogue lacks independent exposures',{catalogue:c?.candidateCentres??0},120);
  const frames=[];
  await limited(picked,async a=>{
   const outcome={id:a.id,date:a.date};sourceOutcomes.push(outcome);
   try{
    const meta=await fetch(pathBase+'app/api/photo/'+a.id,api,65536,12000),href=officialSource(a,meta);
    if(!href){outcome.status='original metadata unavailable';return;}
    const img=await fetch(href,api,8e6,18000);
    if(img.length<50000||!originalDimensions(img)){outcome.status='unverified JPEG';return;}
    if(downloadBytes+img.length>maxDownloadBytes){outcome.status='tile byte limit';return;}
    downloadBytes+=img.length;
    await atomic(resolve(tmp,a.id+'.json'),meta);await atomic(resolve(tmp,a.id+'.jpg'),img);
    frames.push(a.id);imageDownloads++;outcome.status='original downloaded';
   }catch{outcome.status='original download failed';}
  },4);
  if(frames.length<2)return stop('GSI downloadable original frames unavailable',{catalogue:c.candidateCentres});
  // Orthometric photos now fit direct DEM heights. Never download or
  // pretend to reconstruct an absolute geoid or mix vertical datums.
  const outlineRings=[];
  await limited([[0,0],[-1,0],[1,0],[0,-1],[0,1]],async ([dx,dy])=>{
   const p2={z:17,x:p.x+dx,y:p.y+dy},o=await outlines(dir,p2);
   const parentLat=tileCenter({z:14,x:p2.x>>3,y:p2.y>>3}).lat;
   const span=40075016.68557849*Math.cos(parentLat*Math.PI/180)/16384;
   for(const b of (o?.buildings??[]).slice(0,1200))if(b?.ring?.length>=3){
    // GSI footprint reader emits metric offsets in the z14 parent.
    outlineRings.push(b.ring.map(([x,y])=>[8*x/span+4- (p2.x&7)+dx,8*y/span+4-(p2.y&7)+dy]));
   }
  });
  const inputs=[];
  for(let y=p.y-2;y<=p.y+2;y++)for(let x=p.x-2;x<=p.x+2;x++)inputs.push(['seamlessphoto',17,x,y,'jpg']);
  for(let y=(p.y-2)>>2;y<=(p.y+2)>>2;y++)for(let x=(p.x-2)>>2;x<=(p.x+2)>>2;x++)inputs.push(['dem5a_png',15,x,y,'png']);
  for(let y=2*p.y;y<=2*p.y+1;y++)for(let x=2*p.x;x<=2*p.x+1;x++)inputs.push(['seamlessphoto',18,x,y,'jpg']);
  inputs.push(['dem1a_png',17,p.x,p.y,'png']);
  await limited(inputs,async ([layer,z,x,y,ext])=>{
   const b=await fetch('https://'+tiles+'/xyz/'+[layer,z,x,y].join('/')+'.'+ext,tiles,350000,5500);
   if(ext==='jpg'){const j=jpegSize(b);if(j?.w!==256||j?.h!==256)return;}
   else if(!b.subarray(0,8).equals(png))return;
   await atomic(resolve(tmp,[layer,z,x,y].join('-')+'.'+ext),b);
  },7);
  const request=resolve(tmp,'request.json');
  await atomic(request,JSON.stringify({patch:p,datum:'JGD-orthometric-local-v1',frames:picked.map(a=>a.id).filter(id=>frames.includes(id)),outlineRings}));
  const out=resolve(tmp,'output');await mkdir(out);
  const audit=await prepare(request,out);
  audit.imageDownloads=imageDownloads;audit.catalogue=c.candidateCentres;audit.sourceOutcomes=sourceOutcomes;
  if(!verifiedGround(audit))return stop(audit.reason==='GSI reference or terrain unavailable'?audit.reason:'GSI position not independently verified',audit,240);
  const raw=await bytes(resolve(out,'descriptor.json'),96000);const d=JSON.parse(raw);
  if(!validate(d,p)||d.datum!=='JGD-orthometric-local-v1'||!size(d.views.length,2,maxOriginal)||
     !(await Promise.all(d.views.map(v=>/^view-(?:[0-9]|[12][0-9])\.png$/.test(v.file)?bytes(resolve(out,v.file),8e6).then(b=>sha(b)===v.sha256):false))).every(Boolean))
     return stop('GSI original camera manifest rejected',audit);
  await atomic(resolve(out,'verified.json'),JSON.stringify({sha:sha(raw),logic,audit,until:now()+7*864e5}));
  try{await rename(out,slot);}catch{
   // Write a new immutable generation; never replace a directory that
   // another worker may be using. Per-patch work remains locally bounded.
   return stop('GSI camera cache refresh deferred',audit);
  }
  return {raw,folder:slot,status:audit.visualOnly?'GSI visual evaluation only':'GSI ground-verified original aerial cameras',groundAudit:audit};
 }catch{return stop('GSI camera/reference acquisition unavailable');}
 finally{await rm(tmp,{recursive:true,force:true}).catch(()=>{});}
}
export function builtInAerialPrepared(dir,p,options){
 return swissPhotoEligible(p)?swissPrepared(dir,p,options):gsiPrepared(dir,p,options);
}
