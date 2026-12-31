/* Independent-date visual evidence may supply UVs for a verified same-face
 * primary triangle. It never supplies vertices or edits primary RGB.
 * Both input meshes must already have passed the calibrated-photo and
 * independent-datum gates; in particular normalized map rasters are not inputs.
 */
const MAX_FACES=3072;
const MAX_SLOT=3;
const MATCH_M=.18;
const CELL_M=.20;
const BUCKET_MAX=12;
const PERMS=[[0,1,2],[1,2,0],[2,0,1],[0,2,1],[2,1,0],[1,0,2]];
const number=(x,lo,hi)=>Number.isFinite(x)&&lo<=x&&x<=hi;
const dot=(a,b)=>a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
const minus=(a,b)=>[a[0]-b[0],a[1]-b[1],a[2]-b[2]];
const square=(a,b)=>{const q=minus(a,b);return dot(q,q);};
const kv=(x,y,z)=>x+':'+y+':'+z;
function safeTriangle(row,span,older){
 if(!Array.isArray(row)||row.length!==(older?4:3)||
    (older&&(!Number.isInteger(row[3])||!number(row[3],0,MAX_SLOT))))return null;
 for(let q=0;q<3;q++){
  const v=row[q];
  if(!Array.isArray(v)||v.length!==(older?8:6)||!number(v[0],0,1)||!number(v[1],0,1)||!number(v[2],-500,10000)||
     !v.slice(3,6).every(c=>Number.isInteger(c)&&number(c,0,255))||
     (older&&(!number(v[6],0,1)||!number(v[7],0,1))))return null;
 }
 const xyz=row.slice(0,3).map(v=>[v[0]*span,v[1]*span,v[2]]);
 const a=minus(xyz[1],xyz[0]),b=minus(xyz[2],xyz[0]);
 const n=[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
 const area=Math.hypot(...n);
 const edges=[[0,1],[1,2],[2,0]].map(([x,y])=>Math.sqrt(square(xyz[x],xyz[y])));
 if(area<.001||Math.min(...edges)<.045||Math.max(...edges)>20.05)return null;
 if(older){
  const p=row[0],q=row[1],r=row[2],uvdet=(q[6]-p[6])*(r[7]-p[7])-(q[7]-p[7])*(r[6]-p[6]);
  if(Math.abs(uvdet)<1e-8)return null; // no repeated / collapsed photo texels
 }
 return {xyz,normal:n.map(c=>c/area),area,edges,colors:row.slice(0,3).map(v=>v.slice(3,6)),
  center:[0,1,2].map(k=>(xyz[0][k]+xyz[1][k]+xyz[2][k])/3)};
}
function testPair(a,b){
 if(square(a.center,b.center)>MATCH_M*MATCH_M||dot(a.normal,b.normal)<.993||Math.abs(a.area/b.area-1)>.19)return null;
 const options=[];
 const maxDistance=Math.min(MATCH_M,.22*Math.min(...a.edges,...b.edges));
 for(const order of PERMS){
  const d=order.map((q,i)=>square(a.xyz[i],b.xyz[q]));
  if(Math.max(...d)>maxDistance*maxDistance)continue;
  // A per-channel envelope alone can accept a changed contrast sign across
  // edge vertices. Keep the same spatial gradient on every edge as well.
  let ok=true;
  for(let i=0;i<3&&ok;i++){
   const j=(i+1)%3;
   for(let c=0;c<3;c++){
    const av=a.colors[i][c],bv=b.colors[order[i]][c];
    const ga=av-a.colors[j][c],gb=bv-b.colors[order[j]][c];
    if(Math.abs(av-bv)>18||Math.abs(ga-gb)>14){ok=false;break;}
   }
  }
  if(ok)options.push({order,score:Math.sqrt((d[0]+d[1]+d[2])/3)});
 }
 options.sort((x,y)=>x.score-y.score);
 return options.length===1?options[0]:null;
}

export function mergeEpochEvidence(primaryFaces,olderFaces,spanM){
 if(!Array.isArray(primaryFaces)||!Array.isArray(olderFaces)||primaryFaces.length>MAX_FACES||
    olderFaces.length>MAX_FACES||!number(spanM,10,600))return [];
 const bin=new Map();
 for(let olderIndex=0;olderIndex<olderFaces.length;olderIndex++){
  const t=safeTriangle(olderFaces[olderIndex],spanM,true);
  if(!t)continue;
  const k=kv(...t.center.map(v=>Math.floor(v/CELL_M)));
  const row=bin.get(k);
  if(row===null)continue;
  if(row&&row.length>=BUCKET_MAX){bin.set(k,null);continue;}
  if(row)row.push({t,olderIndex});else bin.set(k,[{t,olderIndex}]);
 }
 const matches=[], uses=new Map();
 for(let primaryIndex=0;primaryIndex<primaryFaces.length;primaryIndex++){
  const primary=safeTriangle(primaryFaces[primaryIndex],spanM,false);
  if(!primary)continue;
  const xyz=primary.center.map(v=>Math.floor(v/CELL_M));
  const options=[];
  let crowded=false;
  for(const x of [-1,0,1])for(const y of [-1,0,1])for(const z of [-1,0,1]){
   const candidates=bin.get(kv(xyz[0]+x,xyz[1]+y,xyz[2]+z));
   if(candidates===null){crowded=true;continue;}
   for(const c of candidates??[]){
    const match=testPair(primary,c.t);
    if(match)options.push({...match,olderIndex:c.olderIndex});
   }
  }
  if(crowded||options.length!==1)continue; // equally plausible old surfaces
  const {olderIndex,order}=options[0];
  matches.push({primaryIndex,olderIndex,order});
  uses.set(olderIndex,(uses.get(olderIndex)??0)+1);
 }
 // Do not let one historical triangle paint two coincident modern triangles.
 return matches.filter(m=>uses.get(m.olderIndex)===1);
}
