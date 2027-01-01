"""Relative house-height candidate from locally matched original RPC viewpoints.
Roof and ground share an ellipsoidal frame; the difference is NOT a datum fix,
survey, collision input, estimate for hidden walls, or a full building body.
"""
import numpy as np
from shapely import contains_xy
from shapely.geometry import Polygon

N=128


def _window(p, pad=0):
    lo=np.maximum(0,np.floor(np.asarray(p.bounds[:2])*N).astype('i4')-pad)
    hi=np.minimum(N,np.ceil(np.asarray(p.bounds[2:])*N).astype('i4')+pad)
    x1,y1=lo;x2,y2=hi
    return (x1,y1,x2,y2) if x2>x1 and y2>y1 else None


def exclusions(rings):
    res=np.zeros((N,N),bool)
    if len(rings)>1800:return None
    for ring in rings:
        try:
            p=Polygon(ring)
            if not p.is_valid or p.area<=1.e-8:continue
            p=p.buffer(1.2/N)
            clip=_window(p)
            if clip is None:continue
            x1,y1,x2,y2=clip;y,x=np.mgrid[y1:y2,x1:x2]
            res[y1:y2,x1:x2]|=contains_xy(p,(x+.5)/N,(y+.5)/N)
        except (ValueError,TypeError):
            return None
    return res


def relative_house(ring, heights, votes, blocked, span, step):
    if (not np.isfinite(span) or span<=0 or span/N>2.45 or not .49<=step<=1.25 or
        heights.shape!=(N,N) or votes.shape!=(N,N) or blocked is None or blocked.shape!=(N,N)):
        return None
    p=Polygon(ring)
    if not p.is_valid or not 28<=p.area*span**2<=4500:return None
    m=span/N
    interior=p.buffer(-max(.52,.35*m)/span)
    if interior.is_empty:return None
    band=max(9.,3.8*m)/span
    clip=_window(p.buffer(band))
    if clip is None:return None
    x1,y1,x2,y2=clip
    if (x2-x1)*(y2-y1)>3100:return None
    y,x=np.mgrid[y1:y2,x1:x2];u,v=(x+.5)/N,(y+.5)/N
    idx=np.s_[y1:y2,x1:x2]
    inside=contains_xy(interior,u,v)
    outside=contains_xy(p.buffer(band),u,v)&~contains_xy(p.buffer(max(1.7,1.1*m)/span),u,v)&~blocked[idx]
    observed=np.isfinite(heights[idx])&(votes[idx]>=3)
    roof=inside&observed; ground=outside&observed
    if roof.sum()<max(8,inside.sum()*.56) or ground.sum()<max(12,outside.sum()*.24):return None
    # Separate patch sides, not several adjacent cells around one obstruction.
    cx,cy=p.centroid.coords[0]
    quadrant=(u>cx).astype('u1')+2*(v>cy).astype('u1')
    if np.sum(np.bincount(quadrant[roof],minlength=4)>=2)<3:return None
    if np.sum(np.bincount(quadrant[ground],minlength=4)>=3)<3:return None
    z=heights[idx]
    a,b=float(np.median(z[roof])),float(np.median(z[ground]))
    roof_spread=float(np.quantile(abs(z[roof]-a),.75))
    ground_spread=float(np.quantile(abs(z[ground]-b),.80))
    if roof_spread>max(.75,step*1.10) or ground_spread>max(.65,step*.90):return None
    h=a-b
    if not 3.0<=h<=85.:return None
    return {'source':'rpc-local-roof-ground-3plus-v1','relativeM':round(h,2),
            'roofCells':int(roof.sum()),'groundCells':int(ground.sum()),
            'heightStepM':float(step)}
