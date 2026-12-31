// Explicit local production utilities. No input manifest may name an executable.
import {parseArgs} from 'node:util';
import {promisify} from 'node:util';
import {execFile} from 'node:child_process';
import {readFile,mkdir,stat,realpath,copyFile,cp,rename,open} from 'node:fs/promises';
import {randomUUID} from 'node:crypto';
import {fileURLToPath} from 'node:url';
import {extname,basename,resolve,dirname,relative,isAbsolute,sep} from 'node:path';
import {providers,loadOpen,mergeOpen} from './open-earth.mjs';
import {vectorTile} from './overture.mjs';
import {streetFixtures} from './road-fixtures.mjs';
import {atomic,tileAt} from './import-map.mjs';
import {serveTiles} from './open-local-tiles.mjs';
const run=promisify(execFile);
const here=dirname(fileURLToPath(import.meta.url));
function finite(v,min=-1e9,max=1e9){
 const f=Number(v);if(!Number.isFinite(f)||f<min||f>max)throw Error('numeric range '+v);
 return f;
}
function tuple(v,n){const a=v.split(',').map(t=>finite(t));if(a.length!==n)throw Error('coordinate count');return a;}
export function options(){
 const defs=Object.fromEntries(['world','lat','lon','sources','input','source','crs','origin','axis','up','role','lod','year',
  'datum','resolution','bounds','attribution','license','layer','scale','scaleZ','seconds','mb','radius','config','height-offset'].map(k=>[k,{type:'string'}]));
 for(const f of ['offline','local','force','open','legacy','no-import','with-ground','managed'])defs[f]={type:'boolean'};
 // A signed coordinate, origin, or vertical correction is a value even if
 // the first character is a minus sign. Keep all other options strict.
 const args=[];
 for(const s of process.argv.slice(2)){
  const before=args.at(-1);
  if(/^--(?:lat|lon|origin|bounds|height-offset)$/.test(before)&&/^-(?:\d|\.\d)/.test(s))args[args.length-1]+='='+s;
  else args.push(s);
 }
 const {positionals,values}=parseArgs({options:defs,allowPositionals:true,args});
 return {cmd:positionals[0],...values};
}
async function geoFile(opt){
 const details={};
 for(const k of ['crs','datum','license','attribution','role','axis','layer','up'])if(opt[k])details[k]=opt[k];
 for(const [k,lo,hi] of [['lod',0,4],['scale',.000001,1000000],['scaleZ',.00001,10000],['resolution',.01,1000],['year',1800,2200]])if(opt[k])details[k]=finite(opt[k],lo,hi);
 if(opt.bounds)details.bounds=tuple(opt.bounds,4);
 if(opt.origin)details.origin=tuple(opt.origin,3);
 if(opt.open)details.open=true;
 return details;
}
async function app(name){
 const path=process.env[name];
 if(!path||!isAbsolute(path)||!(await stat(path)).isFile())throw Error('Set '+name+' to the installed local application');
 return await realpath(path);
}
// Preserve the relative paths referenced by a local model. Never follow
// remote URLs, NTFS streams, parent escapes or junctions to a sibling tree.
async function copyModelFiles(input,out){
 const base=dirname(input),seen=new Set();
 let bytes=0;
 async function resource(raw,from,allowed){
  if(!raw||/^data:/i.test(raw))return;
  const value=decodeURIComponent(raw.trim().replace(/^"(.*)"$/,'$1'));
  if(!value||/[:\0?#]/.test(value)||isAbsolute(value))throw Error('Local resources only');
  const src=resolve(from,value),rel=relative(base,src);
  const inside=p=>!!p&&p!=='..'&&!p.startsWith('..'+sep)&&!isAbsolute(p);
  if(!inside(rel)||!allowed.includes(extname(src).toLowerCase()))throw Error('Unsupported model reference '+value);
  if(seen.has(rel))return;
  const file=await realpath(src),info=await stat(file);
  if(!inside(relative(base,file))||!info.isFile()||info.size>128*1024*1024||
    (bytes+=info.size)>512*1024*1024||seen.size>=2048)throw Error('Resource outside model budget');
  const target=resolve(out,rel);
  await mkdir(dirname(target),{recursive:true});
  await copyFile(file,target,1);seen.add(rel);
  return src;
 }
 async function lines(file,fn){
  const {createReadStream}=await import('node:fs');
  const {createInterface}=await import('node:readline');
  const source=createReadStream(file,{encoding:'utf8'}),reader=createInterface({input:source,crlfDelay:Infinity});
  try{for await(const line of reader)await fn(line.trim());}finally{reader.close();source.destroy();}
 }
 const images=['.png','.jpg','.jpeg','.webp','.ktx2','.bmp','.tga','.dds','.tif','.tiff'];
 if(extname(input).toLowerCase()==='.gltf'){
  if((await stat(input)).size>128*1024*1024)throw Error('glTF document is too large');
  const json=JSON.parse((await readFile(input,'utf8')).replace(/^\uFEFF/,''));
  for(const row of json.buffers??[])await resource(row.uri,base,['.bin','.dat']);
  for(const row of json.images??[])await resource(row.uri,base,images);
 }else{
  await lines(input,async line=>{
   const m=/^mtllib\s+(.+)$/i.exec(line);if(!m)return;
   const lib=await resource(m[1],base,['.mtl']).catch(e=>{if(e.code!=='ENOENT')throw e;});
   if(!lib)return;
   await lines(lib,async text=>{
    const ref=/^(?:map_\S+|bump|disp|decal|norm)\s+([^-].*)$/i.exec(text);
    if(ref)await resource(ref[1],dirname(lib),images).catch(e=>{if(e.code!=='ENOENT')throw e;});
   });
  });
 }
}
async function convert(opt,folder,spec){
 const input=await realpath(resolve(opt.input)),ext=extname(input).toLowerCase();
 const runner=async (exe,args)=>run(exe,args,{cwd:folder,timeout:21600000,maxBuffer:8*1024*1024,windowsHide:true});
 if(opt.cmd==='plateau'){
  if(!['.gml','.xml'].includes(ext))throw Error('CityGML input');
  const root=resolve(folder,'tiles');
  await runner(await app('NIGHTRELAY_NUSAMAI'),[input,'--sink','3dtiles','--output',root,'-t','use_lod=max_lod']);
  spec.path=resolve(root,'tileset.json');
 }else if(opt.cmd==='osm2world'){
  if(!['.osm','.pbf','.xml'].includes(ext))throw Error('OSM or PBF input');
  if(!spec.crs)throw Error('A projected CRS and local origin are needed for OSM2World output');
  delete spec.axis;
  spec.path=resolve(folder,'converted.glb');spec.up='Y';
  const converter=await app('NIGHTRELAY_OSM2WORLD');
  const args=[...(opt.legacy?[]:['convert']),'-i',input,'-o',spec.path];
  if(opt.config)args.push('--config',await realpath(resolve(opt.config)));
  if(extname(converter).toLowerCase()==='.jar')await runner(await app('NIGHTRELAY_JAVA'),['-Xmx3G','-jar',converter,...args]);
  else await runner(converter,args);
 }else if(opt.cmd==='blender'){
  if(ext!=='.blend')throw Error('A georeferenced .blend file is required');
  spec.path=resolve(folder,'scene.jsonl');
  const meta=resolve(folder,'scene.meta.json');
  await runner(await app('NIGHTRELAY_BLENDER'),['--background','--factory-startup','--disable-autoexec',input,
    '--python-exit-code','1','--python',resolve(here,'open-blender.py'),'--',spec.path,meta,String(spec.lod??1)]);
  const geo=JSON.parse(await readFile(meta,'utf8'));
  spec.crs=geo.crs;delete spec.origin;delete spec.scale;delete spec.axis;
 }else{
  const target=resolve(folder,basename(input));
  if((await stat(input)).isDirectory()){
   if((folder+sep).startsWith(input+sep))throw Error('Import would contain its output folder');
   await cp(input,target,{recursive:true,errorOnExist:true,force:false,filter:async name=>{
    const r=await realpath(name);
    if(r!==input&&!r.startsWith(input+sep))throw Error('External link outside data directory');return true;
   }});
   spec.path=ext==='.gdb'?target:resolve(target,'tileset.json');
  }else{
   if(basename(input)==='tileset.json')throw Error('Pass the containing directory to include descendant tiles');
   await copyFile(input,target,1);spec.path=target;
   if(ext==='.gltf'||ext==='.obj')await copyModelFiles(input,folder);
   if(ext==='.shp')for(const e of ['.prj','.dbf','.shx','.cpg','.qix']){
    const src=input.slice(0,-4)+e;
    if(await stat(src).catch(()=>null))await copyFile(src,target.slice(0,-4)+e,1);
   }
  }
 }
 if(!(await stat(spec.path)).isFile()&&extname(spec.path).toLowerCase()!=='.gdb')throw Error('Missing converted dataset');
}
async function register(dir,o){
 const id=o.cmd==='plateau'?'plateau':o.cmd==='osm2world'?'osm':o.source;
 const provider=providers.get(id);if(!provider)throw Error('Select a public dataset from the list command');
 const spec=await geoFile(o);
 if(spec.role&&!provider.roles.includes(spec.role))throw Error('Unsupported feature type');
 if(['sg-open','kr-open'].includes(id)&&(!o.open||!spec.license||!spec.attribution))throw Error('Open release, license and attribution required');
 const base=resolve(dir,'open-earth-v1','imports',id),folder=resolve(base,'files',randomUUID());
 await mkdir(folder,{recursive:true});
 await convert(o,folder,spec);
 spec.path=relative(base,spec.path).split(sep).join('/');
 const index=resolve(base,'sources.json'),lock=resolve(base,'.writing');
 const handle=await open(lock,'wx');
 try{
  let data={files:[]};
  try{data=JSON.parse((await readFile(index,'utf8')).replace(/^\uFEFF/,''));}
  catch(e){if(e.code!=='ENOENT')throw e;}
  data.files.push(spec);
  await atomic(index,Buffer.from(JSON.stringify(data,null,2)));
 }finally{await handle.close();await rename(lock,resolve(folder,'receipt')).catch(()=>{});}
 return {id,spec,index};
}
function area(center,radius){
 if(!Number.isInteger(radius))throw Error('Radius must be 0, 1 or 2');
 const cells=[];
 for(let dy=-radius;dy<=radius;dy++)for(let dx=-radius;dx<=radius;dx++){
  const x=(center.x+dx+16384)%16384,y=center.y+dy;
  if(y>=0&&y<16384)cells.push({tile:{z:14,x,y},d:dx*dx+dy*dy});
 }
 return cells.sort((a,b)=>a.d-b.d);
}
async function progress(phase){
 const file=process.env.NIGHTRELAY_PROGRESS_FILE;
 if(file&&isAbsolute(file))await atomic(file,Buffer.from(JSON.stringify({phase}))).catch(()=>{});
}
async function assembleCell(dir,t,o,lat,lon,step){
 const ids=o.sources?.split(',').filter(Boolean);
 if(ids?.some(id=>!providers.has(id)))throw Error('Unknown source in '+o.sources);
 const wanted=id=>!ids?.length||ids.includes(id);
 const offline=!!(o.local||o.offline||process.env.NIGHTRELAY_OFFLINE==='1'||['offline','local'].includes(process.env.NIGHTRELAY_OPEN_EARTH));
 await progress(step+'　地域の3D・地形・土地利用を統合');
 const data=await loadOpen(dir,t,{lat,lon,local:o.local,offline,manual:true,force:o.force,sources:ids,
    seconds:finite(o.seconds??300,4,21600),megabytes:finite(o.mb??250,1,4000)});
 const messages=[];
 await progress(step+'　建物と道路を重ね合わせ');
 const vectors=await vectorTile(dir,t,{allowNetwork:!offline&&wanted('overture')}).catch(e=>{messages.push('Overture '+e.message);return null;});
 let streets;
 if(wanted('osm')||data?.features?.length){
  await progress(step+'　道路設備・鉄道・植生を配置');
  streets=await streetFixtures(dir,t,{offline:offline||!wanted('osm')}).catch(e=>{messages.push('OSM '+e.message);return null;});
 }
 if(!data&&!vectors&&streets?.state!=='ready')throw Error(messages.join(' / ')||'No atlas snapshot available. GIS runtime or worker slot unavailable.');
 const merged=mergeOpen(vectors,data,{lat,lon});
 const credit={...data?.credits};
 if(vectors)credit.overture=providers.get('overture').credit;
 if(streets?.state==='ready')credit.osm=providers.get('osm').credit;
 const pending=Object.values(data?.receipts??{}).filter(r=>r.partial&&wanted(r.source));
 const result={tile:t,revision:data?.revision,credit,pending:[...new Set(pending.map(r=>r.source))],
    resumableBytes:pending.reduce((n,r)=>n+Object.entries(r.progress??{}).reduce((s,[k,b])=>s+(k.startsWith('bytes-')&&Number.isFinite(b)?b:0),0),0),
    buildingCount:merged?.buildings?.length??0,
    terrain:data?.terrain?.sources,roads:merged?.roads?.length??0,landscape:data?.features.length??0,auxiliary:data?.assets.length??0,
    layers:merged?.openDetail,streets,messages,updated:Math.floor(Date.now()/1000)};
 const dest=resolve(dir,'open-earth-v1','tiles','14-'+t.x+'-'+t.y);
 await mkdir(dest,{recursive:true});await atomic(resolve(dest,'composition.json'),Buffer.from(JSON.stringify(result)));
 return result;
}
async function main(){
 const o=options();
 if(o.cmd==='list'){console.log(JSON.stringify([...providers.values()],null,2));return;}
 if(o.cmd==='serve'){
  const server=await serveTiles(await realpath(resolve(o.input)));
  if(o.managed){
   // Only a reader started by the manager owns this pipe. Its closure also
   // covers the case where Windows closes the manager unexpectedly.
   let closing=false;
   const stop=()=>{
    if(closing)return;closing=true;process.stdin.pause();
    server.close(()=>process.exit(0));
    server.closeAllConnections?.();
   };
   process.stdin.on('data',stop).on('end',stop).on('error',stop).resume();
  }
  return;
 }
 const world=o.world??process.env.NIGHTRELAY_WORLD_DIR;
 if(!world||!isAbsolute(world))throw Error('Supply an absolute --world directory');
 const dir=resolve(world);
 const py=resolve(dir,'..','..','SDK','Overture','Scripts','python.exe');
 if(!process.env.NIGHTRELAY_GEO_PYTHON&&await stat(py).catch(()=>null))process.env.NIGHTRELAY_GEO_PYTHON=py;
 const cli=resolve(dirname(py),'overturemaps.exe');
 if(!process.env.NIGHTRELAY_OVERTURE_CLI&&await stat(cli).catch(()=>null))process.env.NIGHTRELAY_OVERTURE_CLI=cli;
 if(['add','plateau','osm2world','blender'].includes(o.cmd)){
  const record=await register(dir,o);
  if(o.lat===undefined||o.lon===undefined||o['no-import']){console.log(JSON.stringify(record));return;}
  o.local=true;o.sources=record.id;
 }else if(!['acquire','report','export'].includes(o.cmd))throw Error('list | add | acquire | report | plateau | osm2world | blender | export | serve');
 const lat=finite(o.lat,-84.99,84.99),lon=finite(o.lon,-180,179.99999999),t=tileAt(lat,lon);
 const region=area(t,finite(o.radius??0,0,2));
 if(o.cmd==='export'){
  const {exportTiles}=await import('./open-export.mjs');
  console.log(JSON.stringify(await exportTiles(dir,region,finite(o['height-offset']??0,-200,200),progress,!!o['with-ground'],{lat,lon})));
  return;
 }
 if(o.cmd==='report'){
  const reports=[];
  for(const {tile} of region){
   const folder=resolve(dir,'open-earth-v1','tiles','14-'+tile.x+'-'+tile.y);
   const saved=async name=>{try{return JSON.parse(await readFile(resolve(folder,name+'.json'),'utf8'));}catch{return null;}};
   reports.push({tile,...await saved('sources'),composition:await saved('composition')});
  }
  console.log(JSON.stringify(reports.length===1?reports[0]:reports));return;
 }
 const results=[];
 for(const {tile,d} of region){
  const y=d?Math.atan(Math.sinh(Math.PI*(1-2*(tile.y+.5)/16384)))*180/Math.PI:lat;
  const x=d?(tile.x+.5)*360/16384-180:lon;
  try{results.push(await assembleCell(dir,tile,o,y,x,(results.length+1)+' / '+region.length+' 区画'));}
  catch(e){results.push({tile,error:String(e.message).slice(0,420)});}
 }
 if(results.every(r=>r.error))throw Error(results[0].error);
 await progress('地域資料を保存　'+results.filter(r=>!r.error).length+' / '+region.length+' 区画');
 if(results.length===1)console.log(JSON.stringify(results[0]));
 else console.log(JSON.stringify({tiles:results.length,completed:results.filter(r=>!r.error).length,
   buildings:results.reduce((n,r)=>n+(r.buildingCount??0),0),roads:results.reduce((n,r)=>n+(r.roads??0),0),
   pending:[...new Set(results.flatMap(r=>r.pending??[]))],resumableBytes:results.reduce((n,r)=>n+(r.resumableBytes??0),0),
   deferred:results.filter(r=>r.error)}));
}
if(process.argv[1]&&resolve(process.argv[1])===fileURLToPath(import.meta.url))main().catch(e=>{console.error(e.message);process.exitCode=1;});
