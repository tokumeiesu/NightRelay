import fs from 'node:fs';
import {pathToFileURL} from 'node:url';
export const tokitsu = {lat:32.84118673,lon:129.83734574,heading:25,radiusM:5,groundRadiusM:250};
const finite=Number.isFinite;
function quantile(samples,p){
 const x=[...samples].sort((a,b)=>a-b), i=(x.length-1)*p;
 return x.length ? x[Math.floor(i)]+(x[Math.ceil(i)]-x[Math.floor(i)])*(i-Math.floor(i)) : null;
}
// Input must come from explicit QA observations, not inferred silhouettes or discovery counts.
export function evaluateScene(e, reference=tokitsu){
 const p=e.position ?? {};
 const positionM=finite(p.lat)&&finite(p.lon) ? Math.hypot((p.lat-reference.lat)*111132,(p.lon-reference.lon)*111320*Math.cos(reference.lat*Math.PI/180)) : null;
 const headingDelta=finite(p.heading)?Math.abs(((p.heading-reference.heading)%360+540)%360-180):null;
 const valid=(e.controls??[]).filter(x=>x.role==='independent-ground' && x.usedInFit===false&&finite(x.dz)&&finite(x.e)&&finite(x.n)&&typeof x.id==='string'&&x.id.length&&Math.hypot(x.e,x.n)<=reference.groundRadiusM);
 const pointById=new Map();
 for(const x of valid){if(!pointById.has(x.id)||Math.abs(x.dz)>Math.abs(pointById.get(x.id).dz))pointById.set(x.id,x);}
 const distinct=[...pointById.values()];
 const sites=new Set(distinct.map(x=>[Math.floor(x.e/25),Math.floor(x.n/25)].join(':')));
 const dz=distinct.map(x=>x.dz);
 const medianDz=quantile(dz,.5), absP90=quantile(dz.map(Math.abs),.9);
 const groundStatus=distinct.length<12||sites.size<4?'insufficient':Math.abs(medianDz)>.75||absP90>2?'failed':'passed';
 const f=e.faces??{}, audit=e.audit??{}, observations=e.observations??{};
 const geometryPresent=Number.isInteger(audit.referenceBuildings)&&audit.referenceBuildings>0&&Number.isInteger(audit.matchedBuildings)&&audit.matchedBuildings>=0&&audit.matchedBuildings<=audit.referenceBuildings&&Number.isInteger(audit.floating)&&audit.floating>=0&&finite(audit.shapeP90M)&&audit.shapeP90M>=0;
 const colorPresent=['roofs','walls','photoRoofs','photoWalls'].every(k=>Number.isInteger(f[k])&&f[k]>=0)&&f.roofs>0&&f.walls>0&&f.photoRoofs<=f.roofs&&f.photoWalls<=f.walls;
 const accepted=Array.isArray(observations.usedPhotoIds)?new Set(observations.usedPhotoIds.filter(s=>typeof s==='string'&&s.length)).size:0;
 const reasons=[];
 if(positionM===null||positionM>reference.radiusM||headingDelta===null||headingDelta>8||p.referenceViewMatched!==true)reasons.push('match_position_and_view');
 if(groundStatus!=='passed')reasons.push(groundStatus==='insufficient'?'collect_independent_ground_controls':'investigate_camera_georeference_or_vertical_datum');
 if(!accepted)reasons.push('qualify_real_original_photos_not_catalogue_centres');
 if(!geometryPresent)reasons.push('measure_coverage_floating_and_shape');
 else if(audit.matchedBuildings!==audit.referenceBuildings||audit.floating>0||audit.shapeP90M>1.5)reasons.push('repair_missing_floating_or_misshapen_geometry');
 if(!colorPresent||f.roofs!==f.photoRoofs||f.walls!==f.photoWalls)reasons.push('obtain_or_project_photo_evidence_per_surface');
 return {schema:1,result:reasons.length?'not_accepted':'accepted',reasons,positionM,headingDelta,
  originalPhotoCentres:observations.candidateCentres??null,originalPhotosUsed:accepted,
  independentGround:{status:groundStatus,points:distinct.length,sites:sites.size,medianDz,absP90},geometry:audit,photoSurfaces:f};
}
if(process.argv[1]&&import.meta.url===pathToFileURL(process.argv[1]).href){
 if(!process.argv[2])throw Error('Usage: node scene-quality-gate.mjs evidence.json');
 const out=evaluateScene(JSON.parse(fs.readFileSync(process.argv[2],'utf8')));
 console.log(JSON.stringify(out,null,2)); process.exitCode=out.result==='accepted'?0:2;
}
