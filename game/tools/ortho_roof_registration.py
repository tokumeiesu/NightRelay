"""Local alignment of a known building outline to one orthophoto.

Offsets move only the roof's image samples, never any footprint, walls,
collision, floor count, or geographic elevation. Weak/ambiguous evidence
fails closed to the unshifted image.
"""
import math
import numpy as np
from shapely import Polygon, contains_xy
from shapely.strtree import STRtree
from aerial_roofs import _water
from scene_features import no_plant

N=512
MAX_SHIFT_M=4.
TAG='orthophoto-roof-perimeter-v1'


def context(req):
    candidates=[]
    for ring in (req.get('masks') or [])+(req.get('footprints') or []):
        if not isinstance(ring,list) or not 3<=len(ring)<=128:continue
        poly=Polygon(np.asarray(ring)*N)
        if poly.is_valid and poly.area>8:
            candidates.append(poly)
    return dict(index=STRtree(candidates),obstructions=no_plant({**req,'masks':[]})|_water(req))


def _sample(image,points):
    x,y=(points-.5).transpose(2,0,1)
    i,j=np.floor(x).astype('i4'),np.floor(y).astype('i4')
    ax,ay=x-i,y-j
    ok=(i>=0)&(i+1<N)&(j>=0)&(j+1<N)
    i=np.clip(i,0,N-2);j=np.clip(j,0,N-2)
    return ((image[j,i]*(1.-ax[...,None])+image[j,i+1]*ax[...,None])*(1.-ay[...,None])+
            (image[j+1,i]*(1.-ax[...,None])+image[j+1,i+1]*ax[...,None])*ay[...,None]),ok


def align(ring,image,span,protected=None):
    pitch=span/N
    if image.shape!=(N,N,3) or not .08<=pitch<=.78 or not 4<=len(ring)<=12:
        return None
    xy=np.asarray(ring,dtype=float)*N
    poly=Polygon(xy)
    if not poly.is_valid or not 24<=poly.area*pitch*pitch<=1200 or poly.convex_hull.area>poly.area*1.09:
        return None
    dx=MAX_SHIFT_M/pitch
    margin=dx+3.5
    if np.min(xy)<margin or np.max(xy)>N-margin:
        return None
    rect=poly.minimum_rotated_rectangle
    if poly.area<.90*rect.area:
        return None
    area=np.sum(xy[:,0]*np.roll(xy[:,1],-1)-xy[:,1]*np.roll(xy[:,0],-1))
    edge=np.roll(xy,-1,axis=0)-xy
    length=np.linalg.norm(edge,axis=1)
    keep=length*pitch>=2.3
    if keep.sum()<4:return None
    e=edge[keep];l=length[keep]
    q=xy[keep,None,:]+np.linspace(.17,.83,9)[None,:,None]*e[:,None,:]
    normals=np.sign(area)*np.stack((e[:,1],-e[:,0]),axis=-1)/l[:,None]
    # Every candidate uses the same max 108 sample points and a radial bound.
    step=max(.48,pitch*1.05)/pitch
    steps=np.arange(-math.floor(dx/step),math.floor(dx/step)+1)*step
    positions=np.stack(np.meshgrid(steps,steps),axis=-1).reshape(-1,2)
    positions=positions[(np.linalg.norm(positions,axis=1)<=dx+1.e-8)&(np.max(abs(positions),axis=1)<=.026*N)]
    if not len(positions):return None
    obs=np.asarray(image,dtype=np.float32)
    pixels=q.reshape(-1,2)[None,...]+positions[:,None,:]
    normal=np.repeat(normals,9,axis=0)
    near=max(1.22,.46/pitch)
    far=max(near+.7,.88/pitch)
    valid=np.ones(pixels.shape[:2],bool)
    shift=np.linalg.norm(positions,axis=1)*pitch
    taps=[]
    for offset in (-far,-near,near,far):
        x=pixels+normal*offset
        p,ok=_sample(obs,x);valid&=ok;taps.append(p)
        if offset<0 and protected is not None:
            xi=np.clip(np.floor(x).astype('i4'),0,N-1)
            valid&=~protected['obstructions'][xi[...,1],xi[...,0]]
    if protected is not None:
        # Reject any candidate overlapping a separate mapped roof, not
        # merely when the two centroids coincide. Duplicate own rings are
        # recognized geometrically, even when their starting vertex differs.
        index=protected['index']
        for i in index.query(poly.buffer(dx)):
            other=index.geometries[i]
            overlap=poly.intersection(other).area
            if overlap/min(poly.area,other.area)>.91 and abs(poly.area-other.area)<=.16*poly.area:
                continue
            # Interior guard points capture area (not just edge support).
            inner=pixels-normal*far
            bad=contains_xy(other,inner[...,0],inner[...,1]).mean(axis=1)>.025
            valid[bad]=False
    inner=(taps[0]+taps[1])*.5
    outer=(taps[2]+taps[3])*.5
    delta=(inner-outer).reshape(-1,len(e),9,3)
    size=np.linalg.norm(delta,axis=-1)
    tone=np.median(delta,axis=-2)
    hue=np.linalg.norm(tone,axis=-1)
    coh=(delta*tone[:,:,None,:]).sum(-1)>=.52*size*hue[:,:,None]
    # Prefer a clean local boundary over a vegetation edge or a broad shadow.
    green=(inner[...,1]-inner[...,0]>10.)&(inner[...,1]-inner[...,2]>10.)
    usable=valid.reshape(-1,len(e),9)&~green.reshape(-1,len(e),9)&coh&(size>=22.)
    strengths=np.median(np.where(usable,np.minimum(size,85.),0.),axis=-1)
    support=(usable.sum(-1)>=7)&(strengths>=22)
    count=support.sum(axis=-1)
    cross=abs(normals[:,0,None]*normals[None,:,1]-normals[:,1,None]*normals[None,:,0])
    signs=normals@normals.T
    consistent_dir=np.any(support[:,:,None]&support[:,None,:]&(cross[None,:,:]>.76),axis=(1,2))
    opposed=np.any(support[:,:,None]&support[:,None,:]&(signs[None,:,:]<-.78),axis=(1,2))
    score=np.where((count>=4)&consistent_dir&opposed,
                   np.mean(np.where(support,strengths,0.),axis=1),0.)
    # A bounded translation requires material improvement AND a clear
    # isolated peak. Keep the original position when it is already strong.
    base=int(np.argmin(shift));winner=int(np.argmax(score-.7*shift))
    s=float(score[winner])
    if shift[winner]<.72 or s<max(24.,score[base]+9.,1.20*score[base]):
        return None
    distant=np.linalg.norm(positions-positions[winner],axis=1)*pitch>1.05
    if distant.any() and np.max(score[distant])>s-max(4.,s*.10):
        return None
    delta_w=positions[winner]/N
    if np.max(abs(delta_w))>.026:return None
    return {'orthoRoofOffset':[round(float(k),8) for k in delta_w],
            'orthoRoofEvidence':TAG,'orthoRoofEdgeCount':int(count[winner]),
            'orthoRoofShiftM':round(float(shift[winner]),2)}
