
"""Small calibrated depth witnesses for consensus across unique view pairs."""
import math
from pathlib import Path
import numpy as np

N=2**17


def frame(p,patch_to_ecef):
    lat=math.atan(math.sinh(math.pi*(1-2*(p['y']+.5)/N)))
    lon=2*math.pi*((p['x']+.5)/N-.5)
    a,b,c,d=math.sin(lat),math.cos(lat),math.sin(lon),math.cos(lon)
    axes=np.array([[-c,d,0],[-a*d,-a*c,b],[b*d,b*c,a]],dtype='f8')
    return patch_to_ecef(.5,.5,0.,p),axes


def store_evidence(target,doc,data,mesh,positions,patch_to_ecef):
    base,axes=frame(doc['patch'],patch_to_ecef)
    plane=data['xyz']
    ok=data['valid']
    h,w=ok.shape
    pose=np.asarray(data['rr']@data['r'].T,dtype='f8')
    means=np.asarray(data['o'],dtype='f8')
    scale=pose@axes.T
    cams=(np.stack([data['o'],data['o2']])-base)@axes.T
    offset=(means-base)@axes.T
    # Keep the exact source vertices. The common worker will additionally
    # query continuous *measured* reference depth at other pairs' projections.
    uv=np.asarray(positions,dtype=np.int32)
    u,v=uv.T
    interior=(u>=1)&(u<w-1)&(v>=1)&(v<h-1)
    u=np.clip(u,1,w-2)
    v=np.clip(v,1,h-2)
    c=plane[v,u]
    l,r,up,down=(plane[v,u-1],plane[v,u+1],plane[v-1,u],plane[v+1,u])
    a,b=r-l,down-up
    normal=np.cross(a,b)
    length=np.linalg.norm(normal,axis=-1)
    depth_extent=np.linalg.norm(np.stack([l,r,up,down])-c,axis=2)
    good=interior&ok[v,u]&ok[v,u-1]&ok[v,u+1]&ok[v-1,u]&ok[v+1,u]&np.isfinite(depth_extent).all(axis=0)
    good&=((length>.00001)&(np.max(depth_extent,axis=0)<2.5)&(np.max(depth_extent,axis=0)>0.002)&
           (np.linalg.norm(c-(l+r)*.5,axis=1)<.18)&(np.linalg.norm(c-(up+down)*.5,axis=1)<.18))
    candidates=np.flatnonzero(good)
    if len(candidates)<20:return
    xyz=(c[candidates].astype('f8')@scale+offset)
    norm=(normal[candidates].astype('f8')@scale)/length[candidates,None]
    vectors=xyz[:,None,:]-cams[None,:,:]
    unit=vectors/np.maximum(np.linalg.norm(vectors,axis=2,keepdims=True),.01)
    # Source observations must be seen by both of the contributing cameras.
    p=np.sum(norm*unit[:,0,:],axis=1)>0
    norm[p]*=-1
    valid=np.all(np.einsum('ij,ikj->ik',norm,unit)<=-.12,axis=1)&(
          (np.max(np.abs(xyz[:,:2]),axis=1)<550)&(xyz[:,2]>=-500)&(xyz[:,2]<=10000))
    q=np.flatnonzero(valid)
    if len(q)<20:return
    xyz,norm,unit=xyz[q],norm[q],unit[q]
    indices=np.where(candidates[q]<len(positions),candidates[q],-1).astype('i4')
    sigma=np.clip(data['uncertainty'][v[candidates[q]],u[candidates[q]]],.035,1.5)
    extra={}
    if doc.get('temporalFusionInput') is True:
        import re
        dates=[doc.get(k,{}).get('captureDate') for k in ('left','right')]
        hashes=[doc.get(k,{}).get('sha256') for k in ('left','right')]
        if (all(isinstance(d,str) and re.fullmatch(r'\d{4}-\d{2}-\d{2}',d) for d in dates)
                and all(isinstance(b,str) and re.fullmatch(r'[a-f0-9]{64}',b) for b in hashes)
                and hashes[0]!=hashes[1]):
            extra=dict(temporalDates=np.asarray(dates,dtype='S10'),temporalHashes=np.asarray(hashes,dtype='S64'),
                       temporalFaces=np.asarray(mesh['triangles'],dtype='i4'),
                       temporalPatch=np.asarray([doc['patch'][k] for k in ('z','x','y')],dtype='i4'))
    with Path(target).open('xb') as f:
        np.savez_compressed(f,xyz=xyz.astype('f4'),normal=norm.astype('f4'),rays=unit.astype('f4'),centres=cams,
            uncertainty=sigma.astype('f4'),indices=indices,frameBase=base,frameAxes=axes,
            cameraRect=means,rayRect=pose,projection=np.asarray(data['P'][:,:3],dtype='f8'),
            depth=np.where(ok,data['xyz'][:,:,2],0).astype('f4'),
            denseSigma=np.where(ok,data['uncertainty'],0).astype('f2'),**extra)
