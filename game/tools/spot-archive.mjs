// Public CNES STAC discovery only. A catalog footprint and incidence angle
// are not per-pixel camera rays, a stereo match or a surveyed 3D surface.
const origin='https://geodes-portal.cnes.fr';
const dataset='SWH_SPOT5_L1',items=origin+'/api/stac/collections/'+dataset+'/items';
const LIMIT=100,MAX=1024*1024,WAIT=8500;
export const SPOT_ARCHIVE_TERMS='https://regards.cnes.fr/html/swh/Home-swh3.html';
export const SPOT_ARCHIVE_CREDIT='SPOT images acquired by CNES’s Spot World Heritage Programme';
const licence='Etalab Open Licence 2.0',source='CNES SPOT World Heritage';
const valid=(lat,lon)=>Number.isFinite(lat)&&lat>=-84&&lat<=84&&Number.isFinite(lon)&&lon>=-180&&lon<180;
const offset=(x,lon)=>((x-lon+540)%360)-180;
const between=(x,a,b)=>x>=Math.min(a,b)-1e-9&&x<=Math.max(a,b)+1e-9;
function ringHit(ring,lat,lon){
 if(!Array.isArray(ring)||ring.length<4||ring.length>256||ring.some(v=>!Array.isArray(v)||v.length<2||!Number.isFinite(v[0])||Math.abs(v[0])>180||!Number.isFinite(v[1])||Math.abs(v[1])>90))return null;
 if(ring[0][0]!==ring.at(-1)[0]||ring[0][1]!==ring.at(-1)[1])return null;
 let inside=false;
 for(let i=1;i<ring.length;i++){
  const a=ring[i-1],b=ring[i],x=offset(a[0],lon),u=offset(b[0],lon),y=a[1],v=b[1];
  if(Math.abs(x-u)>=180)return null; // ambiguous far-side wrap
  if(Math.abs((u-x)*(lat-y)+(v-y)*x)<1e-9&&between(0,x,u)&&between(lat,y,v))return true;
  if((y>lat)!==(v>lat)&&x+(u-x)*(lat-y)/(v-y)>0)inside=!inside;
 }
 return inside;
}
function contains(g,lat,lon){
 const polys=g?.type==='Polygon'?[g.coordinates]:g?.type==='MultiPolygon'?g.coordinates:[];
 if(!Array.isArray(polys)||polys.length>16)return false;
 for(const p of polys){
  if(!Array.isArray(p)||p.length<1||p.length>16||ringHit(p[0],lat,lon)!==true)continue;
  if(p.slice(1).every(h=>ringHit(h,lat,lon)===false))return true;
 }
 return false;
}
const validDay=x=>typeof x==='string'&&/^(?:19|20)\d{2}-\d{2}-\d{2}$/.test(x)&&Number.isFinite(Date.parse(x))&&new Date(x).toISOString().slice(0,10)===x;
const dataAsset=f=>f?.assets&&typeof f.assets==='object'&&Object.keys(f.assets).length<=20&&Object.values(f.assets).some(a=>{
 if(!a?.roles?.includes?.('data')||a.type!=='application/zip'||typeof a.href!=='string'||a.href.length>300)return false;
 try{const u=new URL(a.href);return u.origin===origin&&!u.username&&!u.password&&!u.search&&!u.hash&&/^\/api\/download\/URN:FEATURE:DATA:gdh:[a-f0-9-]{36}:V\d+\/files\/[a-f0-9]{32}$/.test(u.pathname);}
 catch{return false;}
});
const empty=status=>({status,source,license:licence,sourceURL:SPOT_ARCHIVE_TERMS,registeredViews:0,available:0,dates:0,clearCandidates:0,firstDate:null,lastDate:null,angles:null});
export function spotArchiveSummary(doc,lat,lon){
 if(!valid(lat,lon)||doc?.type!=='FeatureCollection'||!Array.isArray(doc.features)||doc.features.length>LIMIT)return empty('catalog-unavailable');
 const found=new Map();
 for(const f of doc.features){
  const p=f?.properties,d=(p?.start_datetime??p?.datetime)?.slice?.(0,10);
  if(f?.type!=='Feature'||p?.dataset!==dataset||p.platform!=='SPOT5'||p['processing:level']!=='L1A'||!validDay(d)||
     !/^[A-Za-z0-9_-]{8,80}$/.test(p.scene_id??'')||!/^HR[GS][12]$/.test(p.instrument??'')||
     !dataAsset(f)||!contains(f.geometry,lat,lon))continue;
  const cloud=p['eo:cloud_cover'],angle=p.sensor_angle;
  const clear=p.image_quality==='NORMAL'&&Number.isFinite(cloud)&&cloud>=0&&cloud<=25;
  found.set(p.scene_id,{date:d,clear,angle:Number.isFinite(angle)&&Math.abs(angle)<=70?angle:null});
 }
 if(!found.size)return empty('no catalog scenes');
 const v=[...found.values()],days=[...new Set(v.map(i=>i.date))].sort(),angles=v.filter(i=>i.clear&&i.angle!==null).map(i=>i.angle);
 return {...empty('catalog-only'),available:v.length,dates:days.length,clearCandidates:v.filter(i=>i.clear).length,
  firstDate:days[0],lastDate:days.at(-1),angles:angles.length?[Math.min(...angles),Math.max(...angles)]:null,
  pageLimitReached:doc.features.length===LIMIT};
}
export async function discoverSpotArchive(lat,lon,{fetch=globalThis.fetch,signal,offline=process.env.NIGHTRELAY_OFFLINE==='1'}={}){
 if(!valid(lat,lon))return empty('catalog-unavailable');if(offline)return empty('offline');
 try{
  const limit=AbortSignal.timeout(WAIT),active=signal?AbortSignal.any([signal,limit]):limit;
  const bbox=[Math.max(-180,lon-.006),lat-.006,Math.min(180,lon+.006),lat+.006].map(x=>x.toFixed(6)).join(',');
  const url=items+'?'+new URLSearchParams({bbox,limit:String(LIMIT)});
  const r=await fetch(url,{redirect:'error',signal:active,headers:{Accept:'application/geo+json, application/json'}});
  if(!r.ok||!r.body||Number(r.headers.get('content-length'))>MAX){await r.body?.cancel();return empty('catalog-unavailable');}
  const parts=[];let n=0;
  for await(const chunk of r.body){if((n+=chunk.length)>MAX)throw Error('catalog byte cap');parts.push(chunk);}
  return spotArchiveSummary(JSON.parse(Buffer.concat(parts)),lat,lon);
 }catch{return empty('catalog-unavailable');}
}
