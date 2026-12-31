
"""Fuse same-epoch calibrated depth maps only where independently visible.

The common surface is recomputed along its normal from confirmed pair
witnesses. Companion views are reprojected into their measured depth maps,
not merely asked whether an estimated point lands in the image.
"""
import importlib.util
import json
from pathlib import Path
import re
import sys
import numpy as np
from multiview_surface import fuse_surface_batches

_here=Path(__file__).parent
_spec=importlib.util.spec_from_file_location('nr_capture',_here/'capture-reconstruct.py')
_geo=importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_geo)
MAX=np.int32(30000)
MAX_BYTES=7*1024*1024


def _unit(v):
    return v/np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1.e-9)


def _xyz(points, data):
    return points@data['frameAxes']+data['frameBase']


def _projection(ecef,data):
    p=(ecef-data['cameraRect'])@data['rayRect'].T
    q=p@data['projection'].T
    with np.errstate(divide='ignore',invalid='ignore'):
        return q[:,:2]/q[:,2:],p[:,2]


def _interpolate(raw, uv):
    a=np.floor(uv).astype('i4')
    dx,dy=(uv-a).T
    u,v=a.T
    q=np.stack([raw[v,u],raw[v,u+1],raw[v+1,u],raw[v+1,u+1]],1)
    good=np.min(q,axis=1)>.2
    w=np.column_stack(((1-dx)*(1-dy), dx*(1-dy),(1-dx)*dy,dx*dy))
    return 1./np.sum(w/np.maximum(q,.15),axis=1),good


def _world_samples(target, data, match=.38):
    raw=data['depth']
    if not len(target):return None
    pixel,z=_projection(_xyz(target,data),data)
    h,w=raw.shape
    valid=np.isfinite(pixel).all(axis=1)&(z>.2)&(pixel[:,0]>=2)&(pixel[:,0]<w-3)&(pixel[:,1]>=2)&(pixel[:,1]<h-3)
    selected=np.flatnonzero(valid)
    if not len(selected):return None
    uv=pixel[selected]
    K=np.linalg.inv(data['projection'])
    rot=data['rayRect']@data['frameAxes'].T
    offset=(data['cameraRect']-data['frameBase'])@data['frameAxes'].T
    samples=[]
    for dx,dy in ((0,0),(-1,0),(1,0),(0,-1),(0,1)):
        xy=uv+np.array([dx,dy],dtype='f8')
        depth,ok=_interpolate(raw,xy)
        valid[selected]&=ok
        pin=(np.column_stack((xy,np.ones(len(uv))))@K.T)*depth[:,None]
        samples.append(pin@rot+offset)
    pts,l,r,u,d=samples
    normal=_unit(np.cross(r-l,d-u))
    diff=pts-target[selected]
    # Guard all neighboring reads. Do not average a depth break, and never
    # use the farther prediction behind a nearer measured foreground.
    valid[selected]&=((np.linalg.norm(diff,axis=1)<=match)&
                     (np.linalg.norm(pts-(l+r)*.5,axis=1)<.18)&
                     (np.linalg.norm(pts-(u+d)*.5,axis=1)<.18))
    cameras=data['centres']
    directions=_unit(pts[:,None]-cameras[None])
    wrong=(normal*directions[:,0]).sum(axis=1)>0
    normal[wrong]*=-1
    valid[selected]&=(np.einsum('ij,ikj->ik',normal,directions)<-.12).all(axis=1)&(np.linalg.norm(normal,axis=1)>.9)
    iy,ix=np.rint(uv[:,1]).astype('i4'),np.rint(uv[:,0]).astype('i4')
    sigma=data['denseSigma'][iy,ix].astype('f8')
    valid[selected]&=(sigma>.02)&(sigma<=1.5)
    keep=valid[selected]
    if not np.any(keep):return None
    return pts[keep],normal[keep],directions[keep],sigma[keep]


def _load(folder,row):
    i=row['index']
    if type(i) is not int or i<0 or i>=96:raise ValueError('invalid witness index')
    labels=row['pair']
    if not isinstance(labels,list) or len(labels)!=2 or not all(type(c) is int and 0<=c<48 for c in labels) or labels[0]==labels[1]:
        raise ValueError('invalid witness cameras')
    date=row['date']
    if not isinstance(date,str) or not re.fullmatch(r'\d{4}-\d{2}-\d{2}',date):raise ValueError('multiview requires known capture date')
    f=folder/f'pair-{i}.npz'
    if not 16<=f.stat().st_size<=MAX_BYTES:raise ValueError('witness size')
    with np.load(f,allow_pickle=False) as source:
        a={k:source[k] for k in ('xyz','normal','rays','centres','uncertainty','indices','frameBase','frameAxes',
                                     'cameraRect','rayRect','projection','depth','denseSigma')}
    n=len(a['indices'])
    dep=a['depth']
    expected={'xyz':(n,3),'normal':(n,3),'rays':(n,2,3),'centres':(2,3),'uncertainty':(n,),
        'indices':(n,),'frameBase':(3,),'frameAxes':(3,3),'cameraRect':(3,),'rayRect':(3,3),'projection':(3,3)}
    if not 20<=n<=1536 or not all(a[k].shape==shape and np.isfinite(a[k]).all() for k,shape in expected.items()) or \
       dep.ndim!=2 or not 32<=min(dep.shape)<=max(dep.shape)<=1600 or dep.size>1_600_000 or a['denseSigma'].shape!=dep.shape:
        raise ValueError('malformed witness')
    if np.any(a['indices']<0) or np.any(a['indices']>=1536) or len(np.unique(a['indices']))!=n:
        raise ValueError('mesh correspondence')
    return a


def run(doc,folder):
    rows=doc['rows']
    patch=doc['patch']
    if not 2<=len(rows)<=8 or len(set(r['date'] for r in rows))!=1 or len({i for r in rows for i in r['pair']})<3:
        raise ValueError('independent same-day witnesses required')
    src=[_load(folder,r) for r in rows]
    if any(not np.allclose(a['frameBase'],src[0]['frameBase'],atol=.0001,rtol=0) or
           not np.allclose(a['frameAxes'],src[0]['frameAxes'],atol=1.e-8,rtol=0) for a in src):
        raise ValueError('witness frame mismatch')
    result=[]
    for i,(row,a) in enumerate(zip(rows,src)):
        # Prefer every exact input mesh point. Cross-query equally from all
        # other pairs, so a dense/city center reference cannot starve a side.
        extra=np.concatenate([o['xyz'] for j,o in enumerate(src) if j!=i])
        cap=int(MAX//len(src)-len(a['xyz']))
        if len(extra)>cap:extra=extra[np.floor(np.arange(cap)*len(extra)/cap).astype('i4')]
        hit=_world_samples(extra,a)
        entry={k:a[k] for k in ('xyz','normal','rays','centres','uncertainty')}
        entry['cameras']=row['pair']
        if hit is not None:
            for k,values in zip(('xyz','normal','rays','uncertainty'),hit):
                entry[k]=np.concatenate([entry[k],values])
        result.append(entry)
    merged=fuse_surface_batches(result,match_m=.38,voxel_m=.42,max_points=int(MAX))
    outputs=[]
    for bi,(row,a) in enumerate(zip(rows,src)):
        refs=merged['base_refs']
        available=np.flatnonzero((refs[:,0]==bi)&(refs[:,1]<len(a['indices']))&merged['confirmed'])
        j=refs[available,1]
        if not len(j):continue
        changed=_xyz(merged['xyz'][available],a)
        original=_xyz(a['xyz'][j],a)
        before=_geo.ecef_to_patch(original,patch)
        after=_geo.ecef_to_patch(changed,patch)
        olduv,_=_projection(original,a)
        newuv,_=_projection(changed,a)
        move=np.linalg.norm(changed-original,axis=1)
        safe=(before[:,:2]>.015).all(axis=1)&(before[:,:2]<.985).all(axis=1)&(move<=.071)
        # Adjacent geographic cells must keep the exact original seam.
        after=np.where(safe[:,None],after,before)
        fields=[]
        for k,idx in enumerate(a['indices'][j]):
            if np.isfinite(after[k]).all():
                # Original UV may stay attached only under subpixel correction.
                texture=not bool(safe[k]) or bool(np.linalg.norm(olduv[k]-newuv[k])<=.60)
                fields.append([int(idx),*[round(float(t),9) for t in after[k]],
                               int(merged['camera_counts'][available[k]]),texture])
        outputs.append(dict(index=row['index'],corrections=fields))
    return dict(method='same-day-consensus-depth-v1', pairs=len(src),outputs=outputs)


if __name__=='__main__':
    src=Path(sys.argv[1])
    cfg=json.loads(src.read_bytes())
    print(json.dumps(run(cfg,src.parent),allow_nan=False,separators=(',',':')))
