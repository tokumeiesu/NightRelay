// Read-only loopback delivery for Cesium Native, Cesium for Unreal and
// Cesium for Unity. No ion, geocoder, bearer token or reverse proxy.
import {createServer} from 'node:http';
import {createReadStream} from 'node:fs';
import {lstat,realpath,stat,readFile} from 'node:fs/promises';
import {resolve,sep,extname} from 'node:path';
import {pipeline} from 'node:stream/promises';
import {gunzipSync} from 'node:zlib';
const types={
 '.json':'application/json','.glb':'model/gltf-binary','.gltf':'model/gltf+json',
 '.b3dm':'application/octet-stream','.i3dm':'application/octet-stream','.pnts':'application/octet-stream',
 '.cmpt':'application/octet-stream','.subtree':'application/octet-stream','.bin':'application/octet-stream',
 '.terrain':'application/vnd.quantized-mesh','.ktx2':'image/ktx2','.webp':'image/webp','.png':'image/png',
 '.jpeg':'image/jpeg','.jpg':'image/jpeg','.basis':'application/octet-stream'
};
const host='127.0.0.1',port=47839;
function safeLinks(obj){
 const queue=[obj];let count=0;
 while(queue.length){
  const q=queue.pop();
  if(++count>520000)throw Error('manifest size');
  if(!q||typeof q!=='object')continue;
  for(const [k,v] of Object.entries(q)){
   if(v&&typeof v==='object')queue.push(v);
   if((k==='uri'||k==='url'||k==='tiles')&&v){
    for(const ref of Array.isArray(v)?v:[v])if(typeof ref!=='string'||
        (!ref.startsWith('data:')&&/^(?:[a-z]+:|[\\/])|[\\\u0000]/i.test(decodeURIComponent(ref))))throw Error('external reference');
   }
  }
 }
}
export async function serveTiles(directory){
 const home=await realpath(directory),single=extname(home).toLowerCase()==='.3dtiles';
 let db,fetchEntry;
 if(single){
  const {DatabaseSync}=await import('node:sqlite');
  db=new DatabaseSync(home,{readOnly:true,allowExtension:false});
  db.exec('PRAGMA query_only=ON; PRAGMA trusted_schema=OFF;');
  fetchEntry=db.prepare('SELECT value FROM media WHERE key=? AND length(value) <= 134217728');
 }else if(!(await stat(resolve(home,'tileset.json'))).isFile())throw Error('tileset.json required');
 const server=createServer(async (req,res)=>{
  // Tile clients are native. Do not expose neighbouring resources to pages
  // in a browser or cache a response when a different local export is opened.
  res.setHeader('Cross-Origin-Resource-Policy','same-origin');
  try{
   if(req.headers.host!==host+':'+port||req.headers['sec-fetch-site']==='cross-site'||
       (req.headers.origin&&req.headers.origin!=='http://'+host+':'+port)||!['GET','HEAD'].includes(req.method)||!req.url.startsWith('/tiles/'))throw Error();
   const name=decodeURIComponent(req.url.split('?')[0].slice(7));
   if(!name||name.length>=1400||/[\\:\x00-\x1f]/.test(name)||name.split('/').some(s=>!s||s.startsWith('.')||s.endsWith('.')||s.endsWith(' ')))throw Error();
   const ext=extname(name).toLowerCase(),type=types[ext];if(!type)throw Error();
   let bytes,path,n;
   if(single){
    const value=fetchEntry.get(name)?.value;if(!value)throw Error();
    bytes=Buffer.from(value);n=bytes.length;
   }else{
    path=await realpath(resolve(home,name));if(!path.startsWith(home+sep))throw Error();
    const s=await lstat(path);if(!s.isFile()||s.size>134217728)throw Error();
    n=s.size;
   }
   if(ext==='.json'||ext==='.gltf'){
    if(n>33554432)throw Error();
    bytes??=await readFile(path);
    if(bytes[0]===31&&bytes[1]===139)bytes=gunzipSync(bytes,{maxOutputLength:33554432});
    safeLinks(JSON.parse(bytes.toString('utf8')));n=bytes.length;
   }
   let lo=0,hi=n-1,status=200;
   if(req.headers.range){
    const m=/^bytes=(\d+)-(\d*)$/.exec(req.headers.range);
    if(!m||Number(m[1])>=n||(m[2]&&Number(m[2])<Number(m[1]))){res.writeHead(416);res.end();return;}
    lo=Number(m[1]);if(m[2])hi=Math.min(hi,Number(m[2]));status=206;
    res.setHeader('Content-Range','bytes '+lo+'-'+hi+'/'+n);
   }
   if(bytes?.[0]===31&&bytes?.[1]===139)res.setHeader('Content-Encoding','gzip');
   res.writeHead(status,{'Content-Type':type,'X-Content-Type-Options':'nosniff','Cache-Control':'private, no-store',
       'Content-Length':hi-lo+1,'Accept-Ranges':'bytes'});
   if(req.method==='HEAD'||n===0){res.end();return;}
   if(bytes)res.end(bytes.subarray(lo,hi+1));else await pipeline(createReadStream(path,{start:lo,end:hi}),res);
  }catch{if(!res.headersSent)res.writeHead(404);res.end();}
 });
 server.maxConnections=16;server.requestTimeout=20000;server.headersTimeout=8000;
 server.on('close',()=>db?.close());
 await new Promise((ok,fail)=>{server.once('error',fail);server.listen(port,host,ok);});
 console.log('http://'+host+':'+port+'/tiles/tileset.json');
 return server;
}
