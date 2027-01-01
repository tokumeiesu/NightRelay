"""Bounded multi-angle plane sweep of licensed, registered RGB GeoTIFF chips.
Heights are ellipsoidal. Never add an absolute height to a terrain/orthometric DEM.
"""
from datetime import date
from hashlib import sha256
from pathlib import Path
import json
import math
import re
import numpy as np
import rasterio
from rasterio.transform import RPCTransformer
from scene_features import mean_box
from rpc_chip import prepare_raw_chip
from rpc_semantics import read_mask
from rpc_consensus import geometry_cliques, vote, agreed_stereo

N = 128
SIDES = 16

class RPCRejected(ValueError):
    """A registered byte-identical input cannot satisfy optical checks."""

def _read(folder, filename, maximum):
    path = folder / filename
    if path.is_symlink() or not path.is_file() or path.resolve().parent != folder.resolve():
        raise ValueError('unregistered path')
    if path.stat().st_size > maximum:
        raise ValueError('chip limit')
    return path.read_bytes()

def _chip(folder, entry, req=None, low=None, high=None):
    name = entry['file']
    if not re.fullmatch(r'[A-Za-z0-9_-]{1,80}\.tiff?',name,re.I):
        raise ValueError('not a chip name')
    if entry.get('kind')=='raw-geotiff':
        try:return prepare_raw_chip(folder/name,entry['sha256'],req,low,high)
        except (ValueError,OSError,rasterio.errors.RasterioError) as exc:
            raise RPCRejected(str(exc).splitlines()[0][:95]) from exc
    data = _read(folder,name,12*1024*1024)
    if sha256(data).hexdigest() != entry['sha256']:
        raise ValueError('chip hash')
    # MemoryFile: use embedded RPC00B coefficients only, never neighbouring sidecars.
    with rasterio.io.MemoryFile(data) as mem:
        with mem.open(driver='GTiff') as ds:
            if ds.driver!='GTiff' or ds.rpcs is None or ds.count!=3 or ds.dtypes!=('uint8',)*3:
                raise RPCRejected('embedded RPC and RGB8 required')
            if min(ds.width,ds.height)<128 or max(ds.width,ds.height)>2048:
                raise RPCRejected('chip dimensions')
            raw=ds.read()
            mask=ds.dataset_mask()>0
            return ds.rpcs, raw.transpose(1,2,0), mask, sha256(raw).hexdigest()

def _projector(rpc, x, y, levels):
    # Use the RPC model at every height, not a planar warp estimated from neighboring XYZ.
    grid=np.linspace(0,1,SIDES+1)
    u,v=np.meshgrid(grid,grid)
    lon=(x+u)*360/131072-180
    lat=np.degrees(np.arctan(np.sinh(np.pi*(1-2*(y+v)/131072))))
    h=len(levels)
    xyz=np.repeat(lon.ravel()[None,:],h,axis=0),np.repeat(lat.ravel()[None,:],h,axis=0)
    with RPCTransformer(rpc) as pr:
        r,c = pr.rowcol(xyz[0].ravel(),xyz[1].ravel(),
                         zs=np.repeat(levels,lon.size),op=np.positive)
    knots = np.array([c,r],dtype=np.float64).reshape(2,h,SIDES+1,SIDES+1)-.5
    if not np.isfinite(knots).all() or np.max(np.abs(knots))>8192:
        raise RPCRejected('invalid RPC region')
    q=(np.arange(N)+.5)*SIDES/N
    i=q.astype(int)
    a=q-i
    def at(level):
        k=knots[:,level]
        l=k[:,:,i]*(1-a)+k[:,:,i+1]*a
        return l[:,i,:]*(1-a[:,None])+l[:,i+1,:]*a[:,None]
    # Compare view directions in the same patch basis, correcting rotation and GSD.
    p = knots[:,0]
    mid = SIDES//2
    jac=np.column_stack(((p[:,mid,mid+1]-p[:,mid,mid-1])*SIDES/2,
                         (p[:,mid+1,mid]-p[:,mid-1,mid])*SIDES/2))
    if abs(np.linalg.det(jac))<64**2 or np.linalg.cond(jac)>12:
        raise RPCRejected('degenerate projection')
    shift=knots[:,-1,mid,mid]-p[:,mid,mid]
    return at, np.linalg.solve(jac,shift)*N

def _sample(rgb,mask,position):
    x,y=position
    h,w=mask.shape
    valid=(x>=0)&(x<w-1)&(y>=0)&(y<h-1)
    i=np.clip(x.astype(int),0,w-2)
    j=np.clip(y.astype(int),0,h-2)
    valid &= mask[j,i]&mask[j+1,i]&mask[j,i+1]&mask[j+1,i+1]
    ax,ay=(x-i)[...,None],(y-j)[...,None]
    pixels=(rgb[j,i]*(1-ax)+rgb[j,i+1]*ax)*(1-ay)+(rgb[j+1,i]*(1-ax)+rgb[j+1,i+1]*ax)*ay
    pixels[~valid]=0.
    return pixels,valid

def _ncc(a,b):
    ma,mb=mean_box(a,2),mean_box(b,2)
    va=mean_box(a*a,2)-ma*ma
    vb=mean_box(b*b,2)-mb*mb
    return np.where((va>20)&(vb>20),(mean_box(a*b,2)-ma*mb)/np.sqrt(np.maximum(va*vb,.001)),-1.)

def _solve(inputs,levels,base,epochs=None):
    if len(inputs)<2:return None
    explicit=base is not None
    possible,cliques=geometry_cliques([view[-1] for view in inputs])
    temporal=epochs is not None
    if temporal:
        newest=max(epochs)
        reference=[i for i,e in enumerate(epochs) if e==newest]
        current_bits=sum(1<<i for i in reference)
        cliques=[h for h in cliques if h[1]>=3 and h[0]&current_bits and h[0]&~current_bits]
    if not cliques:return None
    if len(inputs)==2:
        scores=np.zeros((len(levels),N,N),'f4')
        color=np.zeros((N,N,3),'u1')
        top=np.full((N,N),-2.)
        for k,level in enumerate(levels):
            samples=[_sample(rgb,mask,fn(k)) for fn,rgb,mask,_ in inputs]
            valid=mean_box(np.logical_and.reduce([v for _,v in samples]),2)>.999
            gray=[arr@np.array([.299,.587,.114]) for arr,_ in samples]
            pairs=[_ncc(gray[a],gray[b]) for a in range(len(samples)) for b in range(a)]
            score=np.median(pairs,axis=0) if len(pairs)>1 else pairs[0]
            score[~valid]=-1
            scores[k]=score
            best=score>top
            top[best]=score[best]
            color[best]=np.clip(np.mean([s[0][best] for s in samples],axis=0),0,255).astype('u1')
        winner=np.argmax(scores,axis=0)
        alt=np.max(np.where(np.abs(np.arange(len(levels))[:,None,None]-winner[None])>1,scores,-2),axis=0)
        ok=(top>.72)&(top-alt>.055)&(winner>0)&(winner<len(levels)-1)
        ok&=mean_box(ok,1)>.54
        confidence=np.where(ok,2,0).astype('u1')
        best_mask=np.where(ok,3,0).astype('u1')
        best_weak=np.zeros((N,N),bool)
    else:
        levels_count=len(levels)
        scores=np.full((levels_count,N,N),-1.,'f4')
        color=np.zeros((N,N,3),'u1')
        top=np.full((N,N),-2.,'f4')
        best_count=np.zeros((N,N),'u1')
        best_mask=np.zeros((N,N),'u1')
        best_weak=np.zeros((N,N),bool)
        weak_hypotheses=np.zeros(256,bool)
        for hypothesis in cliques:
            weak_hypotheses[hypothesis[0]]=hypothesis[3]
        weights=np.array([.299,.587,.114],'f4')
        # Unlike local NCC alone, fixed patch-level exposure offsets preserve
        # the small absolute differences needed to disambiguate weak motion.
        weak_scores_needed=not temporal and weak_hypotheses.any()
        if weak_scores_needed:
            reference_index=int(np.argmin(abs(levels-(base if explicit else np.median(levels)))))
            refs=[_sample(rgb,mask,project(reference_index)) for project,rgb,mask,_ in inputs]
            bands=[rgb.astype('f4') for rgb,_ in refs]
            offsets=[]
            for a,b in possible:
                shared=refs[a][1]&refs[b][1]
                # Limit correction to independently valid overlapping samples;
                # a changed or poorly shared scene receives no weak support.
                if shared.sum()<512:
                    offsets.append(None)
                else:
                    offset=np.median((bands[a]-bands[b])[shared],axis=0)
                    offsets.append(offset if np.max(np.abs(offset))<=18. else None)
        for k in range(levels_count):
            samples=[_sample(rgb,mask,fn(k)) for fn,rgb,mask,_ in inputs]
            visible=[mean_box(m,2)>.999 for _,m in samples]
            gray=[arr.astype('f4')@weights for arr,_ in samples]
            corr=[np.where(visible[a]&visible[b],_ncc(gray[a],gray[b]),-1.).astype('f4')
                  for a,b in possible]
            weak_corr=None
            if weak_scores_needed:
                weak_corr=[]
                for i,((a,b),offset) in enumerate(zip(possible,offsets)):
                    if offset is None:
                        weak_corr.append(np.full_like(corr[i],-1.))
                        continue
                    err=mean_box(np.max(np.abs(samples[a][0]-samples[b][0]-offset),axis=2),2)
                    # Fixed exposure and local feature agreement must both
                    # hold; neither edge alone is sufficient.
                    weak_corr.append(np.where(corr[i]>.86,
                        .24*corr[i]+.76*(1.-err/20.),-1.).astype('f4'))
            if temporal:
                # Correlation compares normalized local structure along
                # calibrated rays at this coordinate, not literal paint.
                score,mask,count=vote(corr,cliques,temporal=True)
            else:
                score,mask,count=vote(corr,cliques,weak_scores=weak_corr)
            scores[k]=score
            best=(count>=2)&(score>top)
            top[best]=score[best]
            best_count[best]=count[best]
            best_mask[best]=mask[best]
            best_weak[best]=weak_hypotheses[mask[best]]
            if best.any():
                # Use one strongest member's actual colour per point; don't
                # bake incompatible exposure or third-camera occlusion into RGB.
                quality=[np.maximum.reduce([v for (a,b),v in zip(possible,corr)
                    if (a==i or b==i)] or [np.full_like(score,-2.)]) for i in range(len(inputs))]
                q=np.asarray([np.where(mask&(1<<i),cost,-3.) if not temporal or i in reference
                    else np.full_like(score,-4.) for i,cost in enumerate(quality)])
                first=np.argmax(q,axis=0)
                for i,(rgb,_) in enumerate(samples):
                    select=best&(first==i)
                    color[select]=np.clip(rgb[select],0,255).astype('u1')
        winner,ok,confidence,color=agreed_stereo(scores,(top,best_count),color,mean_box,best_weak,temporal)
    return winner,ok,confidence,color,best_mask,best_weak


def load_views(req,folder,cameras=None,diagnostics=None):
    """Return height, accepted cells, orthorectified RGB and credit, or reject the set."""
    folder=Path(folder)
    data=_read(folder,f"17-{req['x']}-{req['y']}.json",32768)
    if sha256(data).hexdigest()!=req['views']:
        raise ValueError('manifest changed')
    d=json.loads(data)
    if (d.get('schema')!=1 or d.get('patch')!={'x':req['x'],'y':req['y'],'z':17}
        or d.get('datum')!='WGS84-ellipsoid' or d.get('rightsConfirmed') is not True
        or d.get('derivativesAllowed') is not True or d.get('registered') is not True):
        raise RPCRejected('rights, location or registration')
    if any(not isinstance(d.get(k),str) or not 1<=len(d[k].strip())<=96 or
           not d[k].isprintable() for k in ('source','license')):
        raise RPCRejected('attribution')
    if re.search(r'google|gstatic|cesium\s*ion|bing|virtualearth|mosaic|orthophoto|orthorectified|blue[ _-]?marble|s2cloudless|eoxcloudless|swissimage|(?:^|[^a-z0-9])(?:l2a|l1c)(?:$|[^a-z0-9])',d['source']+' / '+d['license'],re.I):
        raise RPCRejected('disallowed source for derived imagery')
    if not req.get('nc',False) and (d.get('noncommercial') is not False or
            re.search(r'non.?commercial|\bNC\b',d['license'],re.I)):
        raise RPCRejected('noncommercial disabled')
    chips=d['views']
    if not isinstance(chips,list) or not 1<=len(chips)<=8 or not all(isinstance(v,dict) for v in chips):
        raise RPCRejected('one to eight views')
    days=[v.get('captureDate') for v in chips]
    if len(chips)>3 or any('captureDate' in v for v in chips):
        try:
            if not all(isinstance(d,str) and re.fullmatch(r'\d{4}-\d{2}-\d{2}',d) and date.fromisoformat(d).isoformat()==d for d in days):
                raise ValueError('invalid date')
        except (ValueError,TypeError):
            raise RPCRejected('view acquisition dates are required for every photo in a dated set') from None
    low,high,step=d['minHeightM'],d['maxHeightM'],d['stepM']
    if not all(type(a) in (float,int) and math.isfinite(a) for a in (low,high,step)) or not (-500<=low<high<=9000 and .5<=step<=4 and 4<=(high-low)/step<=32):
        raise RPCRejected('height search')
    levels=np.arange(low,high+1.e-7,step)
    explicit='groundEllipsoidM' in d
    base=d.get('groundEllipsoidM')
    if explicit and (type(base) not in (float,int) or not math.isfinite(base) or
            not low<=base<=high-3.):
        raise RPCRejected('invalid single-view ground anchor')
    inputs=[]; loaded=[]
    seen=set(); budget=0
    for e in chips:
        name=e.get('file')
        if not isinstance(name,str) or not re.fullmatch(r'[A-Za-z0-9_-]{1,80}\.tiff?',name,re.I):
            raise RPCRejected('not a chip name')
        budget+=(folder/name).lstat().st_size
        if budget>768*1024*1024:raise RPCRejected('view input budget')
        rpc,rgb,mask,key=_chip(folder,e,req,low,high)
        if key in seen:
            raise RPCRejected('duplicate image')
        seen.add(key)
        fn,displacement=_projector(rpc,req['x'],req['y'],levels)
        inputs.append((fn,rgb,mask,displacement))
        try:
            semantics=read_mask(folder,e,mask.shape)
        except (ValueError,OSError,rasterio.errors.RasterioError) as exc:
            raise RPCRejected(('surface mask: '+str(exc)).splitlines()[0][:95]) from exc
        loaded.append((rpc,rgb,mask,semantics) if semantics is not None else (rpc,rgb,mask))
    def monocular(reason=None):
        k=int(np.argmin(abs(levels-base))) if explicit else len(levels)//2
        candidates=[]
        for n,(project,rgb,mask,displacement) in enumerate(inputs):
            if days[n] is not None and days[n]!=max(days):continue
            _,valid=_sample(rgb,mask,project(k))
            if valid.sum()>=512:
                # Prioritize a well-covered footprint; a stably oblique photo
                # can support more walls than a near-nadir view at equal coverage.
                tan=np.linalg.norm(displacement)*req['span']/(N*(levels[-1]-levels[0]))
                quality=valid.mean()*(.8+.2*min(1.,max(0.,tan)))
                candidates.append((quality,n))
        if not candidates:
            raise RPCRejected('single-view patch not covered')
        n=max(candidates,key=lambda q:q[0])[1]
        provenance={'ground':float(base) if explicit else None}
        if reason is not None:provenance['fallbackReason']=reason
        if cameras is not None:cameras.extend(([loaded[n]],levels,provenance))
        return (np.full((512,512),np.nan,'f4'),0,None,
                d['source']+' / '+d['license']+' / RPC single-view (ground-tied)')
    if len(loaded)==1:return monocular()
    mixed=len(set(days))>1
    epoch_indices=[i for i,day in enumerate(days) if not mixed or day==max(days)]
    # The most recent epoch is the only texture source. Earlier imagery
    # supplies height evidence for locally stable regions, never old paint.
    primary=_solve([inputs[i] for i in epoch_indices],levels,base)
    temporal=_solve(inputs,levels,base,days) if mixed else None
    if primary is None and temporal is None:
        if explicit:return monocular('insufficient-parallax')
        raise RPCRejected('insufficient parallax')
    if primary is None:
        primary=(np.zeros((N,N),np.intp),np.zeros((N,N),bool),np.zeros((N,N),'u1'),
                 np.zeros((N,N,3),'u1'),np.zeros((N,N),'u1'),np.zeros((N,N),bool))
    winner,ok,confidence,color,primary_masks,weak=primary
    primary_cells=int(ok.sum())
    primary_used=np.bitwise_or.reduce(primary_masks[ok],initial=0).item()
    used_bits=sum(1<<original for i,original in enumerate(epoch_indices) if primary_used&(1<<i))
    added=0
    if temporal is not None:
        tw,tok,tc,trgb,tm,twk=temporal
        # Never change an existing same-date estimate. Near that estimate,
        # reject a different-height patch rather than introduce a seam.
        missing=~ok&tok
        for dy,dx in ((-1,0),(1,0),(0,-1),(0,1)):
            adjacent=np.pad(ok,1)[1+dy:1+dy+N,1+dx:1+dx+N]
            local=np.pad(winner,1)[1+dy:1+dy+N,1+dx:1+dx+N]
            missing&=~adjacent|(np.abs(local-tw)<=max(2,round(3./step)))
        added=int(missing.sum())
        if added:
            winner[missing],confidence[missing],color[missing],weak[missing]=tw[missing],tc[missing],trgb[missing],twk[missing]
            ok|=missing
            used_bits|=np.bitwise_or.reduce(tm[missing],initial=0).item()
    weak_cells=int(np.count_nonzero(ok&weak))
    support=int(ok.sum())
    if support<32:
        if explicit:return monocular('weak-stereo')
        raise RPCRejected('no unambiguous stereo support')
    if diagnostics is not None:
        diagnostics.update(captureEpochVerified=all(v is not None for v in days),usedViews=int(used_bits).bit_count(),viewCount=len(inputs),
            weakGeometryCells=weak_cells,epochCount=len(set(days)) if days[0] is not None else 0,
            latestEpochCells=primary_cells,crossEpochCells=added,
            textureViewIds=[i+1 for i in epoch_indices],
            twoViewCells=int(np.count_nonzero(confidence==2)),threePlusCells=int(np.count_nonzero(confidence>=3)))
        if diagnostics.pop('includeEvidencePlane',False):
            diagnostics['evidencePlane']=confidence.copy()
    if cameras is not None:cameras.extend(([loaded[i] for i in epoch_indices],levels))
    elevation=np.where(ok,levels[winner],np.nan).astype('f4')
    color[~ok]=0
    large=lambda q:np.repeat(np.repeat(q,4,axis=0),4,axis=1)
    return large(elevation),support,large(color),d['source']+' / '+d['license']+' / RPC stereo (estimated)'
