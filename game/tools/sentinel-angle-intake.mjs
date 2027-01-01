
/** Identity and only recognized endpoints for the original acquisition metadata
 * accompanying an Earth Search L2A display asset. The delivered raster remains
 * an orthorectified observation, not an original perspective camera. */
const cogHosts=new Set(['sentinel-cogs.s3.us-west-2.amazonaws.com','sentinel-cogs.s3.amazonaws.com']);
export const SENSOR_MASK_HOST='sentinel-s2-l2a.s3.eu-central-1.amazonaws.com';
export const BANDS=['B02','B03','B04'];
export const product=/^S2([ABC])_([0-9]{2})([C-HJ-NP-X])([A-HJ-NP-Z]{2})_([0-9]{4})([0-9]{2})([0-9]{2})_([0-9]{1,2})_L2A$/;
const iso=/^20\d\d-\d\d-\d\dT\d\d:\d\d:\d\d(?:\.\d{1,6})?Z$/;
const safe=s=>typeof s==='string'&&s.length<=320&&!/[\\%?#\s]/.test(s)&&!s.includes('..');
function acquisition(id){
 const m=product.exec(id??'');
 if(!m||+m[2]<1||+m[2]>60||+m[8]>99)return null;
 const date=m[5]+'-'+m[6]+'-'+m[7],t=Date.parse(date);
 if(!Number.isFinite(t)||new Date(t).toISOString().slice(0,10)!==date)return null;
 return {m,date,sensor:'S2'+m[1],mgrs:m[2]+m[3]+m[4],leaf:[+m[2],m[3],m[4],m[5],+m[6],+m[7],+m[8]].join('/'),
  metaPath:'/sentinel-s2-l2a-cogs/'+[+m[2],m[3],m[4],m[5],+m[6],id,'granule_metadata.xml'].join('/')};
}
export function approvedAcquisition(s,id=s?.id){
 const a=acquisition(id);if(!a||!s||typeof s!=='object'||s.id!==id||s.sensor!==a.sensor||s.mgrs!==a.mgrs||s.date!==a.date||
   !Number.isInteger(s.orbit)||s.orbit<1||s.orbit>143||!safe(s.metadataURL)||!safe(s.redJP2)||
   typeof s.captureTime!=='string'||!iso.test(s.captureTime)||s.captureTime.slice(0,10)!==a.date||
   !Number.isFinite(Date.parse(s.captureTime)))return false;
 try{
  const m=new URL(s.metadataURL);
  if(m.protocol!=='https:'||!cogHosts.has(m.hostname)||m.username||m.password||m.port||m.pathname!==a.metaPath)return false;
 }catch{return false;}
 const prefix='s3://sentinel-s2-l2a/tiles/'+a.leaf+'/';
 if(s.redJP2!==prefix+'R10m/B04.jp2'&&s.redJP2!==prefix+'B04.jp2')return false;
 if(s.tileId!==undefined&&!(typeof s.tileId==='string'&&s.tileId.startsWith(a.sensor+'_OPER_MSI_L2A_TL_')&&
    /^[A-Z0-9_]{35,104}_T[0-9]{2}[A-Z]{3}_N\d{2}\.\d{2}$/.test(s.tileId)&&s.tileId.includes('_T'+a.mgrs+'_N')))return false;
 return true;
}
export function acquisitionFromFeature(f){
 const a=acquisition(f?.id),p=f?.properties,g=f?.assets?.granule_metadata,r=f?.assets?.['red-jp2'];
 if(!a||!p||!g||g.type!=='application/xml'||!g.roles?.includes('metadata')||typeof p['s2:product_uri']!=='string')return null;
 const old=p['s2:product_uri'].match(/^S2([ABC])_MSIL2A_(\d{8})T\d{6}_N\d{4}_R(\d{3})_T([0-9]{2}[A-Z]{3})_\d{8}T\d{6}\.SAFE$/);
 if(!old||old[1]!==a.m[1]||old[2]!==a.date.replaceAll('-','')||old[4]!==a.mgrs)return null;
 const s={id:f.id,date:a.date,sensor:a.sensor,mgrs:a.mgrs,orbit:+old[3],captureTime:p.datetime,metadataURL:g.href,redJP2:r?.href};
 const tileId=p['s2:tile_id']??p['s2:granule_id'];if(tileId!==undefined)s.tileId=tileId;
 return approvedAcquisition(s)?s:null;
}
export function detectorURL(s,band){
 const a=acquisition(s?.id);
 if(!a||!approvedAcquisition(s)||!BANDS.includes(band))throw Error('unverified Sentinel detector source');
 return 'https://'+SENSOR_MASK_HOST+'/tiles/'+a.leaf+'/qi/DETFOO_'+band+'.jp2';
}
export function chooseAngleAcquisitions(scenes,pool){
 // Reprocessings, neighbouring MGRS tiles and platforms in the same orbital
 // flight are not additional views. Prefer actual alternate track candidates.
 const actual=scenes.filter(approvedRecord).map(s=>s.acquisition);
 const baseOrbits=new Set(actual.map(a=>a.orbit)), pass=new Set(actual.map(passKey)), ids=new Set(actual.map(a=>a.id));
 const next=pool.filter(approvedRecord).sort((a,b)=>b.acquisition.date.slice(0,4).localeCompare(a.acquisition.date.slice(0,4))||a.cloud-b.cloud||b.acquisition.date.localeCompare(a.acquisition.date));
 for(const item of next){
  const c=item.acquisition;
  if(ids.has(c.id)||baseOrbits.has(c.orbit)||pass.has(passKey(c)))continue;
  baseOrbits.add(c.orbit);pass.add(passKey(c));ids.add(c.id);actual.push(c);
  if(actual.length>=5)break;
 }
 return actual;
}
const passKey=s=>s.sensor+':'+s.date+':'+s.orbit;
const approvedRecord=s=>approvedAcquisition(s?.acquisition,s?.id)&&Number.isFinite(s.cloud)&&s.cloud>=0&&s.cloud<=42;
