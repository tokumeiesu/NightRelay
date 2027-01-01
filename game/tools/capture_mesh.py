"""Build a bounded open triangle surface directly from verified stereo rays.

There is no inferred ground height/gridding, semantic feature classification,
hole filling, mesh collision generation, or invented texture. Vertices carry
actual rectified reference-camera sRGB samples and keep their measured XYZ.
"""
import math
import numpy as np
from capture_photo import with_photo
from capture_crease import refine_verified_mesh

MAX_TRIANGLES=2048
MAX_VERTICES=1536
MAX_DETAIL_CELLS=128
MAX_HALF_DETAIL=48
MAX_DETAIL_TRIANGLES=512
SOURCE_COLOUR_BASIS='rectified-observed-vertices-v1'

# Interior, segment and near-corner probes. Importantly, a triangle is never
# accepted merely because its three independently measured corners exist.
_W=np.array([[1/3,1/3,1/3],[.6,.2,.2],[.2,.6,.2],[.2,.2,.6],
            [.49,.49,.02],[.49,.02,.49],[.02,.49,.49],
            [.78,.11,.11],[.11,.78,.11],[.11,.11,.78]],float)


def _nodes(doc,data,ecef_to_patch,positions):
    px,py=positions.T
    nodes=data['xyz'][py,px].astype('f8')
    usable=data['valid'][py,px]&np.isfinite(nodes).all(axis=1)&(nodes[:,2]>.2)
    good=np.flatnonzero(usable)
    values=np.full(nodes.shape,np.nan)
    if len(good):
        ecef=nodes[good]@data['rr']@data['r'].T+data['o']
        values[good]=ecef_to_patch(ecef,doc['patch'])
    halo=.035 if doc.get('schema')==2 else 0.
    usable&=(values[:,0]>=-halo)&(values[:,0]<=1.+halo)&(values[:,1]>=-halo)&(values[:,1]<=1.+halo)&(values[:,2]>=-500.)&(values[:,2]<=10000.)
    return nodes,values,usable


def _select(ids,values,limit,max_vertices,seed=(),anchors=None):
    if len(ids)==0 or limit<=0:return []
    center=np.mean(values[ids],axis=1)
    labels=np.clip((center[:,:2]*8).astype('i4'),0,7)
    labels=labels[:,0]+8*labels[:,1]
    if anchors is not None:
        # Balance measured terrain and roof/other elevated coordinates;
        # a plane with many points must not consume all the face budget.
        # Ground anchors only classify quota, never generate geometry.
        dist=np.sum(np.square(center[:,None,:2]-anchors[None,:,:2]),axis=2)
        idx=np.argmin(dist,axis=1)
        dz=center[:,2]-anchors[idx,2]
        sector=np.where((dist.min(axis=1)<.15)&(dz>=1.2)&(dz<42.),
                        np.clip(np.floor(dz/2.5).astype('i4')+1,1,8),0)
        labels=labels+64*sector
    bins=[ids[labels==k] for k in np.unique(labels)]
    chosen=[];used=set(seed)
    for nth in range(max(map(len,bins))):
        for cell in bins:
            if nth>=len(cell):continue
            tri=cell[nth];unique=set(map(int,tri))
            if len(used)+len(unique-used)<=max_vertices and len(chosen)<limit:
                used.update(unique);chosen.append(tri)
        if len(chosen)>=limit or len(used)>=max_vertices:break
    return chosen


def _detail_cells(valid,xi,yi,empty,max_cells):
    h,w=valid.shape
    nx=len(xi)-1
    y,x=np.divmod(np.flatnonzero(empty),nx)
    # Integral image gives observed support before any expensive fine fitting.
    strip=np.pad(valid.cumsum(0,dtype='i4').cumsum(1,dtype='i4'),((1,0),(1,0)))
    x1,x2=xi[x],xi[x+1]+1
    y1,y2=yi[y],yi[y+1]+1
    n=strip[y2,x2]-strip[y1,x2]-strip[y2,x1]+strip[y1,x1]
    keep=(n>=9)&(x2-x1>=5)&(y2-y1>=5)
    x,y,n=x[keep],y[keep],n[keep]
    # Split budget evenly across the image. Small islands have fewer observed
    # pixels than edge fragments, so do not simply prefer largest counts.
    bands=np.minimum(7,xi[x]*8//w)+8*np.minimum(7,yi[y]*8//h)
    order=np.argsort(n,kind='stable')
    bins=[order[bands[order]==i] for i in range(64)]
    chosen=[]
    for j in range(max(map(len,bins))):
        for b in bins:
            if j<len(b):chosen.append(int(b[j]))
            if len(chosen)==max_cells:break
        if len(chosen)==max_cells:break
    if not chosen:return np.empty((0,4),dtype='i4')
    return np.column_stack((xi[x[chosen]],yi[y[chosen]],xi[x[chosen]+1],yi[y[chosen]+1]))


def _missing_half(positions,xi,yi,half_code):
    # Fine triangles must be entirely on the uncovered side of the exact
    # coarse diagonal. Never layer a second reconstruction over valid faces.
    mean=positions.mean(axis=1)
    i=np.clip(np.searchsorted(xi,mean[:,0],side='right')-1,0,len(xi)-2)
    j=np.clip(np.searchsorted(yi,mean[:,1],side='right')-1,0,len(yi)-2)
    k=half_code[j*(len(xi)-1)+i]
    u=(positions[:,:,0]-xi[i,None])/(xi[i+1,None]-xi[i,None])
    v=(positions[:,:,1]-yi[j,None])/(yi[j+1,None]-yi[j,None])
    return (k<0)|((k==0)&np.all(u+v>=1.-1.e-9,axis=1))|((k==1)&np.all(u+v<=1.+1.e-9,axis=1))|        ((k==2)&np.all(v<=u+1.e-9,axis=1))|((k==3)&np.all(v>=u-1.e-9,axis=1))


def _wall_support(doc,data):
    """Map narrow, measured near-vertical fragments before the coarse lattice.
    A roof/wall depth jump is not a wall. Use opposing, almost parallel
    tangents plus five accepted stereo rays, not RGB contrast or a footprint.
    This mask allocates detail jobs only; dense 3D and reciprocal proofs
    still decide whether every resulting triangle is actually published.
    """
    xyz=data['xyz'];valid=data['valid']
    h,w=valid.shape
    patch=doc.get('patch',{});z=patch.get('z',17)
    n=2**z
    lat=math.atan(math.sinh(math.pi*(1.-2.*(patch['y']+.5)/n)))
    lon=2.*math.pi*(patch['x']+.5)/n-math.pi
    up=np.array([math.cos(lat)*math.cos(lon),math.cos(lat)*math.sin(lon),math.sin(lat)])@data['r']@data['rr'].T
    with np.errstate(invalid='ignore',divide='ignore',over='ignore'):
        c=xyz[1:-1,1:-1]
        a,b= c-xyz[1:-1,:-2],xyz[1:-1,2:]-c
        d,e= c-xyz[:-2,1:-1],xyz[2:,1:-1]-c
        def agrees(a,b):
            la=np.linalg.norm(a,axis=-1);lb=np.linalg.norm(b,axis=-1)
            return ((a*b).sum(-1)>.78*la*lb)&(np.minimum(la,lb)>1.e-4)&(np.maximum(la,lb)<2.4*np.minimum(la,lb))
        cross=np.cross(a+b,d+e)
        size=np.linalg.norm(cross,axis=-1)
        aligned=(abs(np.einsum('ijk,k->ij',cross,up))<=.40*size)&(size>1.e-6)&agrees(a,b)&agrees(d,e)
    measured=valid[1:-1,1:-1]&valid[1:-1,:-2]&valid[1:-1,2:]&valid[:-2,1:-1]&valid[2:,1:-1]
    keep=np.zeros((h,w),bool);keep[1:-1,1:-1]=measured&aligned
    return keep


def _wall_cells(mask,xi,yi,eligible,limit,detail=None):
    # A fine projected wall can be only a few pixels wide. Use that actual
    # footprint to propose fine triangles instead of measuring a wide cell
    # from unrelated roof/ground support. Keep the base quota independent.
    # Keep the base quota and sample proven high-structure pixels in a
    # separate portion first. Color contrast does not supply 3D: it only
    # proposes where to recover the existing independently measured pixels.
    priority=_detail_cells(detail,xi,yi,eligible,max(0,limit//3)) if detail is not None and detail.any() else []
    cells=_detail_cells(mask,xi,yi,eligible,limit)
    result=[]; seen=set()
    for x,y,r,b in list(cells)+list(priority):
        key=(x,y,r,b)
        if key in seen:continue
        hit_y,hit_x=np.nonzero(mask[y:b+1,x:r+1])
        if len(hit_x)<9:continue
        result.append([x,y,r,b]);seen.add(key)
        if len(result)>=limit+min(8,limit//3):break
    return result


def _facade_structure(data,wall_mask):
    if not wall_mask.any():return None
    # Directional color derivatives inside an already measured steep patch.
    # Detect narrow original-image outlines, not wall labels or resolutions
    # from a learnt model. No contrast outside validated visibility can win.
    im=data['image'].astype('i2')
    middle=im[1:-1,1:-1]
    dx=np.max(abs(im[1:-1,2:]-im[1:-1,:-2]),axis=-1)
    dy=np.max(abs(im[2:,1:-1]-im[:-2,1:-1]),axis=-1)
    xs=np.max(abs(middle-im[1:-1,:-2]),axis=-1)
    ys=np.max(abs(middle-im[:-2,1:-1]),axis=-1)
    inside=np.zeros(wall_mask.shape,bool)
    inside[1:-1,1:-1]=((dx>=42)&(xs>=10))|((dy>=42)&(ys>=10))
    # Expand the *priority* (not geometry, colour or verified coverage) by
    # one tap so thin trim/rail outlines affect the surrounding search.
    mark=inside|np.roll(inside,1,axis=0)|np.roll(inside,1,axis=1)|np.roll(inside,-1,axis=0)|np.roll(inside,-1,axis=1)
    mark[[0,-1]]=False;mark[:,[0,-1]]=False
    return mark&wall_mask


def _detail_mesh(doc,data,ecef_to_patch,xi,yi,coarse_support,coarse_half,limit):
    # Extra work is restricted to already observed islands, including the
    # other half of a coarse cell cut by an actual silhouette.
    cells=_detail_cells(data['valid'],xi,yi,coarse_support==0,min(MAX_DETAIL_CELLS,max(8,limit//5)))
    halves=_detail_cells(data['valid'],xi,yi,coarse_support==1,min(MAX_HALF_DETAIL,max(4,limit//12)))
    if len(halves):cells=np.concatenate((cells,halves))
    wall_mask=_wall_support(doc,data)
    # Denser pairs already spend the base mesh quota; extra detail must not displace it.
    structure=_facade_structure(data,wall_mask) if data["valid"].mean()<.37 else None
    side={tuple(row) for row in _wall_cells(wall_mask,xi,yi,coarse_support<2,48,structure)}
    jobs={tuple(row) for row in cells}|side
    parts=[]
    # One triangulation lattice per image cell, including when a cell
    # qualifies for both passes. Overlapping fine meshes would z-fight.
    for cell in sorted(jobs):
        x,y,r,b=cell
        hit=wall_mask if cell in side else data['valid']
        sy_hit,sx_hit=np.nonzero(hit[y:b+1,x:r+1])
        if len(sx_hit)<9:continue
        pad=1 if cell in side else 0
        x,r=max(x,x+int(sx_hit.min())-pad),min(r,x+int(sx_hit.max())+pad)
        y,b=max(y,y+int(sy_hit.min())-pad),min(b,y+int(sy_hit.max())+pad)
        if r-x<2 or b-y<2:continue
        bands=9 if cell in side else 6
        sx=np.rint(np.linspace(x,r,min(bands,1+(r-x)//2))).astype('i4')
        sy=np.rint(np.linspace(y,b,min(bands,1+(b-y)//2))).astype('i4')
        x0,y0=np.meshgrid(sx[:-1],sy[:-1]);x1,y1=np.meshgrid(sx[1:],sy[1:])
        parts.append(np.stack((np.stack((x0,y0),-1),np.stack((x1,y0),-1),
                               np.stack((x0,y1),-1),np.stack((x1,y1),-1)),axis=-2).reshape(-1,4,2))
    if not parts:return None
    positions,quads=np.unique(np.concatenate(parts).reshape(-1,2),axis=0,return_inverse=True)
    nodes,values,usable=_nodes(doc,data,ecef_to_patch,positions)
    ids,_,_,_=_faces(doc,data,positions,nodes,usable,*quads.reshape(-1,4).T,detail=True)
    in_gap=_missing_half(positions[ids],xi,yi,coarse_half)
    if side:
        # Extra candidates need a vertical fitted normal, plus dominant
        # vertical-ray support around each corner. No corners snap.
        # _faces emits accepted rows in input order; use actual coordinates
        # to avoid requiring the separate allocator's indices.
        u=values[ids].copy()
        span=40075016.68557849/(2**doc['patch']['z'])*math.cos(math.atan(math.sinh(math.pi*(1.-2.*(doc['patch']['y']+.5)/(2**doc['patch']['z'])))))
        u[:,:,:2]*=span
        n=np.cross(u[:,1]-u[:,0],u[:,2]-u[:,0])
        loc=positions[ids]
        vertical=(abs(n[:,2])<.44*np.linalg.norm(n,axis=-1))&(wall_mask[loc[:,:,1],loc[:,:,0]].sum(1)>=2)
        # Report recovered layer so narrow wall observations get a part
        # of the detail budget rather than fighting with thousands of
        # roof/ground subdivision candidates.
    else:vertical=np.zeros(len(ids),bool)
    ids,vertical=ids[in_gap],vertical[in_gap]
    if len(ids):
        signature=np.sort(ids,axis=1)
        _,ordered=np.unique(signature,axis=0,return_index=True)
        ordered=np.sort(ordered)
        ids,vertical=ids[ordered],vertical[ordered]
    if not len(ids):return None
    return positions,nodes,values,ids,vertical


def _faces(doc,data,positions,nodes,usable,a,b,c,d,*,detail=False,review=None):
    xyz=data['xyz'];valid=data['valid']
    options=np.stack((np.stack((np.stack((a,c,b),1),np.stack((b,c,d),1)),1),
                      np.stack((np.stack((a,c,d),1),np.stack((a,d,b),1)),1)),1)
    i=options.reshape(-1,3)
    corners=nodes[i]
    cvalid=usable[i].all(axis=1)
    shape=positions[i]
    # RGB joins geometry at selection time. Three distinct reciprocal
    # second-camera samples are necessary; folded/missing matches cannot
    # become a shaded face even when reference-plane geometry looks smooth.
    right=data['reciprocal'][shape[:,:,1],shape[:,:,0]]
    cvalid&=(right>=0).all(axis=1)&(right[:,0]!=right[:,1])&(right[:,0]!=right[:,2])&(right[:,1]!=right[:,2])
    probe=_W@shape
    ind=np.rint(probe).astype('i4')
    iy,ix=ind[:,:,1],ind[:,:,0]
    # Rounding probes onto a pixel changes barycentric coordinates. Recompute
    # the weights before checking the perspective plane equation.
    v0=shape[:,1]-shape[:,0]
    v1=shape[:,2]-shape[:,0]
    dxy=ind-shape[:,:1]
    det=v0[:,0]*v1[:,1]-v0[:,1]*v1[:,0]
    wt1=(dxy[:,:,0]*v1[:,None,1]-dxy[:,:,1]*v1[:,None,0])/det[:,None]
    wt2=(v0[:,None,0]*dxy[:,:,1]-v0[:,None,1]*dxy[:,:,0])/det[:,None]
    wt=np.stack((1-wt1-wt2,wt1,wt2),axis=-1)
    obs=xyz[iy,ix,2]
    with np.errstate(divide='ignore',invalid='ignore'):
        inv=np.sum(wt/corners[:,None,:,2],axis=-1)
        error=abs(obs-1./inv)
    shortest=np.linalg.norm(corners-np.roll(corners,1,axis=1),axis=-1)
    normal=np.cross(corners[:,1]-corners[:,0],corners[:,2]-corners[:,0])
    area=np.linalg.norm(normal,axis=-1)*.5
    facing=-np.sum(normal*corners.mean(axis=1),axis=-1)/(2.*np.maximum(area,1e-8)*np.maximum(np.linalg.norm(corners.mean(axis=1),axis=-1),1.e-8))
    # Locally useful samples only: no hard discontinuities across eaves /
    # silhouettes, no rays going nearly tangent to the accepted surface.
    tolerance=np.clip(.075+.007*corners[:,:,2].mean(axis=1),.09,.90 if doc.get('schema')==2 else .27)
    supported=valid[iy,ix]&np.isfinite(error)&(error<=tolerance[:,None])
    equiv=(cvalid&(supported.sum(axis=1)>=9)&supported[:,0]&(np.max(shortest,axis=1)<=(20. if doc.get("schema")==2 else 10.))&
           (np.min(shortest,axis=1)>=.018)&(area>=.00015)&(facing>=.14))
    weak=np.zeros_like(equiv)
    if review is not None and not detail:
        # Three reciprocal corners remain mandatory. A small steep patch is
        # accepted as a *hypothesis* if its visible interior mostly agrees;
        # never join a gap, infer an unseen reverse side, or change collision.
        metric=np.asarray(review[i],float).copy()
        metric[:,:,:2]*=float(doc['_reviewPatchSpan'])
        n=np.cross(metric[:,1]-metric[:,0],metric[:,2]-metric[:,0])
        nn=np.linalg.norm(n,axis=1)
        local=(nn>=.007)&(np.abs(n[:,2])<=nn*.55)&(np.max(shortest,axis=1)<=10.)
        contradicted=valid[iy,ix]&np.isfinite(error)&(error>np.maximum(1.3,tolerance[:,None]*1.6))
        weak=(~equiv)&cvalid&local&(supported.sum(axis=1)>=6)&supported[:,0]&(~contradicted.any(axis=1))&(facing>=.10)
        equiv|=weak
    if detail:
        # Fine fragments must be supported by all source pixels inside
        # each triangle. Never connect across a known invalid/occluded slit.
        equiv&=supported.all(axis=1)
        for j in np.flatnonzero(equiv):
            t=shape[j];lo=t.min(axis=0);hi=t.max(axis=0)
            yy,xx=np.mgrid[lo[1]:hi[1]+1,lo[0]:hi[0]+1]
            rx,ry=xx-t[0,0],yy-t[0,1]
            q1=(rx*v1[j,1]-ry*v1[j,0])/det[j]
            q2=(v0[j,0]*ry-v0[j,1]*rx)/det[j]
            q0=1.-q1-q2
            inside=(q0>=-1.e-7)&(q1>=-1.e-7)&(q2>=-1.e-7)
            sy,sx=yy[inside],xx[inside]
            z=np.sum(np.stack((q0[inside],q1[inside],q2[inside]),1)/corners[j,:,2],axis=1)
            delta=abs(xyz[sy,sx,2]-1./z)
            equiv[j]=bool(len(delta)>=6 and np.all(valid[sy,sx]&np.isfinite(delta)&(delta<=tolerance[j])))
    count=equiv.reshape(-1,2,2).sum(axis=-1)
    diag0=np.linalg.norm(nodes[b]-nodes[c],axis=-1)
    diag1=np.linalg.norm(nodes[a]-nodes[d],axis=-1)
    choice=np.where((count[:,1]>count[:,0])|((count[:,1]==count[:,0])&(diag1<diag0)),1,0)
    active=np.zeros(len(i),bool)
    active.reshape(-1,2,2)[np.arange(len(choice)),choice]=True
    accept=active&equiv
    occupancy=count.max(axis=1)
    half=np.where(occupancy==1,np.argmax(accept.reshape(-1,4),axis=1),-1)
    return i[accept],occupancy,half,weak[accept]


def stereo_mesh(doc,data,ecef_to_patch,limit=MAX_TRIANGLES,save_texture=None,save_witness=None,patch_to_ecef=None):
    xyz=data['xyz'];valid=data['valid'];image=data['image']
    reciprocal=np.asarray(data.get('reciprocal'))
    if (xyz.ndim!=3 or xyz.shape[-1]!=3 or valid.shape!=xyz.shape[:2] or
            image.shape!=xyz.shape or image.dtype!=np.uint8 or
            reciprocal.shape!=valid.shape or reciprocal.dtype.kind!='i'):
        raise ValueError('invalid dense stereo appearance arrays')
    h,w=valid.shape
    # Bound partner addresses and use that same mask for dense interior/atlas
    # proof. Every published point must be traceable to the accepted ray pair.
    valid=valid&(reciprocal>=0)&(reciprocal<w*h)
    data={**data,'valid':valid,'reciprocal':reciprocal}
    limit=max(2,min(MAX_TRIANGLES,int(limit)))
    cut=doc.get('framing')=='image-crop-v1'
    step=max(4,int(math.ceil(math.sqrt(2*h*w/limit))))
    if cut:step=max(10,int(math.ceil(max(h,w)/108)))
    # Anchor the image lattice globally for the reference frame. Reducing a
    # cap changes the lattice globally, not which spatial region won a FIFO.
    while not cut and ((math.ceil((h-1)/step)+1)*(math.ceil((w-1)/step)+1)>MAX_VERTICES or
           2*math.ceil((h-1)/step)*math.ceil((w-1)/step)>limit):
        step+=1
    yi=np.r_[np.arange(0,h-1,step),h-1].astype('i4')
    xi=np.r_[np.arange(0,w-1,step),w-1].astype('i4')
    yy,xx=np.meshgrid(yi,xi,indexing='ij')
    positions=np.column_stack((xx.ravel(),yy.ravel()))
    nodes,v,usable=_nodes(doc,data,ecef_to_patch,positions)
    rows,cols=yy.shape
    k=(np.arange(rows-1)[:,None]*cols+np.arange(cols-1)).ravel()
    review=doc.get('visualOnly') is True and cut
    latitude=math.atan(math.sinh(math.pi*(1-2*(doc['patch']['y']+.5)/131072)))
    if review:doc={**doc,'_reviewPatchSpan':40075016.68557849*math.cos(latitude)/131072}
    ids,coarse_support,coarse_half,weak=_faces(doc,data,positions,nodes,usable,k,k+1,k+cols,k+cols+1,review=v if review else None)
    detail=_detail_mesh(doc,data,ecef_to_patch,xi,yi,coarse_support,coarse_half,limit) if cut and np.any(coarse_support<2) else None
    n_detail=0; n_wall_detail=0
    controls=np.asarray(doc.get('groundAnchors',[]),dtype='f8')
    anchors=controls if (doc.get('temporalCandidate') is True and controls.ndim==2 and controls.shape[1]==3 and
                                4<=len(controls)<=12 and np.isfinite(controls).all()) else None
    weak_keys={tuple(t) for t in ids[weak]} if review else set()
    if review and len(ids):
        q=v[ids].copy();q[:,:,:2]*=doc['_reviewPatchSpan']
        n=np.cross(q[:,1]-q[:,0],q[:,2]-q[:,0]);norm=np.linalg.norm(n,axis=1)
        steep=np.isfinite(norm)&(norm>0)&(np.abs(n[:,2])<=norm*.59)
        priority=_select(ids[steep],v,max(4,limit//5),MAX_VERTICES//3)
        selected={tuple(t) for t in priority};ids=np.asarray([*priority,*(t for t in ids if tuple(t) not in selected)],dtype='i4')
    if detail is not None:
        coords,d_nodes,d_values,d_ids,d_wall=detail
        # Reuse exact shared boundary vertices. Separate surfaces never get
        # snapped together according to XYZ proximity or similar colour.
        width=valid.shape[1]
        key=lambda a:a[:,0]+width*a[:,1]
        key_to_coarse={int(q):j for j,q in enumerate(key(positions))}
        d_key=key(coords)
        unseen=np.array([int(q) not in key_to_coarse for q in d_key])
        table=dict(key_to_coarse)
        table.update((int(q),len(positions)+j) for j,q in enumerate(d_key[unseen]))
        d_ids=np.array([table[int(q)] for q in d_key])[d_ids]
        positions=np.vstack((positions,coords[unseen]))
        nodes=np.vstack((nodes,d_nodes[unseen]))
        v=np.vstack((v,d_values[unseen]))
        budget=min(MAX_DETAIL_TRIANGLES,max(2,limit//4)) if len(ids) else min(MAX_DETAIL_TRIANGLES,limit)
        max_detail_vertices=min(MAX_VERTICES,max(6,MAX_VERTICES//4)) if len(ids) else MAX_VERTICES
        wids=_select(d_ids[d_wall],v,budget//3,max(6,max_detail_vertices//3),anchors=anchors)
        n_wall_detail=len(wids)
        wused=np.unique(wids) if wids else ()
        detail_ids=wids+_select(d_ids[~d_wall],v,budget-len(wids),max_detail_vertices,wused,anchors=anchors)
        n_detail=len(detail_ids)
        detail_used=np.unique(detail_ids) if n_detail else ()
        if cut or n_detail:
            ids=np.asarray(_select(ids,v,limit-n_detail,MAX_VERTICES,detail_used,anchors)+detail_ids,dtype='i4')
    elif cut and len(ids):
        ids=np.asarray(_select(ids,v,limit,MAX_VERTICES,anchors=anchors),dtype='i4')
    px,py=positions.T
    if not len(ids):
        return None
    used,rekey=np.unique(ids,return_inverse=True)
    values=v[used]
    rgb=image[py[used],px[used]]
    triangles=rekey.reshape(-1,3).tolist()
    if patch_to_ecef is not None:
        try:
            values,crease=refine_verified_mesh(doc,data,values,triangles,positions[used],patch_to_ecef)
            data['stats']['roofCreaseEvidence']=crease
        except (ValueError,ArithmeticError,np.linalg.LinAlgError):
            pass # A sharpening failure must never suppress the admitted raw stereo mesh.
    vertices=[[*map(float,q),*map(int,clr)] for q,clr in zip(values,rgb)]
    mesh={'schema':1,'vertices':vertices,'triangles':triangles,
            'maxDepthEnvelopeM':data['stats']['maxDepthEnvelopeM'],
            'sourcePixels':int(len(used)),
            'observedRefinementFaces':n_detail,
            'observedWallRefinementFaces':n_wall_detail,
            'colorSource':'visible-reference-camera-srgb',
            'sourceColourBasis':SOURCE_COLOUR_BASIS,
            'sourceColourFaces':list(range(len(triangles)))}

    if review:mesh['reviewInferredFaces']=[j for j,t in enumerate(ids) if tuple(t) in weak_keys]
    mesh=with_photo(mesh,positions[used],nodes[used,2],image,xyz[:,:,2],valid,save_texture)
    if save_witness is not None:
        save_witness(mesh,positions[used])
    return mesh
