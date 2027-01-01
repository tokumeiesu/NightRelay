// Version policy is separate from engine discovery, project source and provider data.
// A supported candidate is not a certificate of an actual successful build.
export const enginePolicy=Object.freeze({
 '5.7':{state:'candidate',cesium:'release',rank:20},
 '5.8':{state:'recommended',cesium:'release',rank:30},
 '5.9':{state:'candidate',cesium:'source-experimental',rank:10},
});
export function engineProfile(major,minor){
 const association=`${major}.${minor}`,p=enginePolicy[association];
 return p?{association,...p,supported:true}:{association,state:'unvalidated',cesium:'unknown',rank:0,supported:false};
}
// Do not override a user pin; only rank when automatic discovery has no pin.
export function chooseAutomatic(engines,{local=false}={}){
 const candidates=engines.filter(e=>e.supported);
 const score=e=>(e.buildReadiness?.ready===false?-1000:0)+(local?0:(e.cesiumReady?100:0))+engineProfile(e.major,e.minor).rank;
 return candidates.sort((a,b)=>score(b)-score(a)||b.major-a.major||b.minor-a.minor||b.patch-a.patch||a.root.localeCompare(b.root))[0]??null;
}
