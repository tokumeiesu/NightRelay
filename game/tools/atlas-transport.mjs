// Preserve a shared request when adjacent views overlap. Never let the
// cancelled view keep all transfer slots until its HTTP timeout elapses.
export function atlasTransport(read){
 const active=new Map(),queue=[];
 let generation=0,closed=false,busy=0,timer=null,order=0,scheduled=false;
 function drop(task){
  if(active.get(task.key)===task)active.delete(task.key);
 }
 function retire(task){
  drop(task);
  if(task.controller)task.controller.abort();
  else task.reject(new Error('View moved'));
 }
 function run(){
  scheduled=false;
  queue.sort((a,b)=>a.rank-b.rank||a.order-b.order);
  while(!closed&&busy<4&&queue.length){
   const job=queue.shift();
   if(job.generation!==generation){retire(job);continue;}
   busy++;job.controller=new AbortController();
   Promise.resolve().then(()=>read(...job.args,job.controller.signal)).then(job.resolve,job.reject)
    .finally(()=>{drop(job);busy--;run();});
  }
 }
 function schedule(){
  if(!scheduled){scheduled=true;queueMicrotask(run);}
 }
 function abortOld(){
  timer=null;
  for(const job of active.values()){
   if(job.generation!==generation&&job.controller)retire(job);
  }
  schedule();
 }
 function advance(){
  generation++;
  for(const job of queue.splice(0))retire(job);
  // The new producer first inspects its own disk receipts. Allow this
  // short handover for already-running GETs to acquire their new owner.
  if(!timer)timer=setTimeout(abortOld,96);
  const epoch=generation;
  return function lane(rank=4){
   return function request(url,host,max=12*1024*1024,timeout=12500){
    if(closed||epoch!==generation)return Promise.reject(new Error('View moved'));
    const key=host+' / '+url;
    let job=active.get(key);
    if(job){
     job.rank=job.generation===epoch?Math.min(rank,job.rank):rank;
     job.generation=epoch;
     return job.promise.then(bytes=>{
      if(bytes.length>max)throw Error('Response exceeds limit');
      return bytes;
     });
    }
    let resolve,reject;
    const promise=new Promise((accept,fail)=>{resolve=accept;reject=fail;});
    job={key,rank,order:order++,generation:epoch,controller:null,
     args:[url,host,max,Math.min(timeout,12500)],promise,resolve,reject};
    active.set(key,job);queue.push(job);schedule();
    return promise;
   };
  };
 }
 function stop(){
  closed=true;generation++;
  clearTimeout(timer);timer=null;queue.length=0;
  for(const job of active.values())retire(job);
 }
 return {advance,stop};
}
