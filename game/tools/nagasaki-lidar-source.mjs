// Official AIST 3DDB catalog for Open Nagasaki CC BY 4.0 airborne laser data.
// A catalog answer is not a point cloud or proof of a usable local surface.
const APPROVED=['gsvrg.ipri.aist.go.jp','gsrt.digiarc.aist.go.jp'];
const PATH='/3ddb_demo/api/v1/services/POINTCLOUD/features';
export const NAGASAKI_LICENSE='CC BY 4.0';
export const NAGASAKI_SOURCE='長崎県庁 土木部 建設企画課 / オープンナガサキ3次元点群データ / CC BY 4.0 / https://opennagasaki.nerc.or.jp/';
const TITLE='オープンナガサキ3次元点群データ', MAX_ITEMS=12, MAX_RESULTS=4, MAX_JSON=96*1024;
const MAX_WORLD=2**17;
export function nagasakiTileBounds(p){
 if(!p||p.z!==17||![p.x,p.y].every(v=>Number.isInteger(v)&&v>=0&&v<MAX_WORLD))return null;
 const lon=x=>x/MAX_WORLD*360-180,lat=y=>Math.atan(Math.sinh(Math.PI*(1-2*y/MAX_WORLD)))*180/Math.PI;
 const b=[lon(p.x),lat(p.y+1),lon(p.x+1),lat(p.y)];
 return b[0]>=128.05&&b[1]>=31.72&&b[2]<=130.52&&b[3]<=34.88?b:null;
}
const number=(v,a,b)=>Number.isFinite(v)&&v>=a&&v<=b;
const near=(b,c)=>b[0]<c[2]&&b[2]>c[0]&&b[1]<c[3]&&b[3]>c[1];
function boundsOf(r){
 if(!Array.isArray(r)||r.length<4||r.length>24||!r.every(q=>Array.isArray(q)&&q.length===2&&number(q[0],128,131)&&number(q[1],31.7,35)))return null;
 if(r[0][0]!==r.at(-1)[0]||r[0][1]!==r.at(-1)[1])return null;
 const x=r.map(v=>v[0]),y=r.map(v=>v[1]),b=[Math.min(...x),Math.min(...y),Math.max(...x),Math.max(...y)];
 if(b[2]-b[0]>.03||b[3]-b[1]>.025||b[2]===b[0]||b[3]===b[1])return null;
 return b;
}
function copcURL(h,id){
 if(typeof h!=='string'||h.length>140||h.includes('%')||h.includes('..')||!/^https:\/\/[a-z.]+\/[a-z0-9./-]+$/.test(h))return null;
 try{
  const u=new URL(h);
  if(u.protocol==='https:'&&APPROVED.includes(u.hostname)&&!u.password&&!u.username&&!u.search&&!u.hash&&!u.port&&
    u.pathname==='/3ddb-pds/copc/'+id+'.copc.laz')return 'https://'+APPROVED[0]+u.pathname;
 }catch{}
 return null;
}
export function validateNagasakiCatalog(doc,p){
 const patch=nagasakiTileBounds(p);
 if(!patch||doc?.type!=='FeatureCollection'||!Array.isArray(doc.features)||doc.features.length>MAX_ITEMS)return [];
 const sources=new Map();
 for(const v of doc.features){
  const q=v?.properties,id=q?.reg_id;
  if(!Number.isSafeInteger(id)||id<1||id>99999999||q.service_name!=='LAS'||q.location!=='長崎県'||q.license!==NAGASAKI_LICENSE||
     q.downloadable!==true||typeof q.title!=='string'||!new RegExp('^01[a-z]{2}[0-9]{4}_org[-–]'+TITLE+'$','i').test(q.title)||
     typeof q.author!=='string'||!/^長崎県(?:庁)?[\s　]*土木部[\s　]*建設企画課$/.test(q.author)||
     typeof q.description!=='string'||!/^出典[：:]\s*https:\/\/opennagasaki\.nerc\.or\.jp\/?\s*$/.test(q.description)||
     v.type!=='GeometryCollection'||!Array.isArray(v.geometries)||v.geometries.length!==1||
     !Array.isArray(q.external_links)||q.external_links.length>5)continue;
  const [g]=v.geometries,ring=g?.coordinates?.[0];
  if(g?.type!=='Polygon'||g.coordinates?.length!==1)continue;
  const b=boundsOf(ring);
  if(!b||!near(b,patch)||!number(g.properties?.minz,-80,2200)||!number(g.properties?.maxz,g.properties.minz,2200))continue;
  const link=q.external_links.find(a=>a?.external_link_type==='copc'&&copcURL(a.external_link,id));
  if(!link)continue;
  sources.set(id,{id,url:copcURL(link.external_link,id),title:q.title,authority:'長崎県庁 土木部 建設企画課',
   mediaType:'application/vnd.laszip+copc',license:NAGASAKI_LICENSE,credit:NAGASAKI_SOURCE,bounds:b,ring,
   minZ:g.properties.minz,maxZ:g.properties.maxz});
 }
 const share=s=>Math.max(0,Math.min(patch[2],s.bounds[2])-Math.max(patch[0],s.bounds[0]))*
                 Math.max(0,Math.min(patch[3],s.bounds[3])-Math.max(patch[1],s.bounds[1]));
 return [...sources.values()].sort((a,b)=>share(b)-share(a)||a.id-b.id).slice(0,MAX_RESULTS);
}
async function small(response){
 if(response.status!==200||!/^(?:application\/json|application\/geo\+json)(?:;|$)/i.test(response.headers.get('content-type')??''))throw Error('Open Nagasaki catalog status');
 const n=Number(response.headers.get('content-length'));
 if(n>MAX_JSON||!response.body)throw Error('Open Nagasaki catalog size');
 const reader=response.body.getReader(),chunks=[];
 let count=0;
 try{
  for(;;){const r=await reader.read();if(r.done)break;
   if((count+=r.value.length)>MAX_JSON){await reader.cancel();throw Error('Open Nagasaki catalog size');}
   chunks.push(r.value);
  }
 }finally{reader.releaseLock();}
 return JSON.parse(Buffer.concat(chunks).toString('utf8'));
}
export async function nagasakiLidarSources(p,{fetch:read=globalThis.fetch,offline=process.env.NIGHTRELAY_OFFLINE==='1',signal,reportFailure=false}={}){
 const b=nagasakiTileBounds(p);
 if(!b||offline)return [];
 const [w,s,e,n]=b.map(v=>v.toFixed(8)),q=new URLSearchParams({title:TITLE,limit:String(MAX_ITEMS),
   area:'POLYGON(('+w+' '+n+','+w+' '+s+','+e+' '+s+','+e+' '+n+','+w+' '+n+'))'});
 let verifiedEmpty=false;
 for(const h of APPROVED){
  try{
   const sig=signal?AbortSignal.any([signal,AbortSignal.timeout(23000)]):AbortSignal.timeout(23000);
   const r=await read('https://'+h+PATH+'?'+q,{redirect:'error',signal:sig,headers:{Accept:'application/json'}});
   const doc=await small(r);
   if(doc?.type!=='FeatureCollection'||!Array.isArray(doc.features)||doc.features.length>MAX_ITEMS)throw Error('Open Nagasaki catalog format');
   const matches=validateNagasakiCatalog(doc,p);
   if(matches.length)return matches;
   verifiedEmpty=true;
  }catch{
   if(signal?.aborted)break;
  }
 }
 if(reportFailure&&!verifiedEmpty)throw Error('Open Nagasaki catalogue not verified on either official endpoint');
 return [];
}
