"""Cross-epoch confirmation for independently calibrated original photographs.

Never unlocks geometry from the map, moves a point, or admits an unverified
pair. All face corners, the centre and edge interiors must independently
agree in coordinates with independent calibrated witnesses. If no one
witness covers the face, require a spatially connected group with no
conflicting coherent depth. Colour cannot overrule geometric evidence.
"""
from datetime import date
import json
from pathlib import Path
import sys
from zipfile import ZipFile
import numpy as np

METHOD='cross-epoch-stable-depth-v1'
_SEEN=np.array([[1,0,0],[0,1,0],[0,0,1],[1/3,1/3,1/3],[.48,.48,.04],[.48,.04,.48],[.04,.48,.48]])
_SPACE=((0,0),(-2,0),(2,0),(0,-2),(0,2))
_BASE_KEYS=('xyz','normal','centres','uncertainty','indices','frameBase','frameAxes','cameraRect','rayRect','projection','depth','denseSigma')
_TIME_KEYS=('temporalDates','temporalHashes','temporalFaces','temporalPatch')


def _date(d):
    if not isinstance(d,str) or len(d)!=10 or date.fromisoformat(d).isoformat()!=d:
        raise ValueError('cross-epoch capture date required')
    return d


def _unit(x):
    return x/np.maximum(1.e-9,np.linalg.norm(x,axis=-1,keepdims=True))


def _pose_ok(r):
    return r.shape==(3,3) and np.isfinite(r).all() and np.allclose(r@r.T,np.eye(3),atol=1.e-5) and abs(abs(np.linalg.det(r))-1)<1.e-5


def _load(folder,row,patch):
    i=row['index'];pair=row['pair'];dates=row['dates']
    if (type(i) is not int or not 0<=i<96 or type(pair) is not list or len(pair)!=2
            or any(type(k) is not int or not 0<=k<48 for k in pair) or pair[0]==pair[1] or
            type(dates) is not list or len(dates)!=2):
        raise ValueError('invalid cross-epoch witness identity')
    dates=[_date(d) for d in dates]
    f=folder/f'pair-{i}.npz'
    if not 16<=f.stat().st_size<=10*1024*1024:raise ValueError('cross-epoch witness size')
    with ZipFile(f) as z:
        entries=z.infolist()
        if (len(entries)>32 or len({e.filename for e in entries})!=len(entries)
                or sum(e.file_size for e in entries)>16*1024*1024):
            raise ValueError('cross-epoch witness expansion limit')
    with np.load(f,allow_pickle=False) as src:
        a={k:src[k] for k in (*_BASE_KEYS,*_TIME_KEYS)}
    n=len(a['indices']);d=a['depth'];faces=a['temporalFaces']
    shapes={'xyz':(n,3),'normal':(n,3),'centres':(2,3),'uncertainty':(n,),'indices':(n,),
            'frameBase':(3,),'frameAxes':(3,3),'cameraRect':(3,),'rayRect':(3,3),'projection':(3,3),
            'temporalPatch':(3,)}
    if (not 20<=n<=1536 or not all(a[k].shape==v and np.isfinite(a[k]).all() for k,v in shapes.items())
            or not all(_pose_ok(a[k]) for k in ('frameAxes','rayRect'))
            or a['indices'].dtype.kind not in 'iu' or len(np.unique(a['indices']))!=n
            or np.min(a['indices'])<0 or np.max(a['indices'])>=1536
            or d.ndim!=2 or not 32<=min(d.shape)<=max(d.shape)<=1600 or d.size>1_600_000
            or a['denseSigma'].shape!=d.shape or not np.isfinite(d).all() or np.any(d<0)
            or not np.isfinite(a['denseSigma']).all() or np.any(a['denseSigma']<0)
            or faces.ndim!=2 or faces.shape[1]!=3 or not 4<=len(faces)<=2048
            or faces.dtype.kind not in 'iu' or np.min(faces)<0 or np.max(faces)>=1536
            or a['temporalDates'].shape!=(2,) or a['temporalDates'].dtype.str!='|S10'
            or a['temporalHashes'].shape!=(2,) or a['temporalHashes'].dtype.str!='|S64'):
        raise ValueError('malformed cross-epoch witness')
    wdates=[v.decode('ascii') for v in a['temporalDates']]
    hashes=[v.decode('ascii') for v in a['temporalHashes']]
    if (wdates!=dates or ('hashes' in row and row['hashes']!=hashes) or len(set(hashes))!=2 or
        any(len(q)!=64 or any(c not in '0123456789abcdef' for c in q) for q in hashes)):
        raise ValueError('witness acquisition or original byte identity changed')
    a['dates']=dates;a['hashes']=hashes;a['row']=row
    if not np.array_equal(a['temporalPatch'],patch):raise ValueError('witness geographic patch mismatch')
    c=(a['cameraRect']-a['frameBase'])@a['frameAxes'].T
    if not np.allclose(c,a['centres'][0],atol=.03,rtol=0):
        raise ValueError('witness camera-origin mismatch')
    k=a['projection']
    if not (np.allclose(k[2],[0,0,1],atol=1.e-7) and min(k[0,0],k[1,1])>0):
        raise ValueError('witness intrinsics')
    a['stage']=(k,np.linalg.inv(k),a['rayRect']@a['frameAxes'].T,c)
    return a


def _projection(points,stage):
    k,_,r,c=stage;p=(points-c)@r.T;q=p@k.T
    with np.errstate(divide='ignore',invalid='ignore'):
        return q[:,:2]/q[:,2:],p[:,2]


def _depth(arr,uv):
    base=np.floor(uv).astype('i4');dx,dy=(uv-base).T;x,y=base.T
    vals=np.stack((arr[y,x],arr[y,x+1],arr[y+1,x],arr[y+1,x+1]),1).astype('f8')
    wt=np.column_stack(((1-dx)*(1-dy),dx*(1-dy),(1-dx)*dy,dx*dy))
    valid=(vals>.2).all(axis=1)
    rho=1./np.maximum(vals,.15)
    curl=np.abs(rho[:,0]+rho[:,3]-rho[:,1]-rho[:,2])
    valid&=(curl*np.square(vals.mean(axis=1))<=.18)
    # A subpixel sample must not interpolate through a depth edge, even
    # when all four pixels have stereo. At 2px-scale the 3D checks below
    # separately distinguish a smooth tilted plane from an occluder.
    return 1./np.sum(wt/np.maximum(vals,.15),axis=1),valid


def _observations(points,a):
    dep=a['depth'];h,w=dep.shape;st=a['stage'];uv,z=_projection(points,st)
    good=(z>.2)&np.isfinite(uv).all(axis=1)&(uv[:,0]>=2)&(uv[:,1]>=2)&(uv[:,0]<w-3)&(uv[:,1]<h-3)
    ids=np.flatnonzero(good)
    normal=np.zeros_like(points);xyz=np.zeros_like(points)
    uncertainty=np.full(len(points),np.inf)
    if not len(ids):return good,xyz,normal,uncertainty
    _,inv,r,c=st;u=uv[ids]
    dense=[]
    for dx,dy in _SPACE:
        a_uv=u+[dx,dy];z,valid=_depth(dep,a_uv)
        good[ids]&=valid
        pin=(np.column_stack((a_uv,np.ones(len(ids))))@inv.T)*z[:,None]
        dense.append(pin@r+c)
    q,l,rr,t,b=dense
    n=_unit(np.cross(rr-l,b-t))
    rays=_unit(q[:,None]-a['centres'][None])
    sig=a['denseSigma'][np.rint(u[:,1]).astype('i4'),np.rint(u[:,0]).astype('i4')]
    n[(n*rays[:,0]).sum(axis=1)>0]*=-1
    good[ids]&=(np.linalg.norm(q-(l+rr)*.5,axis=1)<.22)&(np.linalg.norm(q-(t+b)*.5,axis=1)<.22)
    good[ids]&=(np.einsum('ij,ikj->ik',n,rays)<-.14).all(axis=1)&(np.linalg.norm(n,axis=1)>.9)
    good[ids]&=((rays[:,0]*rays[:,1]).sum(axis=1)<.999986)&(sig>.02)&(sig<=1.5)
    xyz[ids]=q;normal[ids]=n;uncertainty[ids]=sig
    return good,xyz,normal,uncertainty


def _ordered_faces(a):
    table=np.full(1536,-1,dtype='i4');table[a['indices']]=np.arange(len(a['indices']))
    mapped=table[a['temporalFaces']]
    ids=np.flatnonzero((mapped>=0).all(axis=1))
    tri=a['xyz'][mapped[ids]].astype('f8')
    return ids,tri,a['normal'][mapped[ids]],a['uncertainty'][mapped[ids]]


_PROBE_BITS=1<<np.arange(len(_SEEN),dtype='i4')
_ALL_PROBES=(1<<len(_SEEN))-1


def _median_supported(values,mask):
    n=mask.sum(axis=1)
    data=np.sort(np.where(mask,values,np.inf),axis=1)
    rows=np.arange(len(n))
    lo=data[rows,np.maximum(0,(n-1)//2)]
    hi=data[rows,np.maximum(0,n//2)]
    return np.where(n>0,(lo+hi)*.5,-1.)


def _cover(probes,parts):
    """Return a connected set of corroborators, never a bag of isolated votes.

    Two partial witnesses must agree at >=2 spatially separated shared
    probes. The separation is measured in metres on the actual triangle;
    a single shared corner, duplicate probe, or tiny overlap is insufficient.
    """
    if len(parts)<2:return []
    scale=max(np.linalg.norm(probes[i]-probes[j]) for i in range(3) for j in range(i+1,3))
    radius=max(.10,.14*scale)
    overlap=[(1<<i)|(1<<j) for i in range(len(probes)) for j in range(i+1,len(probes))
             if np.linalg.norm(probes[i]-probes[j])>=radius]
    if not overlap:return []
    seen=set()
    for i in range(len(parts)):
        if i in seen:continue
        component=[i];seen.add(i);covered=0
        for u in component:
            m=parts[u][1];covered|=m
            for v,(_,n) in enumerate(parts):
                if v not in seen and any((m&n&both)==both for both in overlap):
                    seen.add(v);component.append(v)
        if covered==_ALL_PROBES and len(component)>1:return [parts[v][0] for v in component]
    return []


def run(doc,folder):
    latest=_date(doc['latest']);rows=doc['rows']
    if type(rows) is not list or not 2<=len(rows)<=8 or len({r['index'] for r in rows})!=len(rows):
        raise ValueError('cross-epoch witness count')
    p=doc['patch'];patch=[p.get(k) for k in ('z','x','y')]
    if any(type(k) is not int for k in patch) or patch[0]!=17 or not all(0<=k<2**17 for k in patch[1:]):
        raise ValueError('invalid geographic witness patch')
    src=[_load(folder,q,patch) for q in rows]
    if latest!=max(d for a in src for d in a['dates']):raise ValueError('latest source date mismatch')
    physical=[];labels={};hash_ids={};pairs=set()
    for a in src:
        if (not np.allclose(a['frameBase'],src[0]['frameBase'],atol=.0001,rtol=0)
                or not np.allclose(a['frameAxes'],src[0]['frameAxes'],atol=1.e-8,rtol=0)):
            raise ValueError('cross-epoch witness frame mismatch')
        pair=tuple(sorted(a['row']['pair']))
        if pair in pairs:raise ValueError('repeat witness pairing')
        pairs.add(pair)
        ids=[]
        for k,ctr,d,hash in zip(a['row']['pair'],a['centres'],a['dates'],a['hashes']):
            if k in labels:
                old_c,old_date,old_hash,pos=labels[k]
                if d!=old_date or hash!=old_hash or np.linalg.norm(ctr-old_c)>.06:raise ValueError('camera identity changed between epochs')
            else:
                if hash in hash_ids:raise ValueError('same original re-labelled as an independent view')
                hash_ids[hash]=k
                pos=next((j for j,c in enumerate(physical) if np.linalg.norm(c-ctr)<.25),len(physical))
                if pos==len(physical):physical.append(ctr)
                labels[k]=(ctr,d,hash,pos)
            ids.append(pos)
        if ids[0]==ids[1]:raise ValueError('duplicate physical camera in pair')
        a['ids']=set(ids)
    outputs=[]
    for a in src:
        if latest not in a['dates'] or len(set(a['dates']))!=2:continue
        face_ids,tri,normals,source_sigma=_ordered_faces(a)
        if not len(tri):continue
        wanted=(_SEEN@tri).reshape(-1,3)
        found=np.zeros(len(face_ids),bool);counts=np.zeros(len(face_ids),dtype='i4')
        contributors={labels[k][3]:k for k in a['row']['pair']}
        ga,xa,na,sa=_observations(wanted,a)
        world_normal=_unit(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]))
        world_normal*=np.where((world_normal*normals.mean(axis=1)).sum(axis=1)>=0.,1.,-1.)[:,None]
        fn=np.repeat(world_normal,len(_SEEN),axis=0)
        source_sigma=np.repeat(source_sigma.max(axis=1),len(_SEEN))
        ga&=(np.linalg.norm(xa-wanted,axis=1)<=np.minimum(.32,.14+.25*(sa+source_sigma)))
        nprobes=len(_SEEN)
        a_normal=(na*fn).sum(axis=1).reshape(-1,nprobes)
        # Real stereo depth is quantized at the pixel scale. A single noisy
        # two-pixel derivative is not a vote against an entire measured face;
        # fit the direction jointly over already corroborated face probes.
        direction_a=_unit(na.reshape(-1,nprobes,3).sum(axis=1))
        partial=[]
        conflict=np.zeros(len(face_ids),bool)
        all_base=ga.reshape(-1,nprobes).all(axis=1)
        for b_index,b in enumerate(src):
            views=len(a['ids']|b['ids'])
            if b is a or views<3:continue
            gb,xb,nb,sb=_observations(wanted,b)
            distance=np.linalg.norm(xa-xb,axis=1)
            good=ga&gb&(distance<=np.minimum(.42,.18+.28*(sa+sb)))
            db=(na*nb).sum(axis=1).reshape(-1,nprobes)
            b_normals=nb.reshape(-1,nprobes,3)
            direction_b=_unit(b_normals.sum(axis=1))
            normals_support=((direction_a*world_normal).sum(axis=1)>.90)&((direction_a*direction_b).sum(axis=1)>.92)&(
                np.median(a_normal,axis=1)>.81)&(np.median(db,axis=1)>.78)&(db.min(axis=1)>.30)
            # Preserve the original, stronger one-witness path.
            proof=good.reshape(-1,nprobes).all(axis=1)&normals_support
            if proof.any():
                for k in b['row']['pair']:contributors.setdefault(labels[k][3],k)
            found|=proof;counts[proof]=np.maximum(counts[proof],views)
            # Missing samples abstain; a coherent measured surface in another
            # position (or an opposed normal) is evidence against coalition.
            conflict|=(ga&gb&((distance>np.minimum(.65,.32+.30*(sa+sb)))|
                               (db.reshape(-1)<.30))).reshape(-1,nprobes).any(axis=1)
            mask=good.reshape(-1,nprobes)&(db>.30)
            subset=_unit((b_normals*mask[...,None]).sum(axis=1))
            enough=(mask.sum(axis=1)>=3)&all_base&((direction_a*world_normal).sum(axis=1)>.90)&(
                (direction_a*subset).sum(axis=1)>.92)&(_median_supported(a_normal,mask)>.81)&(
                _median_supported(db,mask)>.78)
            bitmask=np.where(enough,(mask*_PROBE_BITS).sum(axis=1),0)
            if bitmask.any():partial.append((b_index,bitmask))
        if len(partial)>=2:
            potential=np.bitwise_or.reduce([mask for _,mask in partial])
            candidates=np.flatnonzero(all_base&~found&~conflict&(potential==_ALL_PROBES))
            points=wanted.reshape(-1,nprobes,3)
            for f in candidates:
                used=_cover(points[f],[(idx,int(mask[f])) for idx,mask in partial if mask[f]])
                if not used:continue
                physical=set(a['ids'])
                for idx in used:
                    physical.update(src[idx]['ids'])
                    for k in src[idx]['row']['pair']:contributors.setdefault(labels[k][3],k)
                found[f]=True;counts[f]=len(physical)
        if found.any():
            stable=face_ids[found]
            outputs.append(dict(index=a['row']['index'],stableFaces=stable.astype(int).tolist(),
                                stableVertices=np.unique(a['temporalFaces'][stable]).astype(int).tolist(),
                                cameras=sorted(contributors.values()),views=int(counts[found].min())))
    return dict(method=METHOD,outputs=outputs)


if __name__=='__main__':
    cfg=Path(sys.argv[1])
    print(json.dumps(run(json.loads(cfg.read_bytes()),cfg.parent),allow_nan=False,separators=(',',':')))
