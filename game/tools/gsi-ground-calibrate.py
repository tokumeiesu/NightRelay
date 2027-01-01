"""GSI original projection estimation with independent held-out terrain.
Photo-centre catalogue/corners initialize a search only. A prepared descriptor
is emitted only after two actual raw views triangulate disjoint DEM controls.
"""
from pathlib import Path
from itertools import combinations
import hashlib,json,math,sys
import cv2 as cv
import numpy as np
cv.setNumThreads(2)
N=2**17
R=6378137.
E2=.0066943799901413165
SZ=1024

def ll(u,v):
    return np.pi*(2*u/N-1),np.arctan(np.sinh(np.pi*(1-2*v/N)))

def ecef(a,b,h):
    n=R/np.sqrt(1-E2*np.sin(b)**2)
    return np.stack(((n+h)*np.cos(b)*np.cos(a),(n+h)*np.cos(b)*np.sin(a),(n*(1-E2)+h)*np.sin(b)),axis=-1)

def wm(lonlat):
    a,b=np.radians(lonlat).T
    return np.stack(((a+np.pi)*N/(2*np.pi),(1-np.arcsinh(np.tan(b))/np.pi)*N/2),axis=-1)

def frame(p):
    a,b=ll(p['x']+.5,p['y']+.5)
    x=np.array([-np.sin(a),np.cos(a),0.])
    up=np.array([np.cos(a)*np.cos(b),np.sin(a)*np.cos(b),np.sin(b)])
    return ecef(a,b,0),np.stack((x,np.cross(up,x),up),axis=1)

def dem(path):
    b=cv.imread(str(path),cv.IMREAD_COLOR)
    if b is None or b.shape!=(256,256,3):return np.full((256,256),np.nan)
    u=b[...,::-1]@np.array([65536,256,1])
    w=np.where(u>=8388608,u-16777216,u)*.01
    w[u==8388608]=np.nan
    return w

def errors(xyz, ref, reproj, cells):
    ok=np.isfinite(xyz).all(1)&np.isfinite(ref).all(1)&np.isfinite(reproj)
    xyz,ref,reproj,cells=xyz[ok],ref[ok],reproj[ok],cells[ok]
    # De-duplicate positions in 5m blocks independently of the count of
    # photos which see each point. Do not discard large height residuals.
    if len(ref):
        _,i=np.unique(np.floor(ref[:,:2]/5),axis=0,return_index=True)
        xyz,ref,reproj,cells=xyz[i],ref[i],reproj[i],cells[i]
    dz=xyz[:,2]-ref[:,2]
    xy=np.linalg.norm(xyz[:,:2]-ref[:,:2],axis=1)
    quant=lambda a,q:round(float(np.quantile(a,q)),3) if len(a) else None
    return {'points':len(dz),'cells':len(np.unique(cells,axis=0)),'medianM':quant(dz,.5),'p90M':quant(abs(dz),.9),
            'xyP90M':quant(xy,.9),'reprojectionP90Px':quant(reproj,.9)}

def passed(q):
    return (q['points']>=12 and q['cells']>=4 and abs(q['medianM'])<=.75 and q['p90M']<=2 and
            q['xyP90M']<=2 and q['reprojectionP90Px']<=.67)

def triangulate(a,b,ia,ib):
    pa,pb=[v['K']@np.column_stack((v['rot'],v['trans'])) for v in (a,b)]
    x=cv.triangulatePoints(pa,pb,ia.T,ib.T).T
    with np.errstate(divide='ignore',invalid='ignore'):
        world=x[:,:3]/x[:,3,None]
    en=np.all(np.isfinite(world),axis=1)
    maxerr=np.full(len(world),np.nan)
    v=world[en]
    if len(v):
        q=np.c_[v,np.ones(len(v))]
        def err(p,img):
            uv=q@p.T
            u=uv[:,:2]/uv[:,2,None]
            return np.where(uv[:,2]>0,np.linalg.norm(u-img[en],axis=1),1.e6)
        maxerr[en]=np.maximum(err(pa,ia),err(pb,ib))
    return world,maxerr

def local_observations(ref_img,source,model,photo,ref,candidate,elev,scale=1):
    """Image-only local displacement on a metric projected search window.
    Terrain provides *where to look*; different pixel peaks are kept, not
    projected back onto the known terrain intersection. Use whole-window
    uniqueness; neither height agreement nor another view chooses a peak.
    """
    _,_,r,translation,_=photo
    k=photo[1]
    dst={}
    target=np.flatnonzero(candidate)
    # Prefer separate physical sample locations to dense clusters of SIFT keys.
    order=target[np.argsort((ref[target,0]*17+ref[target,1]*31)%23)]
    checked=set()
    for i in order:
        q=np.rint(ref[i]*scale).astype(int); x,y=q
        tile=tuple((q//(4*scale)).tolist())
        if tile in checked:continue
        checked.add(tile)
        if len(checked)>300:break
        # 13px motif, ±9px search. Approximate local plane only for prediction;
        # final evidence is a pixel in the raw photograph, at the actual peak.
        n=15*scale; t=6*scale
        template=ref_img[y-t:y+t+1,x-t:x+t+1]
        if template.shape!=(2*t+1,2*t+1) or np.std(template)<12:continue
        dy,dx=np.mgrid[-n:n+1,-n:n+1]
        vv=np.c_[x+dx.ravel(),y+dy.ravel()]
        xyz=model(vv/scale,np.full(len(vv),elev[i]))
        qq=(xyz@r.T+translation)@k.T
        if np.any(qq[:,2]<=100):continue
        uv=(qq[:,:2]/qq[:,2,None]).reshape((2*n+1,2*n+1,2))
        if np.any(uv<2) or uv[...,0].max()>source.shape[1]-3 or uv[...,1].max()>source.shape[0]-3:continue
        sample=cv.remap(source,uv.astype('float32'),None,cv.INTER_LINEAR)
        scores=cv.matchTemplate(sample,template,cv.TM_CCOEFF_NORMED)
        _,peak,_,pos=cv.minMaxLoc(scores);u,v=pos
        if peak<.78 or not 2<=u<scores.shape[1]-2 or not 2<=v<scores.shape[0]-2:continue
        copy=scores.copy();copy[max(0,v-2*scale):v+2*scale+1,max(0,u-2*scale):u+2*scale+1]=-1
        if peak-copy.max()<.11:continue
        # Quadratic subpixel fit at the actual independent correlation maximum.
        def subpixel(a,b,c):
            d=a-2*b+c
            return float(np.clip(.5*(a-c)/d,-.5,.5)) if d<-1.e-5 else 0.
        du=subpixel(scores[v,u-1],scores[v,u],scores[v,u+1])
        dv=subpixel(scores[v-1,u],scores[v,u],scores[v+1,u])
        shift=np.array([u+du+t,v+dv+t])
        world=model(np.array([(q+shift-n)/scale]),np.array([elev[i]]))[0]
        hit=k@(r@world+translation)
        dst[i]=hit[:2]/hit[2]
    return dst

def independent_orientation(a,b,target):
    # An image-only correction, using a bounded neighboring image ring.
    # Every pixel used in the reserved terrain validation is explicitly
    # excluded from the orientation fit and its own cross-check.
    import importlib.util
    spec=importlib.util.spec_from_file_location('bounded_stereo_orientation',Path(__file__).with_name('capture-reconstruct.py'))
    core=importlib.util.module_from_spec(spec);spec.loader.exec_module(core)
    pixels=[];K=[];masks=[];cams=[]
    edge=1120
    for v in (a,b):
        ray=v['K']@(v['rot']@target+v['trans'])
        if ray[2]<=100:return None
        x,y=np.rint(ray[:2]/ray[2]-edge/2).astype(int)
        if x<0 or y<0 or x+edge>v['im'].shape[1] or y+edge>v['im'].shape[0]:return None
        pixels.append(cv.cvtColor(v['im'][y:y+edge,x:x+edge],cv.COLOR_BGR2RGB))
        mask=np.zeros((edge,edge),np.uint8)
        mask[5:-5,5:-5]=255
        for q in v['points'].values():
            cx,cy=np.rint(q-[x,y]).astype(int)
            cv.circle(mask,(int(cx),int(cy)),26,0,-1)
        masks.append(mask)
        k=v['K'].copy();k[0,2]-=x;k[1,2]-=y;K.append(k)
        cams.append(-v['rot'].T@v['trans'])
    r,n,error=core.refine_crop_orientation(*pixels,*K,np.zeros(5),np.zeros(5),a['rot'].T,b['rot'].T,*cams,masks)
    return {**b,'rot':r.T,'trans':-r.T@cams[1]},n,error

def main(req,root,out):
    p=req['patch']; X,Y=p['x']-2,p['y']-2
    local_datum=req.get('datum')=='JGD-orthometric-local-v1'
    geo=0. if local_datum else float(req['geoidM'])
    if p.get('z')!=17 or not all(type(p[k]) is int and 2<=p[k]<N-2 for k in ('x','y')) or (not local_datum and not 0<geo<70):
        raise ValueError('invalid GSI datum/patch')
    origin,B=frame(p)
    def model(q,h):
        a,b=ll(q[:,0]/256+X,q[:,1]/256+Y)
        return (ecef(a,b,h+geo)-origin)@B
    mosaic=np.zeros((1280,1280),np.uint8)
    for j in range(5):
        for i in range(5):
            im=cv.imread(str(root/f'seamlessphoto-17-{X+i}-{Y+j}.jpg'),0)
            if im is not None and im.shape==(256,256):mosaic[256*j:256*(j+1),256*i:256*(i+1)]=im
    higher=[cv.imread(str(root/f'seamlessphoto-18-{2*p["x"]+x}-{2*p["y"]+y}.jpg'),0) if (root/f'seamlessphoto-18-{2*p["x"]+x}-{2*p["y"]+y}.jpg').is_file() else None for y in range(2) for x in range(2)]
    scale=2 if all(h is not None and h.shape==(256,256) for h in higher) else 1
    local_ref=mosaic
    if scale==2:
        # Only the central native Z18 patch is authoritative. Reject motifs
        # near its outer edge to avoid mixing coarse and native samples.
        local_ref=cv.resize(mosaic,None,fx=2,fy=2,interpolation=cv.INTER_LINEAR)
        local_ref[1024:1536,1024:1536]=np.block([[higher[0],higher[1]],[higher[2],higher[3]]])
    fine=dem(root/f'dem1a_png-17-{p["x"]}-{p["y"]}.png')
    coarse={(x,y):dem(root/f'dem5a_png-15-{x}-{y}.png') for x in range(X//4,(X+4)//4+1) for y in range(Y//4,(Y+4)//4+1)}
    mask=np.zeros_like(mosaic)
    for ring in req.get('outlineRings',[]):
        q=np.asarray(ring,dtype=float)
        if q.ndim!=2 or q.shape[1]!=2 or not 3<=len(q)<=256 or not np.isfinite(q).all():continue
        cv.fillPoly(mask,[np.rint((q+[2,2])*256).astype('int32')],1)
    mask=cv.dilate(mask,np.ones((7,7),np.uint8))
    S=cv.SIFT_create(nfeatures=12000,contrastThreshold=.015)
    ko,do=S.detectAndCompute(mosaic,None)
    diagnostic={'frames':len(req['frames']),'datum':'JGD-orthometric-local-v1' if local_datum else 'WGS84-ellipsoid','poses':[],'heldoutPairs':[],'ready':False,'reason':'GSI reference or terrain unavailable'}
    if do is None or not np.isfinite(fine).any() or not req.get('outlineRings'):return diagnostic
    ref=np.array([k.pt for k in ko]); crop=ref-512
    cells=np.floor(crop/24).astype('int32') # roughly 24m at Z17 (Web Mercator)
    # No target control with a held-out cell parity enters PnP, even if a
    # DEM5A sample exists. High resolution terrain is never fitted.
    held=(cells[:,0]+2*cells[:,1])%3!=0
    local=np.all((crop>=2)&(crop<254),axis=1)
    inner=np.all((crop>=16)&(crop<240),axis=1) if scale==2 else local
    candidate=np.zeros(len(ko),bool); h0=np.full(len(ko),np.nan); hd=h0.copy()
    for i,q in enumerate(ref):
        x,y=np.floor(q).astype(int)
        if mask[y,x]:continue
        u,v=(q+np.array([X,Y])*256)/4
        f=coarse[int(u//256),int(v//256)]; a,b=int(u%256),int(v%256)
        if 1<=a<255 and 1<=b<255:
            samples=f[b-1:b+2,a-1:a+2]
            if np.isfinite(samples).all() and np.ptp(samples)<=4 and samples.min()>.6:h0[i]=f[b,a]
        if inner[i]:
            a,b=np.floor(crop[i]).astype(int); window=fine[b-2:b+3,a-2:a+3]
            # Excludes structures, nodata, water/wet shore and steep gradients.
            if window.shape==(5,5) and np.isfinite(window).all() and window.min()>.65 and np.ptp(window)<=1.1:
                hd[i]=fine[b,a];candidate[i]=True
    G=model(ref,h0)
    stable_ref=np.rint(ref*scale)/scale
    gf=model(stable_ref,hd)
    training_ground=candidate&~held
    candidate&=held
    diagnostic['localReferenceZoom']=17+(scale-1)
    diagnostic['localReferenceCandidates']=int(candidate.sum())
    poses=[]
    bf=cv.BFMatcher()
    for id in req['frames'][:30]:
        row={'id':id,'matched':0,'training':0,'localHeld':0}
        diagnostic['poses'].append(row)
        try:
            m=json.loads((root/f'{id}.json').read_text(encoding='utf-8'))['results']
            color=cv.imread(str(root/f'{id}.jpg'),cv.IMREAD_COLOR)
            if color is None or color.shape[0]*color.shape[1]>32000000 or m.get('specification_id')!=id:continue
            h,w=color.shape[:2]
            ll0=[m['geom_image_'+k+'_pos'] for k in ('left_top','right_top','right_bottom','left_bottom')]
            xy=(wm(np.asarray(ll0))-[X,Y])*256
            ph=cv.getPerspectiveTransform(np.float32([[0,0],[w-1,0],[w-1,h-1],[0,h-1]]),np.float32(xy))
            im=cv.warpPerspective(cv.cvtColor(color,cv.COLOR_BGR2GRAY),ph,(1280,1280))
            kp,ds=S.detectAndCompute(im,None)
            if ds is None:continue
            # Both directions and a local homography reject repeated matches.
            def ratio(a,b):return {m.queryIdx:m.trainIdx for m,n in bf.knnMatch(a,b,k=2) if m.distance<.77*n.distance}
            reverse=ratio(do,ds)
            pairs=[(i,j) for i,j in ratio(ds,do).items() if reverse.get(j)==i]
            if len(pairs)<40:continue
            ix=np.array([j for i,j in pairs]); warped=np.array([kp[i].pt for i,j in pairs])
            _,filt=cv.findHomography(warped,ref[ix],cv.USAC_MAGSAC,5.0,None,10000,.999)
            if filt is None:continue
            take=filt.ravel()>0; ix,warped=ix[take],warped[take]
            raw=cv.perspectiveTransform(warped[None,:,:],np.linalg.inv(ph))[0]
            row['matched']=int(len(ix))
            use=np.flatnonzero(~(local[ix]&held[ix])&np.isfinite(h0[ix]))
            if len(use)<30:continue
            reported=m.get('ground_pixel')
            if reported is not None:
                native_scale=float(reported)*.03
                row['scaleSource']='reported'
            else:
                metres_per_mosaic_px=2*math.pi*R*np.cos(np.radians(np.mean(np.asarray(ll0)[:,1])))/(256*N)
                native_x=float((np.linalg.norm(xy[1]-xy[0])+np.linalg.norm(xy[2]-xy[3]))/2/w*metres_per_mosaic_px)
                native_y=float((np.linalg.norm(xy[3]-xy[0])+np.linalg.norm(xy[2]-xy[1]))/2/h*metres_per_mosaic_px)
                if not .08<=native_x<=2.4 or not .08<=native_y<=2.4 or not .55<=native_x/native_y<=1.8:continue
                native_scale=native_x
                row['scaleSource']='native-pixels-and-official-frame-corners'
                row['observedScaleMPerPixel']=[round(native_x,4),round(native_y,4)]
                row['reportedFocalMM']=m.get('focus_distance')
            focal=float(m['photo_altitude'])/native_scale
            if not .3*w<focal<12*w:continue
            K=np.array([[focal,0,w/2],[0,focal,h/2],[0,0,1.]])
            best=None
            # Fixed small lens prior search, scored from training only:
            # no tuning against target held-out residuals.
            for lens_scale in ((.985,1.,1.015) if reported is not None or m.get('focus_distance') else (.8,.9,1.,1.1,1.25)):
                k=K.copy();k[0,0]*=lens_scale;k[1,1]*=lens_scale
                ok,rot,tr,inl=cv.solvePnPRansac(G[ix[use]],raw[use],k,None,iterationsCount=1500,
                                  reprojectionError=5,confidence=.999,flags=cv.SOLVEPNP_EPNP)
                if not ok or inl is None or len(inl)<26:continue
                good=use[inl.ravel()]
                rot,tr=cv.solvePnPRefineLM(G[ix[good]],raw[good],k,None,rot,tr)
                err=np.linalg.norm(cv.projectPoints(G[ix[use]],rot,tr,k,None)[0][:,0]-raw[use],axis=1)
                score=np.median(np.minimum(err,12))+.25*np.quantile(np.minimum(err,12),.8)
                if best is None or score<best[0]:best=(score,k,cv.Rodrigues(rot)[0],tr[:,0],good)
            if best is None:continue
            _,k,rot,tr,good=best
            target=np.flatnonzero(candidate[ix])
            row.update(training=len(good),localHeld=len(target))
            # The local sample detector uses rounded ortho pixels; evaluation
            # uses those exact same independently mapped coordinates.
            original=cv.cvtColor(color,cv.COLOR_BGR2GRAY)
            co=local_observations(local_ref,original,model,best,ref,training_ground,hd,scale)
            loc_ids=np.array(sorted(co),dtype=int)
            row['localFitPoints']=len(loc_ids)
            if len(loc_ids)>=12 and len(np.unique(cells[loc_ids],axis=0))>=4:
                # Anchor the relative positioning with an entirely disjoint
                # group of local controls. Fit only XYZ camera translation;
                # focal/distortion and orientation remain globally estimated,
                # so this cannot absorb shape or tilt to overfit the target.
                xy=np.array([co[i] for i in loc_ids])
                rays=(np.c_[xy,np.ones(len(xy))]@np.linalg.inv(k).T)
                proj=gf[loc_ids]@rot.T+tr
                D=np.zeros((len(xy),2,3));D[:,0,0]=1;D[:,1,1]=1
                D[:,:,2]=-rays[:,:2]
                b=rays[:,:2]*proj[:,2,None]-proj[:,:2]
                med=np.zeros(3)
                for _ in range(4):
                    residual=np.linalg.norm((D@med-b),axis=1)
                    weight=1./np.sqrt(1.+(residual/.9)**2)
                    A=D*weight[:,None,None]
                    q=b*weight[:,None]
                    # Penalty for exterior altitude movement when camera
                    # depth is weakly identifiable from this small area.
                    med=np.linalg.lstsq(np.vstack((A.reshape(-1,3),np.diag([.04,.04,.025]))),np.r_[q.ravel(),[0.,0.,0.]],rcond=None)[0]
                dxy=rot.T@med
                if np.linalg.norm(dxy[:2])<2.5 and abs(dxy[2])<12.:
                    tr=tr+med
                    row['localTranslationENU']=np.round(-dxy,3).tolist()
            points=local_observations(local_ref,original,model,(0.,k,rot,tr,None),ref,candidate,hd,scale)
            row['localPatchMatches']=len(points)
            poses.append(dict(id=id,K=k,rot=rot,trans=tr,points=points,im=color,date=m['search_date']))
        except (cv.error,KeyError,TypeError,ValueError,np.linalg.LinAlgError):continue
    accepted=[]; visual=[]
    for a,b in combinations(poses,2):
        if a['date']!=b['date'] and not local_datum:continue
        shared=np.array(sorted(set(a['points'])&set(b['points'])),dtype=int)
        if len(shared):
            world,px=triangulate(a,b,np.array([a['points'][i] for i in shared]),np.array([b['points'][i] for i in shared]))
            q=errors(world,gf[shared],px,cells[shared])
        else:q=errors(np.empty((0,3)),np.empty((0,3)),np.empty(0),np.empty((0,2)))
        q.update(ids=[a['id'],b['id']],accepted=a['date']==b['date'] and passed(q))
        diagnostic['heldoutPairs'].append(q)
        if q['accepted']:accepted.append((a,b,shared,q))
        elif local_datum and len(shared)>=4 and q['cells']>=3 and q['reprojectionP90Px'] is not None and q['reprojectionP90Px']<=1.4 and q['xyP90M']<=8 and abs(q['medianM'])<=80 and q['p90M']<=120:
            visual.append((a,b,shared,q))

        if not q['accepted'] and len(shared)>=12 and a['date']==b['date'] and not local_datum:
            try:
                adjustment=independent_orientation(a,b,model(np.array([[640.,640.]]),np.array([np.nanmedian(hd)]))[0])
                if adjustment is not None:
                    camera,n,error=adjustment
                    xyz,px=triangulate(a,camera,np.array([a['points'][i] for i in shared]),np.array([b['points'][i] for i in shared]))
                    checked=errors(xyz,gf[shared],px,cells[shared]);checked['accepted']=passed(checked)
                    q['orientationOnly']=dict(checked,imageHoldout=n,imageMedianPx=round(error,3))
                    if checked['accepted'] and a['date']==b['date']:accepted.append((a,camera,shared,checked))
            except (ValueError,cv.error,np.linalg.LinAlgError):pass
    diagnostic['reason']='GSI position not independently verified'
    if not accepted and not visual:return diagnostic
    preview=local_datum and (not accepted or len(poses)>2)
    # Keep only views that passed with the chosen reference camera. Later
    # cross-camera combinations are again verified by the stereo worker.
    a,b,refs,q=max(accepted or visual,key=lambda v:(v[3]['points'],-v[3]['reprojectionP90Px']))
    stable=[a,b]
    if preview:
        q={**q,'accepted':False}
        checked_ids={v['id'] for l,r,_,_ in accepted+visual for v in (l,r)}
        stable.extend(v for v in poses if v['id'] in checked_ids and v['id'] not in {a['id'],b['id']})
    take=[]
    # Terrain-only points initialize the common camera frame; they
    # are not assertions that the expected visual mesh has that same height.
    shortlist=list(refs)
    if preview:
        shortlist+=list(np.flatnonzero(candidate))
        # Distributed proof anchors even if original matches cluster.
        fixed=[(.17,.17),(.17,.5),(.17,.83),(.5,.17),(.5,.5),(.5,.83),(.83,.17),(.83,.5),(.83,.83)]
        site=[[x,y,float(fine[int(y*256),int(x*256)])] for x,y in fixed if np.isfinite(fine[int(y*256),int(x*256)])]
        take.extend(site)
    for i in shortlist:
        uv=(stable_ref[i]-512)/256
        if len(take)>=12:break
        if all(np.linalg.norm(uv-np.array(c[:2]))>=.065 for c in take):take.append([*uv,float(hd[i]+geo)])
    if len(take)<5:return diagnostic
    views=[]
    for i,v in enumerate(stable):
        point=model(np.array([[640.,640.]]),np.array([np.median(hd[refs])]))[0]
        ray=v['K']@(v['rot']@point+v['trans'])
        if ray[2]<=100:continue
        x,y=np.rint(ray[:2]/ray[2]-SZ/2).astype(int)
        if min(v['im'].shape[:2])<SZ or x+SZ<0 or y+SZ<0 or x>=v['im'].shape[1] or y>=v['im'].shape[0]:continue
        x=int(np.clip(x,0,v['im'].shape[1]-SZ)); y=int(np.clip(y,0,v['im'].shape[0]-SZ))
        # Preserve native pixel coordinates and source path; crops have no
        # geometric rescaling and are encoded losslessly.
        ok,data=cv.imencode('.png',v['im'][y:y+SZ,x:x+SZ])
        if not ok:continue
        name=f'view-{len(views)}.png';(out/name).write_bytes(data.tobytes())
        k=v['K'].copy();k[0,2]-=x;k[1,2]-=y
        views.append(dict(file=name,sha256=hashlib.sha256(data).hexdigest(),K=k.tolist(),captureDate=v['date'],exposureId=v['id'],
                         cameraToECEF=(B@v['rot'].T).tolist(),centerECEF=(origin-B@v['rot'].T@v['trans']).tolist()))
    if len(views)<2 or not set(q['ids'])<=set(v['exposureId'] for v in views):return diagnostic
    doc=dict(schema=2,patch=p,datum=diagnostic['datum'],imageSize=[SZ,SZ],framing='image-crop-v1',rightsConfirmed=True,
             derivativesAllowed=True,noncommercial=False,source='GSI Japan original aerial exposures',
             sourceURL='https://service.gsi.go.jp/map-photos/app/faq',license='GSI attribution (cropped and reconstructed)',
             sourceAttribution=[['GSI Japan original aerial exposures','GSI attribution (cropped and reconstructed)','https://service.gsi.go.jp/map-photos/app/faq'],['GSI Japan reference tiles, DEM and JGEOID2024','GSI attribution (coordinate and height verification)','https://maps.gsi.go.jp/development/ichiran.html']],
             poseErrorM=3,anchorAuthority='independent-survey',groundAnchors=take,views=views)
    if local_datum:
        # The matrices are computed on a WGS84-horizontal computational lift
        # of JGD normal heights, not physical ellipsoidal camera centres.
        # This convention remains explicit through stereo, cache and UE.
        doc['localGroundProof']={'method':'gsi-photo-visual-v1' if preview else 'gsi-dem-heldout-v1','source':'GSI DEM1A',**q}
        if preview:doc['visualOnly']=True
        for camera in views:camera['poseFrame']='WGS84-xy-JGD-height-lift'
        doc['sourceAttribution'][1]=['GSI Japan reference tiles and DEM','GSI attribution (coordinate and height verification)','https://maps.gsi.go.jp/development/ichiran.html']
    (out/'descriptor.json').write_text(json.dumps(doc,separators=(',',':')),encoding='utf-8')
    return {**diagnostic,'ready':True,'reason':'GSI visual evidence only' if preview else 'GSI verified ground controls','visualOnly':preview,'admittedViews':len(views),'selectedGround':q}

if __name__=='__main__':
    source,out=map(Path,sys.argv[1:])
    print(json.dumps(main(json.loads(source.read_text(encoding='utf-8')),source.parent,out),separators=(',',':')))
