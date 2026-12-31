"""Optional local ellipsoid tie from three independent, known-height roofs.

This does not turn one photograph into a surveyed DEM. Roof evidence is
native to the licensed RPC image; geometry and heights must come from an
independent mapped source. No orthometric elevation or inferred height enters.
"""

import numpy as np
from rpc_semantics import ROOF, eligible as semantic_ok

EVIDENCE = frozenset(('plateau:measuredHeight', 'overture:height', 'gba:height',
                      'relative-lidar-envelope'))
MIN_SUPPORT = 3
MAX_ROWS = 5000
MAX_TEST = 24
MAX_LOCAL_RADIUS = 120.
MAX_SPREAD = 2.


def _geometry(row, span):
    if (not isinstance(row, dict) or row.get('heightInferred') or row.get('flat') is not True
            or row.get('roofMesh') or row.get('pyramid')
            or type(row.get('anchorHeightEvidence')) is not str
            or row['anchorHeightEvidence'] not in EVIDENCE):
        return None
    h = row.get('height')
    ring = row.get('ring')
    if type(h) not in (int, float) or not 3 <= h <= 180 or not isinstance(ring, (tuple, list)) or not 4 <= len(ring) <= 16:
        return None
    try:
        a = np.asarray(ring, dtype=float)
    except (TypeError, ValueError):
        return None
    if a.shape != (len(ring), 2) or not np.isfinite(a).all() or np.any((a < 0) | (a > 1)):
        return None
    angles = np.roll(a, -1, axis=0)-a
    area = abs((a[:, 0]*np.roll(a[:, 1],-1)-a[:, 1]*np.roll(a[:, 0],-1)).sum()) * span**2/2
    if not 24 <= area <= 4000 or np.count_nonzero(np.linalg.norm(angles, axis=1)*span >= 4) < 4:
        return None
    return a, float(h), a.mean(axis=0), area


def _fit(ring, height, levels, project, sample, rgb, mask, semantics):
    # Manifest levels are an envelope for both the base and projected roofs.
    # A winning boundary level is rejected instead of extending the envelope.
    candidates = np.arange(levels[0], levels[-1]-height+.0001, .5)
    if not 9 <= len(candidates) <= 257:
        return None
    n = len(candidates)
    fractions = np.linspace(.18, .82, 13)
    xy = ring[:, None, :]+(np.roll(ring,-1,axis=0)-ring)[:, None, :]*fractions[None,:,None]

    def at(points):
        return np.asarray(project(np.concatenate((
            np.broadcast_to(points,(n,*points.shape)),
            np.broadcast_to((candidates+height).reshape((n,)+(1,)*points.ndim),
                            (n,*points.shape[:-1],1))), axis=-1)), dtype=float)

    px, corners = at(xy), at(ring)
    if (px.shape!=(n,len(ring),len(fractions),2) or corners.shape!=(n,len(ring),2)
            or not np.isfinite(px).all() or not np.isfinite(corners).all()):
        return None
    edges = np.roll(corners,-1,axis=1)-corners
    length = np.linalg.norm(edges, axis=-1)
    area = (corners[...,0]*np.roll(corners[...,1],-1,axis=1)
            -corners[...,1]*np.roll(corners[...,0],-1,axis=1)).sum(axis=1)*.5
    if np.min(np.abs(area)) < 105 or np.any(np.sign(area)!=np.sign(area[n//2])):
        return None
    out = np.stack((edges[...,1],-edges[...,0]),axis=-1)/np.maximum(.001,length[...,None])
    out *= np.sign(area)[:,None,None]
    displacement = np.abs(np.sum((px[-1]-px[0])*out[n//2,:,None,:],axis=-1)).mean(axis=-1)
    rate = displacement/(candidates[-1]-candidates[0])
    usable = length[n//2]>=18
    useful = usable & (rate>=.55) & (displacement>=4.)
    if usable.sum()<4 or useful.sum()<2:
        return None
    inxy = px-1.30*out[:,:,None,:]
    otxy = px+1.30*out[:,:,None,:]
    inside, ok1 = sample(rgb,mask,(inxy[...,0],inxy[...,1]))
    outside, ok2 = sample(rgb,mask,(otxy[...,0],otxy[...,1]))
    valid = ok1 & ok2
    if semantics is not None:
        ij = np.floor(inxy).astype('i4')
        for u,v in ((0,0),(1,0),(0,1),(1,1)):
            valid &= semantic_ok(semantics,ROOF,ij[...,0]+u,ij[...,1]+v)
    tint = inside-outside
    delta = np.linalg.norm(tint,axis=-1)
    color = np.median(tint,axis=-2)
    consistent = np.sum(tint*color[...,None,:],axis=-1)>=.53*delta*np.linalg.norm(color,axis=-1)[...,None]
    observed = valid&consistent&(delta>=18.)
    edge = np.median(np.where(observed,np.minimum(delta,72.),0.),axis=-1)
    match = (observed.sum(axis=-1)>=len(fractions)*.68)&(edge>=18.)&usable
    score = np.where(match,edge,0.)[:,usable].mean(axis=1)
    score *= .70+.30*match[:,useful].mean(axis=1)
    choices = np.where((match[:,usable].mean(axis=1)>=.74)&(match[:,useful].sum(axis=1)>=2),score,0.)
    index = int(np.argmax(choices))
    if index < 2 or index >= n-2 or choices[index]<18.:
        return None
    strongest = np.sort(rate[useful])[-2]
    distant = np.abs(candidates-candidates[index])>max(1.35,1.7/strongest)
    if not distant.any() or choices[index]<max(choices[distant].max()+7.,choices[distant].max()*1.24):
        return None
    basin = choices>=choices[index]*.84
    if np.ptp(candidates[basin])>2.25:
        return None
    base = float(np.average(candidates[basin],weights=choices[basin]))
    return base, corners[index].min(axis=0), corners[index].max(axis=0)


def infer_ground_anchor(req, levels, rgb, mask, project, sample, semantics=None):
    """Return a bounded local ground hypothesis, not a per-pixel elevation."""
    rows, span = req.get('rows'), req.get('span')
    if (type(span) not in (int,float) or not 25<=span<=500 or not isinstance(rows,list)
            or not MIN_SUPPORT<=len(rows)<=MAX_ROWS or len(levels)<3
            or not np.isfinite(levels).all() or not -500 <= levels[0] < levels[-1] <= 9000
            or levels[-1]-levels[0]>128):
        return None
    geometry = [q for row in rows if (q:=_geometry(row,span)) is not None]
    # Stable spatial order before sampling. Keep the foreground of this patch
    # instead of guessing a common datum across distant neighborhoods.
    geometry.sort(key=lambda q: (float(np.linalg.norm(q[2]-.5)), -q[3], tuple(q[2])))
    tested=[]; evidence=[]
    for ring,height,center,_ in geometry:
        if len(tested)>=MAX_TEST:
            break
        # Centroid separation prevents same shed/roof or tiny parts counting twice.
        if any(np.linalg.norm(center-prior)*span<14. for prior in tested):
            continue
        tested.append(center)
        fit = _fit(ring,height,levels,project,sample,rgb,mask,semantics)
        if fit is None:
            continue
        base,lo,hi=fit
        # A disjoint geographic footprint is not enough: a nearby roof can
        # project over another outline. Do not count a reused native RGB ROI.
        if any(np.all(np.minimum(hi,bhi)+4.>=np.maximum(lo,blo)) for _,_,blo,bhi,_ring in evidence):
            continue
        evidence.append((center,base,lo,hi,ring))
    if len(evidence)<MIN_SUPPORT:
        return None
    centers=np.asarray([q[0] for q in evidence])
    bases=np.asarray([q[1] for q in evidence])
    center=centers.mean(axis=0)
    spread=float(np.ptp(bases))
    center_radius=float(np.linalg.norm(centers-center,axis=1).max()*span)
    # Preserve entire verified reference roofs when possible. A radius
    # computed from their centers alone can reject every large roof again
    # during the visibility check, even though the anchor was valid.
    footprint_radius=max(float(np.linalg.norm(ring-center,axis=1).max()*span) for *_,ring in evidence)
    radius=min(MAX_LOCAL_RADIUS,max(center_radius+15.,footprint_radius+5.))
    spatial=np.linalg.svd((centers-center)*span,compute_uv=False)
    if spread>MAX_SPREAD or center_radius>MAX_LOCAL_RADIUS-9. or spatial[-1]<7.:
        return None
    return {'ground':round(float(np.median(bases)),2),'kind':'roof-consensus','support':len(evidence),
            'spreadM':round(spread,2),'center':list(map(float,center)),'radiusM':round(radius,2)}
