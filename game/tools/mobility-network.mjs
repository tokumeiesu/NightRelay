// Observed non-car geometry, never creates tracks or sidewalks from road centerlines.
export function mobilityNetwork(collection){
 if(collection?.type!=='FeatureCollection'||!Array.isArray(collection.features)||collection.features.length>100000)throw Error('segment collection');
 const links=[];const valid=p=>Array.isArray(p)&&p.length>=2&&Number.isFinite(p[0])&&Number.isFinite(p[1])&&Math.abs(p[0])<=180&&Math.abs(p[1])<=85;
 for(const f of collection.features){const a=f.properties??{},id=f.id??a.id,s=f.geometry?.coordinates;if(typeof id!=='string'||f.geometry?.type!=='LineString'||!Array.isArray(s)||s.length<2||s.length>128||!s.every(valid))continue;
 const mode=a.subtype==='rail'?'rail':a.subtype==='water'?'water':a.subtype==='road'&&['footway','pedestrian'].includes(a.class)?'walk':null;if(!mode)continue;
 const protectedStructure=['access_restrictions','road_flags','level_rules'].some(k=>a[k]!=null&&(!Array.isArray(a[k])||a[k].length>0));
 links.push({id,mode,shape:s.map(p=>p.slice(0,2)),class:a.class??'',walkPreview:mode==='walk'&&!protectedStructure,surfacePreview:mode==='rail'&&!protectedStructure&&a.is_underground!==true,physicalSpawnAuthorized:false});if(links.length>=10000)break;
 }
 return {schema:1,mobilityVersion:2,source:'OpenStreetMap contributors / Overture Maps Foundation (ODbL)',links};
}
