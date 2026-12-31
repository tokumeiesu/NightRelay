export const providerCatalogue=[{
 id:'sdot',name:'City of Seattle / SDOT Longitudinal Markings',
 source:'https://data.seattle.gov/dataset/Longitudinal_Markings/mnv4-rqgc',
 license:'https://www.seattle.gov/Documents/Departments/Tech/OpenData/COS_OpenDataPolicy.pdf',
 bounds:[-122.46,47.47,-122.22,47.75],host:'services.arcgis.com',
 url:'https://services.arcgis.com/ZOyb2t4B0UYuYNYH/arcgis/rest/services/SDOT_Channelization_view/FeatureServer/4/query',
 fields:{id:'OBJECTID',pattern:'Type',color:'Color',width:'Width',edited:'DateLastEdit'},
 where:"(Type LIKE '%dash%' OR Type='10''/20'' pattern') AND Color IN ('White','Yellow')",
 reject:{DataConfidence:['Low']},allowedOrMissing:{Ownership:['SDOT']},
 patterns:{"2' dash, 4' skip":[.6096,1.2192],"3' dash, 6' skip":[.9144,1.8288],"3' dash, 9' skip":[.9144,2.7432],"10'/20' pattern":[3.048,6.096]},
 colors:{White:'white',Yellow:'yellow'}, widths:{'4"':10.16,'6"':15.24,'8"':20.32}
}];
const value=(table,key)=>Object.hasOwn(table??{},key)?table[key]:undefined;
const numeric=(x,min,max)=>Number.isFinite(x)&&x>=min&&x<=max;
const short=(s,n)=>typeof s==='string'&&s.length>0&&s.length<=n&&!/[\r\n\t]/.test(s);
function safeUrl(url){try{const u=new URL(url);return u.protocol==='https:'&&!u.port&&!u.username&&!u.password&&!u.hash?u:null;}catch{return null;}}
export function validateProvider(p){
 const u=safeUrl(p?.url),s=safeUrl(p?.source),l=safeUrl(p?.license);
 if(!u||u.hostname!==p.host||u.search||!s||!l||!short(p.name,115)||!/^[a-z][a-z0-9-]{0,27}$/.test(p.id??'')||
  !Array.isArray(p.bounds)||p.bounds.length!==4||!p.bounds.every(Number.isFinite)||!(p.bounds[0]<p.bounds[2]&&p.bounds[1]<p.bounds[3])||
  !short(p.where,500)||!p.fields||!['id','pattern','color'].every(k=>p.fields[k])||
  !Object.values(p.fields).every(f=>/^[A-Za-z][A-Za-z0-9_]{0,60}$/.test(f))||
  !p.patterns||!Object.keys(p.patterns).length||
  !Object.values(p.patterns).every(a=>Array.isArray(a)&&a.length===2&&a.every(n=>numeric(n,.10,40)))||
  !p.colors||!Object.values(p.colors).every(k=>['white','yellow'].includes(k))||
  !Object.values(p.widths??{}).every(n=>numeric(n,5,30)))throw Error('Invalid agency catalogue entry');
 return p;
}
export function normalizeProviderFeatures(p,doc){
 validateProvider(p);
 if(!Array.isArray(doc?.features)||doc.features.length>=2000||doc.exceededTransferLimit||doc.properties?.exceededTransferLimit)throw Error('Incomplete agency marking response');
 const at=p.fields;
 return doc.features.flatMap(f=>{
  const row=f?.properties;if(!row||Object.entries(p.reject??{}).some(([k,v])=>v.includes(row[k]))||
   Object.entries(p.allowedOrMissing??{}).some(([k,v])=>row[k]!=null&&row[k]!==''&&!v.includes(row[k]))||
   Object.entries(p.requiredValues??{}).some(([k,v])=>!v.includes(row[k])))return [];
  const id=row[at.id],style=row[at.pattern],color=value(p.colors,row[at.color]),pattern=value(p.patterns,style),width=value(p.widths,row[at.width]),edit=row[at.edited];
  if(!Number.isSafeInteger(id)||id<1||!pattern||!color)return [];
  return [{id,style,color,dashM:pattern[0],gapM:pattern[1],width,edit,geometry:f.geometry,
   providerId:p.id,providerLabel:p.name,sourceUrl:p.source,licenseUrl:p.license}];
 });
}
export const providerFields=p=>[...new Set([...Object.values(p.fields),...Object.keys(p.reject??{}),...Object.keys(p.allowedOrMissing??{}),...Object.keys(p.requiredValues??{})])].join(',');
