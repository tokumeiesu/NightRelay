
/** Apply bounded multiview surface corrections to native pair meshes. Geometry
 * goes through the original mesh/texture validator after this step. */
const dist=(a,b,span)=>Math.hypot((a[0]-b[0])*span,(a[1]-b[1])*span,a[2]-b[2]);
const unit=(a,b,c,s)=>{
 const x=[(b[0]-a[0])*s,(b[1]-a[1])*s,b[2]-a[2]],y=[(c[0]-a[0])*s,(c[1]-a[1])*s,c[2]-a[2]];
 const n=[x[1]*y[2]-x[2]*y[1],x[2]*y[0]-x[0]*y[2],x[0]*y[1]-x[1]*y[0]];
 const len=Math.hypot(...n);
 return len>.001?n.map(v=>v/len):null;
};
export function refinedMesh(raw,corrections,span){
 const mesh=raw?.captureMesh;
 if(!mesh||!Array.isArray(corrections)||!Number.isFinite(span)||span<50||
    corrections.length>mesh.vertices?.length)return {raw,moved:0};
 const spec=new Map(),protect=new Set(),verts=mesh.vertices;
 for(const row of corrections){
  if(!Array.isArray(row)||row.length!==6)continue;
  const [i,u,v,h,c,texture]=row;
  if(!Number.isInteger(i)||i<0||i>=verts.length||spec.has(i)||typeof texture!=='boolean'||
     ![u,v,h].every(Number.isFinite)||u<-.035||u>1.035||v<-.035||v>1.035||h<-500||h>10000||
     !Number.isInteger(c)||c<3||c>24||dist([u,v,h],verts[i],span)>.076)continue;
  const q=verts[i],delta=dist([u,v,h],q,span);
  // Keep the source pixel attached: do not move when its image projection
  // no longer supports the corrected point, or near the cross-tile seam.
  const move=texture&&delta>.0001&&q[0]>=.0149&&q[0]<=.9851&&q[1]>=.0149&&q[1]<=.9851;
  spec.set(i,{xyz:move?[u,v,h,...q.slice(3)]:q,c,moved:move,texture:!move||texture});
 }
 for(const tri of mesh.triangles){
  if(!Array.isArray(tri)||tri.length!==3||!tri.every(i=>Number.isInteger(i)&&i>=0&&i<verts.length)||!tri.some(i=>spec.get(i)?.moved))continue;
  const old=unit(...tri.map(i=>verts[i]),span),updated=unit(...tri.map(i=>spec.get(i)?.xyz??verts[i]),span);
  if(!old||!updated||old.reduce((sum,v,i)=>sum+v*updated[i],0)<.94)for(const i of tri)protect.add(i);
 }
 const moved=[...spec].filter(([i,c])=>c.moved&&!protect.has(i)).length;
 const vertices=verts.map((v,i)=>!protect.has(i)?spec.get(i)?.xyz??v:v);
 let texturedFaces=mesh.texturedFaces;
 if(Array.isArray(texturedFaces))texturedFaces=texturedFaces.filter(i=>mesh.triangles[i].every(j=>protect.has(j)||spec.get(j)?.texture!==false));
 const support=mesh.triangles.map(t=>Math.min(...t.map(i=>spec.get(i)?.c??2)));
 return {raw:{...raw,captureMesh:{...mesh,vertices,...(texturedFaces?{texturedFaces}:{})}},moved,support};
}
