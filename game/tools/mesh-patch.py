"""Offline local-metric triangle sampling. Optional CuPy CUDA, CPU NumPy fallback.
Input must already be decoded, georeferenced ENU metres with independent reference
height in the SAME datum, road/protection classification provided by caller.
Produces collision-only triangles for small holes; no modification to source mesh.
"""
import json, sys, math
import numpy as np

def sample_mesh(vertices, triangles, positions, backend='auto'):
    xp=np;used='cpu'
    if backend not in ('auto','cpu','cuda'):raise ValueError('backend')
    if backend!='cpu':
        try:
            import cupy as cp
            if cp.cuda.runtime.getDeviceCount()<1:raise RuntimeError('No GPU')
            xp=cp;used='cuda'
        except Exception:
            if backend=='cuda':raise
    v=np.asarray(vertices,dtype=np.float64);i=np.asarray(triangles);p=np.asarray(positions,dtype=np.float64)
    if v.ndim!=2 or v.shape[1]!=3 or i.ndim!=2 or i.shape[1]!=3 or p.ndim!=2 or p.shape[1]!=2 or not 0<len(v)<=300000 or not 0<len(i)<=300000 or len(p)>4096 or not np.isfinite(v).all() or not np.isfinite(p).all() or not np.issubdtype(i.dtype,np.integer) or i.min()<0 or i.max()>=len(v):raise ValueError('Invalid mesh or sample budget')
    # Chunk both dimensions so GPU memory is bounded; no transfer of source geometry back.
    def calculate(xp):
        tri=xp.asarray(v[i]);q=xp.asarray(p);results=[];packed=[]
        # Invariants are computed once for all query batches.
        origin=tri[:,0];u0=tri[:,1]-origin;w0=tri[:,2]-origin;normal=xp.cross(u0,w0);den0=normal[:,2];nz0=xp.abs(den0)/xp.maximum(xp.linalg.norm(normal,axis=1),1e-10)
        for start in range(0,len(p),32):
            xy=q[start:start+32];best=xp.full(len(xy),-xp.inf);norm=xp.zeros(len(xy));low=xp.full(len(xy),xp.inf)
            for k in range(0,len(i),4096):
                a=origin[k:k+4096];u=u0[k:k+4096];w=w0[k:k+4096];den=den0[k:k+4096];safe=xp.where(xp.abs(den)>1e-10,den,1);d=xy[:,None,:]-a[None,:,:2]
                s=(d[:,:,0]*w[:,1]-d[:,:,1]*w[:,0])/safe;h=(u[:,0]*d[:,:,1]-u[:,1]*d[:,:,0])/safe
                ok=(xp.abs(den)>1e-10)&(s>=-1e-8)&(h>=-1e-8)&(s+h<=1+1e-8)
                z=a[:,2]+s*u[:,2]+h*w[:,2];high=xp.where(ok,z,-xp.inf);index=xp.argmax(high,axis=1);highest=xp.max(high,axis=1);nz=nz0[k:k+4096];norm=xp.where(highest>best,nz[index],norm);best=xp.maximum(best,highest);low=xp.minimum(low,xp.min(xp.where(ok,z,xp.inf),axis=1))
            packed.append(xp.stack((best,norm,low),axis=1))
        if packed:
            joined=xp.concatenate(packed,axis=0)
            for z,nz,lo in (joined if xp is np else xp.asnumpy(joined)):
                results.append(None if not math.isfinite(z) else {'z':float(z),'up':float(nz),'multiple':bool(z-lo>.05)})
        return results
    try:return calculate(xp),used
    except Exception:
        if backend=='auto' and xp is not np:return calculate(np),'cpu-fallback'
        raise

def repair(data,backend='auto'):
    queries=data['queries'];points=[]
    if not isinstance(queries,list) or len(queries)>819:raise ValueError('query budget')
    for q in queries:
        x,y,s=q['x'],q['y'],q['spacing'];
        if not all(math.isfinite(v) for v in (x,y,s,q['reference'])) or not .2<=s<=1:raise ValueError('query coordinates')
        points.extend([(x,y),(x-s,y),(x,y-s),(x+s,y),(x,y+s)])
    if not points:return {'backend':'none','patches':[]}
    hits,used=sample_mesh(data['vertices'],data['triangles'],points,backend);patches=[]
    for j,q in enumerate(queries):
        c,*e=hits[j*5:j*5+5];ref=q['reference'];s=q['spacing']
        # Only fill a small hole, not raised geometry. Collision-only output.
        if q.get('road') is not True or q.get('protected') is not False or c is not None or any(h is None or h['multiple'] or h['up']<.9 or abs(h['z']-ref)>.35 for h in e):continue
        z=[h['z'] for h in e];target=sum(z)/4
        if max(z)-min(z)>s*.25 or abs(target-ref)>.15:continue
        x,y=q['x'],q['y'];patches.append({'vertices':[[x,y,target]]+[[a,b,h['z']] for (a,b),h in zip(points[j*5+1:j*5+5],e)],'triangles':[[0,1,2],[0,2,3],[0,3,4],[0,4,1]],'collisionOnly':True})
    return {'backend':used,'patches':patches}
if __name__=='__main__':
    from pathlib import Path
    p=Path(sys.argv[1]);
    if p.stat().st_size>64*1024*1024:raise ValueError('input budget')
    print(json.dumps(repair(json.loads(p.read_text()),sys.argv[2] if len(sys.argv)>2 else 'auto'),allow_nan=False))
