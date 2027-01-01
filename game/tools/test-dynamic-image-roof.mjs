import assert from 'node:assert/strict';
import {dynamicImageRoof} from './dynamic-image-roof.mjs';
import {triangulate} from './window.mjs';
const span=100, geo=p=>p.map(v=>v/span);
function row(coords){
 const t=triangulate(coords);assert.ok(t);
 return {ring:t.ring.map(geo),triangles:t.triangles,height:8,recoveredBuilding:true,visualOnly:true,roofImageEvidence:true,roofColor:'#568574'};
}
const shape={role:'aerial-ortho',gsd:.1,source:'fixture'};
const line=(a,b,kind='appearance')=>({points:[geo(a),geo(b)],kind,score:50});
const rectangle=row([[0,0],[12,0],[12,6],[0,6]]);
const compound=row([[0,0],[12,0],[12,4],[6,4],[6,9],[0,9]]);
const single=dynamicImageRoof(rectangle,[{...shape,lines:[line([.15,3],[11.85,3])]}],span);
assert.ok(single&&single.mesh.kind==='dynamic-ridge-image-roof');
const multi=dynamicImageRoof(compound,[{...shape,lines:[line([.15,1.7],[11.85,1.7]),line([6,1.73],[6,4])]}],span);
assert.ok(multi&&multi.mesh.kind==='dynamic-compound-image-roof'&&multi.mesh.creases.some(q=>q.kind==='valley'));
assert.ok(multi.mesh.faces.length>single.mesh.faces.length);
assert.equal(rectangle.roofColor,'#568574');
assert.equal(dynamicImageRoof(rectangle,[{...shape,lines:[line([.15,3],[11.85,3],'shade')]}],span),null);
assert.equal(dynamicImageRoof(rectangle,[{...shape,role:'satellite-ortho',gsd:10,lines:[line([.15,3],[11.85,3])]}],span),null);
assert.ok(dynamicImageRoof(rectangle,[{...shape,role:'satellite-ortho',gsd:.3,lines:[line([.15,3],[11.85,3])]}],span).roles.includes('satellite-ortho'));
assert.equal(dynamicImageRoof({...rectangle,observedRoofOnSite:true},[{...shape,lines:[line([.15,3],[11.85,3])]}],span),null);
console.log(JSON.stringify({simplePanels:single.mesh.faces.length,compoundPanels:multi.mesh.faces.length,simpleRise:single.mesh.rise,compoundRise:multi.mesh.rise,creases:multi.mesh.creases}));

