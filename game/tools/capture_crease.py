"""Supported local plane fitting and crease sharpening on verified stereo topology.
Never creates faces, vertices or RGB; never joins an unobserved boundary.
"""
from collections import defaultdict, deque
import math
import numpy as np

def sharpen_roof_creases(xyz, tris, ground, witness_count=2, face_objects=None, admit=None):
    v=np.asarray(xyz,dtype=float); t=np.asarray(tris,dtype=np.int32); g=np.asarray(ground,dtype=float)
    stats={'planes':0,'edges':0,'vertices':0,'maxMoveM':0.,'eaves':0}
    if (witness_count<2 or v.ndim!=2 or v.shape[1]!=3 or not 8<=len(v)<=1536 or t.ndim!=2 or
        t.shape[1]!=3 or not 8<=len(t)<=2048 or (t<0).any() or (t>=len(v)).any() or
        g.ndim!=2 or g.shape[1]!=3 or not 4<=len(g)<=12 or not np.isfinite(v).all() or not np.isfinite(g).all()):
        return v,stats
    objects=np.zeros(len(t),np.int64) if face_objects is None else np.asarray(face_objects)
    if objects.shape!=(len(t),):return v,stats
    points=v[t];center=points.mean(axis=1)
    cn=np.cross(points[:,1]-points[:,0],points[:,2]-points[:,0]); size=np.linalg.norm(cn,axis=1)
    norm=cn/np.maximum(size,1e-12)[:,None]
    norm=np.where(norm[:,2,None]<0,-norm,norm)
    near=np.linalg.norm(v[:,None,:2]-g[None,:,:2],axis=2)<=32.
    # Be strict on cliffs and elevated ground: if local surveyed elevations
    # disagree, do not interpret a sloped terrain return as a roof.
    mn=np.min(np.where(near,g[None,:,2],np.inf),axis=1)
    mx=np.max(np.where(near,g[None,:,2],-np.inf),axis=1)
    elevated=(near.sum(axis=1)>=2)&((mx-mn)<=1.65)&(v[:,2]-mx>=2.6)&(v[:,2]-mn<=42.)
    ok=elevated[t].all(1)&(size>=.12)&(norm[:,2]>.64)&(norm[:,2]<.99997)&(objects>=0)
    edges=defaultdict(list); at=defaultdict(set)
    for i,face in enumerate(t):
        for j in face:at[int(j)].add(i)
        for a,b in zip(face,np.roll(face,-1)):edges[tuple(sorted((int(a),int(b))))].append(i)
    adj=defaultdict(list)
    for f in edges.values():
        if len(f)==2:
            a,b=f
            if ok[a] and ok[b] and objects[a]==objects[b] and norm[a]@norm[b]>=.975:
                adj[a].append(b);adj[b].append(a)
    labels=np.full(len(t),-1,np.int32); planes=[];seen=set()
    for i in np.flatnonzero(ok):
        if int(i) in seen:continue
        group=[]; q=deque([int(i)]);seen.add(int(i)); n=norm[i]
        while q:
            a=q.popleft();group.append(a)
            for b in adj[a]:
                if b in seen or norm[b]@n<.978 or abs((center[b]-center[i])@n)>.26:continue
                seen.add(b);q.append(b)
        ids=np.unique(t[group])
        if len(group)<4 or len(ids)<6 or len(ids)>180 or size[group].sum()<3.2:continue
        members=set(group)
        # Exclude measured hinge vertices from the two plane fits so a noisy
        # hinge cannot pull both planes toward the very error being removed.
        flank=[j for j in ids if not any(k not in members and ok[k] and norm[k]@n<.985 for k in at[int(j)])]
        if len(flank)<6:continue
        p=v[flank]; o=p.mean(axis=0)
        _,s,vh=np.linalg.svd(p-o,full_matrices=False)
        if s[1]<.65:continue
        normal=vh[-1]*(-1 if vh[-1,2]<0 else 1)
        if np.quantile(abs((p-o)@normal),.9)>.12 or not .65<=normal[2]<=.99995:continue
        labels[group]=len(planes);planes.append((normal,float(o@normal),len(ids)))
    stats['planes']=len(planes)
    # An observed eave is a seam with measured roof and wall triangles.
    # Count uninterrupted segments only; do not infer a wall at a hole.
    eaves=[]; by_vertex=defaultdict(list)
    for (a,b),pair in edges.items():
        if len(pair)!=2 or not elevated[[a,b]].all():continue
        i,j=pair
        if not ok[i]:i,j=j,i
        if labels[i]<0 or norm[j,2]>=.28 or size[j]<.12 or objects[i]!=objects[j]:continue
        edge=v[b]-v[a]; ll=np.linalg.norm(edge)
        if not .38<=ll<=5 or abs(edge[2])>.4*ll or center[j,2]>=.5*(v[a,2]+v[b,2])-.12:continue
        eid=len(eaves);eaves.append((a,b,labels[i],edge/ll))
        by_vertex[a].append(eid);by_vertex[b].append(eid)
    stats['eaves']=sum(any(k!=i and eaves[k][2]==lab and abs(eaves[k][3]@axis)>.94
                           for h in (a,b) for k in by_vertex[h]) for i,(a,b,lab,axis) in enumerate(eaves))
    proposals=defaultdict(list); seam={}
    for (a,b),f in edges.items():
        if len(f)!=2:continue
        i,j=f; la,lb=int(labels[i]),int(labels[j])
        if la<0 or lb<0 or la==lb or objects[i]!=objects[j]:continue
        n,d,_=planes[la];m,e,_=planes[lb]
        cos=float(n@m)
        if not .42<cos<.9975:continue
        axis=np.cross(n,m); axis/=np.linalg.norm(axis)
        edge=v[b]-v[a]; length=float(np.linalg.norm(edge))
        if not .38<=length<=5. or abs(axis@edge)/length<.94:continue
        if any(any(int(labels[k]) not in (la,lb) for k in at[h]) for h in (a,b)):continue
        A=np.vstack([n,m]); target=np.array([d,e])
        shifts=[A.T@np.linalg.solve(A@A.T,target-A@v[h]) for h in (a,b)]
        if any(np.linalg.norm(s)>.13 for s in shifts):continue
        # The observed ridge must have a consecutive neighboring edge, not
        # simply two opportunistic corners where nearby plane hypotheses cross.
        seam[a,b]=(la,lb,shifts)
        for h,s in zip((a,b),shifts):proposals[h].append((tuple(sorted((la,lb))),s))
    safe={}
    for i,options in proposals.items():
        if len(options)<2 or len({p for p,_ in options})!=1:continue
        move=np.mean([p for _,p in options],axis=0)
        if not (.003<=np.linalg.norm(move)<=.13):continue
        if admit is not None and not admit(i,v[i]+move):continue
        safe[i]=move
    if not safe:return v,stats
    new=v.copy()
    for i,move in safe.items():new[i]+=move
    p=new[t]
    diff=np.cross(p[:,1]-p[:,0],p[:,2]-p[:,0]);ratio=np.linalg.norm(diff,axis=1)/np.maximum(size,1.e-12)
    bad=(ratio<.72)|(ratio>1.30)|(np.einsum('ij,ij->i',diff,cn)<0)
    reject={int(k) for k in t[bad].ravel()}
    for i in reject.intersection(safe):new[i]=v[i];del safe[i]
    # Revalidate after restoring individual corners; fail closed if coupling
    # caused a face to become invalid.
    p=new[t]; g1=np.cross(p[:,1]-p[:,0],p[:,2]-p[:,0]); ratio=np.linalg.norm(g1,axis=1)/np.maximum(size,1.e-12)
    mask=np.any(np.isin(t,list(safe)),axis=1)
    if np.any(mask&((ratio<.72)|(ratio>1.30)|(np.einsum('ij,ij->i',g1,cn)<0))):return v,stats
    stats.update(edges=sum(a in safe or b in safe for a,b in seam),vertices=len(safe),
                 maxMoveM=round(max([float(np.linalg.norm(s)) for s in safe.values()]+[0.]),5))
    return new,stats

def refine_verified_mesh(doc,data,values,triangles,pixels,patch_to_ecef):
    # Only verified stereo workers reach here, and only intratiled aerial
    # stereo with independent terrain checks is eligible. Exact texture
    # coordinates and colors are retained within a subpixel position bound.
    st=data.get('stats',{})
    review=doc.get('visualOnly') is True and st.get('gfVisualOnly') is True and st.get('acceptedPixels',0)>=360 and st.get('orientationHoldout',0)>=18 and st.get('orientationHoldoutPx',1)<=.4
    if doc.get('schema')!=2 or doc.get('framing')!='image-crop-v1' or st.get('angleTier')=='local-side' or not review and (st.get('terrainChecks',0)<5 or st.get('terrainMedianM',99)>1.25):
        return values,{'planes':0,'edges':0,'vertices':0,'maxMoveM':0.,'views':0}
    p=doc['patch']; originA=data.get('o'); originB=data.get('o2')
    if data.get('rightPose') is None or data.get('rightP') is None or originA is None or originB is None or not 2<=np.linalg.norm(originA-originB)<=5000:
        return values,{'planes':0,'edges':0,'vertices':0,'maxMoveM':0.,'views':0}
    span=40075016.68557849*math.cos(math.atan(math.sinh(math.pi*(1-2*(p['y']+.5)/2**p['z']))))/2**p['z']
    factor=np.array([span,span,1.]); xyz=values*factor; anchors=np.asarray(doc.get('groundAnchors',[]),float)
    if anchors.ndim!=2 or anchors.shape[1]!=3:return values,{'planes':0,'edges':0,'vertices':0,'maxMoveM':0.,'views':0}
    if review:
        placement=st.get('visualPlacement')
        if placement and placement.get('method')=='coherent-visual-placement-v1':
            # Use co-located visual coordinates for support classification
            # only. Do not shift vertices or camera/UV geometry.
            anchors=anchors.copy()
            anchors[:,2]-=float(placement['offsetM'])
    projector=data['P'][:,:3]; pose=data['r']@data['rr'].T
    def admissible(i,vec):
        uv=vec/factor
        if not ((uv[:2]>=.015)&(uv[:2]<=.985)).all():return False
        px,py=pixels[i]
        before=data['xyz'][py,px].astype(float)
        cam=(patch_to_ecef(*uv,p)-originA)@pose
        if cam[2]<=.25:return False
        q=projector@cam
        oldWorld=before@pose.T+originA
        world=(cam@pose.T)+originA
        pair=(np.array([oldWorld,world])-originB)@data['rightPose']@data['rightP'].T
        if np.any(pair[:,2]<=.25):return False
        right=pair[:,:2]/pair[:,2,None]
        return (np.linalg.norm(q[:2]/q[2]-[px,py])<=.60 and abs(cam[2]-before[2])<=.13 and
                np.linalg.norm(right[1]-right[0])<=.60)
    out,stats=sharpen_roof_creases(xyz,triangles,anchors*factor,admit=admissible)
    return out/factor if stats['vertices'] else values,{**stats,'views':2}
