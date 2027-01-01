// Rolling bounded work pool: finish order is independent of deterministic result order.
export async function orderedPool(items,limit,work,onDone=()=>{}){
 if(!Number.isInteger(limit)||limit<1)throw new RangeError('Invalid concurrency limit');
 const results=new Array(items.length);let next=0,done=0;
 async function run(){while(next<items.length){const i=next++;try{results[i]={status:'fulfilled',value:await work(items[i],i)};}catch(reason){results[i]={status:'rejected',reason};}onDone(++done);}}
 await Promise.all(Array.from({length:Math.min(limit,items.length)},run));return results;
}
