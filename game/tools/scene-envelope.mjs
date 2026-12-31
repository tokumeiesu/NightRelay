// Region transfer cap is independent of the on-disk atlas. Keep the shared
// road graph (including complete bridge/tunnel spans) and collision lattice;
// stream excess decorations and distant buildings from their local sections.
import {Buffer} from 'node:buffer';
const bytes=o=>Buffer.byteLength(JSON.stringify(o));
const encode=o=>Buffer.from(JSON.stringify(o));
export function sceneBytes(value,limit=32*1024*1024){
 const full=encode(value);
 if(full.length<=limit)return full;
 const region={...value};
 let size=full.length;
 for(const key of ['openAssets','buildings']){
  if(!Array.isArray(value[key]))continue;
  region[key]=value[key].map(q=>{
   if(!q.openModel)return q;
   const {openModel,...local}=q;size-=openModel.length+15;return local;
  });
 }
 if(size<=limit){
  const result=encode(region);if(result.length<=limit)return result;
 }
 // All extras are still recoverable via the regional cache. Section rows
 // arrive near-first. A window gives its central neighbourhood precedence.
 const center=Number.isInteger(value.section)?value.section:Math.floor((value.window?.width??1)**2/2);
 const rank=(b,i)=>(b.tileSection===center?0:1)*100000000+(b.openShape?0:b.observedHeight?1:2)*1000000+i;
 const deferred={};
 for(const key of ['openAssets','buildings']){
  const rows=region[key];
  if(!rows?.length||size+1024<=limit)continue;
  const eligible=rows.map((b,i)=>({i,score:rank(b,i)})).sort((a,b)=>b.score-a.score);
  const omit=new Set();
  for(const {i} of eligible){
   if(size+1024<=limit)break;
   omit.add(i);size-=bytes(rows[i])+1;
  }
  deferred[key]=omit.size;
  region[key]=rows.filter((_,i)=>!omit.has(i));
 }
 region.deferredGeometry=deferred;
 if(value.window?.tiles&&Object.keys(deferred).length){
  // Permit the live publisher to repopulate the sections even if the
  // survey file itself has not changed since this quick window was cut.
  region.window={...value.window,tiles:value.window.tiles.map(q=>({...q,openCity:'',openRevision:''}))};
 }
 const result=encode(region);
 if(result.length>limit)throw Error('Region road and terrain payload exceeds the transport budget');
 return result;
}
