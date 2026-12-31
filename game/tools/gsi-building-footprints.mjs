// Geospatial Information Authority of Japan, official optimized vector PMTiles.
// Source rules and attribution: https://github.com/gsi-cyberjapan/optimal_bvmap
// Footprint outlines only: a map symbol/class/order is never a height/floor.
import {mkdir,readFile,stat} from 'node:fs/promises';
import {resolve} from 'node:path';
import {gunzipSync} from 'node:zlib';
import {atomic,sha} from './import-map.mjs';
import {Pbf,VectorTile} from './vector.mjs';
import {tileCenter} from './window.mjs';

export const GSI_BUILDINGS='Geospatial Information Authority of Japan / 国土地理院最適化ベクトルタイル（建物外形を加工） | https://github.com/gsi-cyberjapan/optimal_bvmap';
export const GSI_BUILDINGS_ARCHIVE='https://cyberjapandata.gsi.go.jp/xyz/optimal_bvmap-v1/optimal_bvmap-v1.pmtiles';
const BUDGET=3*1024*1024, CACHE_AGE=14*86400*1000, STALE_AGE=120*86400*1000;
const pending=new Map();
const etagOk=x=>typeof x==='string'&&/^"[A-Za-z0-9._:+-]{1,100}"$/.test(x);
const valid=p=>p?.z===17&&[p.x,p.y].every(v=>Number.isInteger(v)&&v>=0&&v<2**17);
const key=t=>t.z+'-'+t.x+'-'+t.y;

export function gsiBuildingTileId(z,x,y){
 if(!Number.isInteger(z)||z<0||z>21||![x,y].every(v=>Number.isInteger(v)&&v>=0&&v<2**z))throw Error('Tile coordinate');
 const n=2**z;let d=(n*n-1)/3;
 for(let s=n/2;s>=1;s/=2){
  const rx=(x&s)?1:0,ry=(y&s)?1:0;
  d+=s*s*((3*rx)^ry);
  if(!ry){if(rx){x=s-1-x;y=s-1-y;}[x,y]=[y,x];}
 }
 return d;
}

function unpack(codec,b,max=BUDGET){
 if(codec===1){if(b.length>max)throw Error('Raw size');return b;}
 if(codec===2)return gunzipSync(b,{maxOutputLength:max});
 throw Error('Unsupported GSI codec');
}
function directory(b){
 let pos=0;
 const v=()=>{let n=0;for(let k=0;k<8&&pos<b.length;k++){
  const byte=b[pos++];n+=(byte&127)*2**(7*k);
  if(!Number.isSafeInteger(n))break;
  if(byte<128)return n;
 }throw Error('Invalid GSI directory');};
 const n=v();if(n<1||n>80000||n*4>b.length)throw Error('GSI directory count');
 const ids=new Float64Array(n),runs=new Float64Array(n),lengths=new Float64Array(n),offsets=new Float64Array(n);
 for(let i=0;i<n;i++){const delta=v();ids[i]=(i?ids[i-1]:0)+delta;if(!Number.isSafeInteger(ids[i])||i&&delta<=0)throw Error('Unsorted GSI directory');}
 for(let i=0;i<n;i++)runs[i]=v();
 for(let i=0;i<n;i++){lengths[i]=v();if(!lengths[i])throw Error('Invalid GSI entry');}
 for(let i=0;i<n;i++){
  const q=v();if(!q&&!i)throw Error('Null first offset');
  offsets[i]=q?q-1:offsets[i-1]+lengths[i-1];if(!Number.isSafeInteger(offsets[i]))throw Error('GSI offset range');
 }
 if(pos!==b.length)throw Error('Trailing GSI directory');
 return {ids,runs,lengths,offsets};
}
async function fetchRange(url,offset,count,{signal}){
 // Cache-vary by range for HTTP intermediaries; still validate the server's
 // actual Content-Range and ETag before reading any dependent offsets.
 const r=await fetch(url+'?range='+offset+'-'+count,{redirect:'error',signal,
  headers:{Range:'bytes='+offset+'-'+(offset+count-1),'User-Agent':'NightRelayNative (on-demand footprint outline)'}});
 const contentRange=r.headers.get('content-range')??'',etag=r.headers.get('etag'),m=/^bytes (\d+)-(\d+)\/(\d+)$/.exec(contentRange);
 if(r.status!==206||!m||Number(m[1])!==offset||Number(m[2])!==offset+count-1||!etagOk(etag)){await r.body?.cancel();throw Error('GSI range response');}
 let n=0;const chunks=[];
 for await(const part of r.body){n+=part.length;if(n>count)throw Error('GSI range limit');chunks.push(part);}
 return {bytes:Buffer.concat(chunks),etag,contentRange};
}

export async function readGsiBuildingTile(t,{getBytes=fetchRange}={}){
 let budget=BUDGET,etag,total=0,requests=0;const signal=AbortSignal.timeout(6500);
 async function range(off,n){
  if(!Number.isSafeInteger(off)||off<0||!Number.isSafeInteger(n)||n<1||!Number.isSafeInteger(off+n)||n>budget||++requests>4||total&&off+n>total)throw Error('GSI range budget');
  budget-=n;
  const q=await getBytes(GSI_BUILDINGS_ARCHIVE,off,n,{signal});
  const m=/^bytes (\d+)-(\d+)\/(\d+)$/.exec(q?.contentRange??'');
  if(!Buffer.isBuffer(q?.bytes)||q.bytes.length!==n||!m||Number(m[1])!==off||Number(m[2])!==off+n-1||!etagOk(q.etag)||etag&&etag!==q.etag)throw Error('GSI archive changed or range incorrect');
  const limit=Number(m[3]);if(!Number.isSafeInteger(limit)||limit<off+n||total&&total!==limit)throw Error('GSI range total');
  etag=q.etag;total=limit;return q.bytes;
 }
 const first=await range(0,16384);
 if(first.subarray(0,7).toString('ascii')!=='PMTiles'||first[7]!==3||first[99]!==1||t.z<first[100]||t.z>first[101])throw Error('GSI PMTiles header');
 const nums=Array.from({length:8},(_,i)=>Number(first.readBigUInt64LE(8+i*8)));
 if(nums.some(n=>!Number.isSafeInteger(n)||n<0))throw Error('GSI PMTiles offsets');
 const [root,rn,,,leaf,ln,data,dn]=nums;
 if(root<127||!rn||root+rn>total||leaf+ln>total||data+dn>total)throw Error('GSI PMTiles sections');
 const target=gsiBuildingTileId(t.z,t.x,t.y);
 let dir=root+rn<=first.length?first.subarray(root,root+rn):await range(root,rn);
 for(let i=0;i<3;i++){
  const {ids,runs,lengths,offsets}=directory(unpack(first[97],dir));
  let a=0,b=ids.length;
  while(a<b){const m=(a+b)>>1;if(ids[m]<=target)a=m+1;else b=m;}
  const at=a-1;if(at<0)return {bytes:null,etag};
  const off=offsets[at],len=lengths[at],run=runs[at];
  if(run){
   if(target>=ids[at]+run)return {bytes:null,etag};
   if(off+len>dn)throw Error('Outside GSI tile section');
   return {bytes:unpack(first[98],await range(data+off,len)),etag};
  }
  if(off+len>ln)throw Error('Outside GSI leaf section');
  dir=await range(leaf+off,len);
 }
 throw Error('GSI index depth');
}

export function decodeGsiBuildingFootprints(bytes,p){
 if(!valid(p)||!Buffer.isBuffer(bytes)||bytes.length>BUDGET)throw Error('GSI footprint input');
 const t={z:16,x:p.x>>1,y:p.y>>1},parent={z:14,x:p.x>>3,y:p.y>>3};
 const span=40075016.68557849*Math.cos(tileCenter(parent).lat*Math.PI/180)/2**parent.z;
 const layer=new VectorTile(new Pbf(bytes)).layers.BldA;
 if(!layer)return [];
 if(layer.length>14000||!Number.isInteger(layer.extent)||layer.extent<256||layer.extent>65536)throw Error('GSI footprint bounds');
 const buildings=[],seen=new Set(),e=layer.extent;
 for(let i=0;i<layer.length;i++){
  const f=layer.feature(i),code=f.properties?.vt_code;
  if(f.type!==3||![3101,3102,3103].includes(code))continue;
  const [l,u,r,b]=f.bbox();
  const px=(p.x&1)*e*.5,py=(p.y&1)*e*.5;
  if(r<=px||l>=px+e*.5||b<=py||u>=py+e*.5)continue;
  // Never discard holes and fill courtyards, or duplicate ambiguous multipart
  // building polygons. Patch ownership follows the existing centroid policy.
  const parts=f.loadGeometry();if(parts.length!==1)continue;
  const poly=parts[0];
  if(poly.length<4||poly.length>33||!poly[0].equals(poly.at(-1)))continue;
  poly.pop();
  const xy=poly.map(q=>[q.x/e,q.y/e]);
  if(xy.some(q=>q.some(v=>!Number.isFinite(v)||v<-.20||v>1.20)))continue;
  const uv=xy.map(([x,y])=>[x*2-(p.x&1),y*2-(p.y&1)]);
  if(uv.some(q=>q.some(v=>v<-.18||v>1.18))||[0,1].some(k=>{const c=uv.reduce((sum,q)=>sum+q[k],0)/uv.length;return c<0||c>=1;}))continue;
  const area=xy.reduce((a,q,k)=>a+q[0]*xy[(k+1)%xy.length][1]-q[1]*xy[(k+1)%xy.length][0],0)*span**2/32;
  if(!Number.isFinite(area)||Math.abs(area)<3||Math.abs(area)>50000)continue;
  const ring=xy.map(([x,y])=>[((t.x%4+x)/4-.5)*span,((t.y%4+y)/4-.5)*span]);
  if(area<0)ring.reverse();
  const signature=ring.map(q=>q.join(',')).sort().join(';');if(seen.has(signature))continue;seen.add(signature);
  buildings.push({id:'gsi:'+key(t)+':'+i,ring});
  if(buildings.length>=256)break;
 }
 return buildings;
}
async function cached(file){
 try{
  const meta=file+'.json',s=await stat(file);
  if(!s.isFile()||s.size<1||s.size>BUDGET||Date.now()-s.mtimeMs>STALE_AGE||(await stat(meta)).size>2048)return null;
  const [raw,m]=await Promise.all([readFile(file),readFile(meta,'utf8')]),d=JSON.parse(m);
  if(d.schema===1&&etagOk(d.etag)&&d.sha256===sha(raw))return {bytes:raw,etag:d.etag,stale:Date.now()-s.mtimeMs>CACHE_AGE};
 }catch{}
 return null;
}

export async function gsiBuildingFootprints(dir,p,{getBytes,allowNetwork=true}={}){
 if(!valid(p))return null;
 const pos=tileCenter(p);if(pos.lat<20||pos.lat>46||pos.lon<122||pos.lon>154)return null;
 const t={z:16,x:p.x>>1,y:p.y>>1},folder=resolve(dir,'gsi-buildings-pm-v1'),file=resolve(folder,key(t)+'.pbf');
 const old=await cached(file),online=allowNetwork&&process.env.NIGHTRELAY_OFFLINE!=='1';
 let tile=old;
 if(online&&(!old||old.stale)){
  let job=pending.get(file);
  if(!job){job=(async()=>{
   try{
    const q=await readGsiBuildingTile(t,{getBytes});
    // Confirm the footprint reader can parse the payload
    // before replacing the last good cache. Empty ocean is not land coverage.
    if(!q.bytes)return null;decodeGsiBuildingFootprints(q.bytes,p);
    await mkdir(folder,{recursive:true});await atomic(file,q.bytes);
    await atomic(file+'.json',JSON.stringify({schema:1,etag:q.etag,sha256:sha(q.bytes)}));
    return q;
   }catch{return null;}
  })().finally(()=>pending.delete(file));pending.set(file,job);}
  tile=await job??old;
 }
 if(!tile)return null;
 try{
  const buildings=decodeGsiBuildingFootprints(tile.bytes,p);
  return {source:GSI_BUILDINGS,release:tile.etag,scope:p,coverage:buildings.length,roads:[],buildings};
 }catch{return null;}
}
