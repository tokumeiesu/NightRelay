"""Patch-local roof and color evidence. Never mix absolute heights with the game DEM."""
import json,math,sys,warnings
from pathlib import Path
import numpy as np
import rasterio
from rasterio.warp import transform
from shapely import Polygon,contains_xy
sys.path.insert(0,str(Path(__file__).resolve().parent))
from scene_features import canopy,worldcover,wall_atlas,roof_objects,no_plant,WC_CREDIT
from rpc_roof_detail import raised_parts
from aerial_roofs import roof_hypotheses,optical_roof_shape
from ortho_roof_registration import context as ortho_context, align as ortho_align
warnings.filterwarnings('ignore',category=rasterio.errors.NotGeoreferencedWarning)

def load_cloud(folder,tx,ty):
    def lon(x):return x*360/131072-180
    def lat(y):return math.degrees(math.atan(math.sinh(math.pi*(1-2*y/131072))))
    w,s,e,n=lon(tx),lat(ty+1),lon(tx+1),lat(ty)
    result=np.full((512,512,6),np.nan,'f4')
    credits=set()
    for meta in folder.glob('*.json'):
        try:
            a=json.loads(meta.read_text('utf8'))
            l,b,r,t=a['bounds']
            if l>e or r<w or t<s or b>n or not a['credit']:continue
            grid=np.load(meta.with_suffix('.npy'),allow_pickle=False,mmap_mode='r')
            if grid.ndim!=3 or grid.shape[2]!=6:continue
            # Small XYZ patch, interpolate the transformed corners and centre lines.
            uu,vv=np.meshgrid(np.linspace(w,e,9),np.linspace(n,s,9))
            xx,yy=transform(4326,a['epsg'],uu.ravel(),vv.ravel())
            def index(values,origin):
                g=(np.array(values).reshape(9,9)-origin)*2
                q=(np.arange(512)+.5)/64
                i=q.astype(int);f=q-i
                g=g[:,i]*(1-f)+g[:,i+1]*f
                return np.floor(g[i]*(1-f[:,None])+g[i+1]*f[:,None]).astype(int)
            x=index(xx,a['west']);y=index(yy,a['south'])
            m=(x>=0)&(x<grid.shape[1])&(y>=0)&(y<grid.shape[0])
            result[m]=grid[y[m],x[m]]
            credits.add(a['credit'])
        except (ValueError,KeyError,OSError,TypeError):continue
    return result,sorted(credits)

def color(rgb):
    return '#%02x%02x%02x'%tuple(np.clip(np.round(rgb),0,255).astype(int))

def fit(row,img,cloud,span,stereo=None,detail=False,optical_lum=None,roof_registration=None,allow_optical_shape=True):
    ring=np.array(row['ring'])*span
    p=Polygon(ring)
    result={}
    if not p.is_valid or p.area<9:return result
    # Sample at pixel centres inside the building, away from eave/parallax errors.
    low=np.maximum(0,np.floor(ring.min(0)*512/span).astype(int)-2)
    high=np.minimum(512,np.ceil(ring.max(0)*512/span).astype(int)+2)
    if np.any(high<=low) or np.prod(high-low)>50000:return result
    y,x=np.mgrid[low[1]:high[1],low[0]:high[0]]
    xy=np.stack([x+.5,y+.5],axis=-1)*span/512
    inside=contains_xy(p.buffer(-.52),xy[:,:,0],xy[:,:,1])
    if inside.sum()<24:return result
    q=xy[inside];z=cloud[y[inside],x[inside],0]
    available=np.isfinite(z)
    rgb=img[y[inside],x[inside]] if img is not None else None
    image_poly=p
    if rgb is not None and roof_registration:
        # Preserve the true source outline and LAS samples. Apply the offset
        # only to roof colour/evidence looked up in the orthophoto.
        shift=roof_registration['orthoRoofOffset']
        delta=np.asarray(shift)*span
        image_poly=Polygon(ring+delta)
        sx=np.floor(x[inside]+.5+shift[0]*512).astype('i4')
        sy=np.floor(y[inside]+.5+shift[1]*512).astype('i4')
        good=(sx>=0)&(sx<512)&(sy>=0)&(sy<512)
        if good.all():
            rgb=img[sy,sx]
            result.update(roof_registration)
        else:
            image_poly=p
    if rgb is not None:
        tone=np.median(rgb,axis=0)
        if 25<tone.mean()<243:result['tone']=color(tone)
    edges=np.roll(ring,-1,axis=0)-ring
    axis=edges[np.argmax(np.linalg.norm(edges,axis=1))]
    axis=axis/np.linalg.norm(axis)
    best=None
    laser=available.mean()>.65 and available.sum()>=40
    if not laser and stereo is not None:
        sample=stereo[y[inside],x[inside]]
        # Never blend ellipsoidal and local LAS elevations or count resampling as new evidence.
        cells=(y[inside]//4)*128+x[inside]//4
        if np.isfinite(sample).mean()>.75 and np.unique(cells[np.isfinite(sample)]).size>=16:
            z=sample
            available=np.isfinite(z)
            result['stereoSamples']=int(np.unique(cells[available]).size)
    stereo_fit='stereoSamples' in result
    if laser:
        top=np.percentile(z[available],90)
        colors=[];ends=[]
        for wall,(a,d) in enumerate(zip(ring,edges)):
            length=np.linalg.norm(d)
            if length<1:colors.append(None);ends.append(None);continue
            points=a+np.linspace(.08,.92,max(4,int(length*2)))[:,None]*d
            ij=np.floor(points*512/span).astype(int)
            ij=np.unique(ij[((ij>=0)&(ij<512)).all(axis=1)],axis=0)
            samples=cloud[ij[:,1],ij[:,0]]
            mid=samples[:,2]
            keep=(mid>top-row['height']*.82)&(mid<top-1.5)&(samples[:,0]-samples[:,1]>2.0)
            keep&=np.isfinite(samples[:,3:]).all(axis=1)&(samples[:,3:].sum(axis=1)>15)
            samples=samples[keep,3:]
            # Split observations in actual edge order, independent of pixel sorting.
            frac=(((ij[keep]+.5)*span/512-a)@d)/(length*length)
            if detail and len(samples)>=3:
                result.setdefault('_samples',{})[wall]=(frac,np.clip(1+(mid[keep]-top)/row['height'],0,1),samples)
            halves=[samples[frac<.5],samples[frac>=.5]]
            if min(map(len,halves))>=3:
                centre=np.median(samples,axis=0)
                ends.append([color(.3*centre+.7*np.median(v,axis=0)) for v in halves])
            else:ends.append(None)
            colors.append(color(np.median(samples,axis=0)) if len(samples)>=3 else None)
        if any(colors):result['edgeColors']=colors
        if any(ends):result['edgeTones']=ends
    for u in (axis,np.array([-axis[1],axis[0]])):
        v=np.array([-u[1],u[0]])
        a,b=ring@u,ring@v
        length,width=np.ptp(a),np.ptp(b)
        if min(length,width)<3 or p.area<.7*length*width:continue
        along=(q@u-a.min())/length
        across=(q@v-b.min())/width
        direction=math.degrees(math.atan2(u[0],-u[1]))%360
        if laser or stereo_fit:
            gable=1-np.abs(2*across-1)
            models=[('gabled',gable),('skillion',across)]
            if length>=width and p.area>.985*length*width:
                models.append(('hipped',np.minimum(gable,(1-np.abs(2*along-1))*length/width)))
            for kind,values in models:
                m=available.copy()
                for _ in range(3):
                    if m.sum()<.65*available.sum() or np.ptp(values[m])<.48:break
                    X=values[m];Z=z[m];dev=X-X.mean()
                    rise=dev@(Z-Z.mean())/(dev@dev)
                    base=Z.mean()-rise*X.mean()
                    residual=np.abs(z-base-rise*values)
                    m=available&(residual<.45)
                else:
                    if rise<0 and kind!='skillion':continue
                    slope=abs(rise)/(width if kind=='skillion' else width/2)
                    err=np.median(residual[available])
                    if .14<slope<1.2 and err<min(.28,abs(rise)*.21) and .48<abs(rise)<min(6,row['height']*.48) and m.sum()>.72*available.sum():
                        if best is None or err<best[0]:best=(err,kind,abs(rise),(direction+(180 if rise<0 else 0))%360,'rpc-estimate' if stereo_fit else 'lidar-fit')
    if allow_optical_shape and not best and not laser and not stereo_fit and img is not None and row.get('flat',True):
        result['opticalRoofChecked']=True
        evidence=optical_roof_shape(Polygon(np.asarray(image_poly.exterior.coords[:-1])/span*512),img,span/512,row['height'],optical_lum)
        if evidence:
            result.update(evidence)
    if not best and detail and laser and row.get('flat',True):
        props=roof_objects(z,inside,xy,p,img,span/512)
        if props:
            result['roofObjects']=props
    if best:
        _,kind,rise,direction,method=best
        result.update(kind=kind,rise=round(float(rise),3),direction=round(float(direction),3),method=method)
    return result

if __name__=='__main__':
    req=json.loads(Path(sys.argv[1]).read_text('utf8'))
    photo_first=req.get('evidencePolicy')=='photo-first-v1'
    folder=Path(sys.argv[1]).parent
    cloud,credits=load_cloud(Path(sys.argv[2]),req['x'],req['y'])
    image=None
    if req['photo']:
        try:
            parts=[]
            for i in range(4):
                with rasterio.open(folder/(str(i)+'.jpg')) as src:
                    if (src.width,src.height)!=(256,256):raise ValueError()
                    parts.append(src.read([1,2,3]).transpose(1,2,0))
            image=np.vstack([np.hstack(parts[:2]),np.hstack(parts[2:])])
        except Exception:pass
    stereo=None;support=0;stereo_rgb=None;complete=True;cameras=[];rpc_status=None;rpc_evidence={'includeEvidencePlane':True};rpc_votes=None
    if req.get('views'):
        from satellite_rpc import load_views, RPCRejected
        try:
            stereo,support,stereo_rgb,label=load_views(req,Path(sys.argv[2]).parent/'satellite-rpc',cameras,rpc_evidence)
            rpc_votes=rpc_evidence.pop('evidencePlane',None)
            credits.append(label);rpc_status='single-view-supported' if len(cameras)>2 else 'supported'
        except RPCRejected as err:
            # The worker/script revision, manifest and chip SHA bind the
            # cached negative result as tightly as a successful atlas.
            rpc_status='rejected:'+str(err)
        except Exception as err:
            complete=False;rpc_status='source-read-error'
            print('RPC views unavailable: '+type(err).__name__,file=sys.stderr)
    # If the registered single photo lacks a ground altitude, search only
    # within its declared geodetic range, using several separately measured
    # roofs as a local anchor. Never substitute orthometric terrain or open
    # this path to an image without a calibrated camera.
    anchor_support=0
    if len(cameras)>2 and cameras[2].get('ground') is None:
        try:
            from rpc_anchor import infer_ground_anchor
            from rpc_faces import project
            from rasterio.transform import RPCTransformer
            from satellite_rpc import _sample
            model,rgb,mask,*sem=cameras[0][0]
            with RPCTransformer(model) as transformer:
                aligned=infer_ground_anchor(req,cameras[1],rgb,mask,
                    lambda xyz:project(transformer,req,xyz),_sample,sem[0] if sem else None)
            if aligned is None:
                rpc_status='single-view-no-ground-consensus'
                cameras.clear()
            else:
                cameras[2].update(aligned,groundMethod='roof-consensus')
                anchor_support=aligned['support']
                rpc_status='single-view-roof-consensus'
        except (ValueError,OSError,IndexError,TypeError):
            cameras.clear();rpc_status='single-view-no-ground-consensus'
    if len(cameras)>2 and cameras[2].get('fallbackReason'):
        rpc_status='few-view-fallback:'+cameras[2]['fallbackReason']
    base=None
    if req.get('base'):
        try:
            with rasterio.open(folder/'base.jpg') as src:base=src.read([1,2,3]).transpose(1,2,0)
        except Exception:pass
    # Include provisional shapes in the same bounded wall/roof pass, so they
    # actually get roof geometry, finish textures and face selection rather
    # than only a body colour from the candidate detector.
    originals=len(req['rows']);hypotheses=[]
    # A roof contour/colour, a floor tag or a relative height number
    # may guide matching. In photo-first mode none can create a solid.
    if req.get('optical') and req.get('estimate') and not photo_first:
        try:
            hypotheses=roof_hypotheses(req,image,cloud)
        except (ValueError,ArithmeticError,IndexError) as err:
            complete=False
            print('Optical roof candidates unavailable: '+type(err).__name__,file=sys.stderr)
    for candidate in hypotheses:
        i=candidate.get('sourceIndex')
        mapped=type(i) is int and i>=0
        meta=req.get('mapped',[])[i] if mapped else {}
        req['rows'].append({**meta,'ring':req['footprints'][i] if mapped else candidate['ring'],
            'triangles':meta.get('triangles',[]),'height':candidate['height'],'flat':True,
            'mappedFootprint':mapped,'heightInferred':candidate.get('heightEvidence')!='relative-lidar-envelope',
            'roofColor':meta.get('roofColor') or candidate.get('tone')})
    out=[];roof_budget=36;optical_lum=None;ortho=None;aligned_count=0
    if image is not None:
        r,g,b=image.astype('f4').transpose(2,0,1)
        optical_lum=(r+2*g+b)*.25
    if image is not None and req.get('estimate') and not req.get('roofProtected') and not req.get('maskOverflow'):
        ortho=ortho_context(req)
    house_mask=None
    if (rpc_votes is not None and rpc_evidence.get('captureEpochVerified') is True and
            rpc_evidence.get('threePlusCells',0)>=20 and req.get('estimate') and
            not req.get('geometryProtected') and not req.get('maskOverflow')):
        from rpc_house import exclusions,relative_house
        house_mask=exclusions(req.get('masks',[])+[r['ring'] for r in req['rows']])
    house_budget=64
    for i,row in enumerate(req['rows']):
        try:
            registration=None; house=None
            if (house_mask is not None and house_budget>0 and row.get('heightInferred') and
                    not row.get('registered') and not row.get('anchorHeightEvidence') and row.get('flat')):
                house_budget-=1
                house=relative_house(row['ring'],stereo[::4,::4],rpc_votes,house_mask,req['span'],
                                     float(cameras[1][1]-cameras[1][0]))
                if house:
                    row['height']=house['relativeM']
                    row['heightInferred']=False

            if photo_first and row.get('heightInferred'):
                out.append({})
                continue
            if ortho is not None and (i<originals or row.get('mappedFootprint')):
                registration=ortho_align(row['ring'],image,req['span'],ortho)
            result=fit(row,image,cloud,req['span'],stereo if req.get('estimate') else None,req.get('estimate',False),optical_lum,registration,allow_optical_shape=not photo_first)
            if house:result['rpcHouseHeight']=house
            if result.get('orthoRoofOffset'):aligned_count+=1
            if not req.get('estimate') and result.get('method')!='lidar-fit':
                for key in ('kind','rise','direction','method','roofShapeEvidence','roofRiseEvidence'):result.pop(key,None)
            if (roof_budget>0 and len(cameras)==2 and req.get('estimate') and not req.get('geometryProtected') and
                result.get('stereoSamples') and row.get('flat') and not result.get('kind') and not result.get('roofObjects')):
                roof_budget-=1
                try:
                    step=float(cameras[1][1]-cameras[1][0])
                    parts=raised_parts(stereo,stereo_rgb,row['ring'],row['height'],req['span'],step,rpc_votes)
                    if parts:
                        result['roofObjects']=parts
                        result['roofObjectEvidence']='rpc-stereo-relative-protrusions'
                except (ValueError,ArithmeticError,IndexError):pass
            if base is not None and base.shape==(256,256,3):
                x,y=np.floor(np.array(row['ring']).mean(0)*32+[req['x']%8*32,req['y']%8*32]).astype(int)
                if 0<=x<256 and 0<=y<256:
                    result['tone']=color(base[y,x])
            out.append(result)
        except (ValueError,IndexError,ArithmeticError):out.append({})
    trees=[];atlas=False;rpc_walls=rpc_roofs=0;street=[];foreground=[];blocked=None
    if len(cameras)==2 and req.get('streetContext') and not req.get('streetProtected') and req.get('estimate'):
        try:
            from rpc_street_objects import recover
            blocked=no_plant(req)
            step=float(cameras[1][1]-cameras[1][0])
            street,foreground,blocked=recover(stereo,stereo_rgb,blocked,cloud,req['span'],step)
        except Exception as err:
            complete=False
            print('RPC foreground unavailable: '+type(err).__name__,file=sys.stderr)
    if cameras and req['rows']:
        # Metric/registered photo reprojection outranks a single-ortho
        # silhouette and an unmeasured rise. Keep the optical candidate if
        # the more authoritative calibrated face assignment fails.
        saved_roofs={}
        for i,entry in enumerate(out):
            if entry.get('method')=='aerial-ridge-estimate':
                saved_roofs[i]={key:entry.pop(key) for key in
                    ('kind','rise','direction','method','roofShapeEvidence','roofRiseEvidence') if key in entry}
        try:
            from rpc_faces import bind
            rpc_walls,rpc_roofs=bind(req,out,stereo,cameras,folder,foreground)
            if not rpc_walls and not rpc_roofs:rpc_status='geometry-no-visible-face'
        except Exception as err:
            complete=False;rpc_status='face-assignment-error'
            for r in out:r.pop('rpcWalls',None);r.pop('rpcRoof',None)
            print('RPC building assignment unavailable: '+type(err).__name__,file=sys.stderr)
        finally:
            for i,m in saved_roofs.items():
                entry=out[i]
                if not entry.get('rpcWalls') and not entry.get('rpcRoof') and not entry.get('inferredHeight'):
                    entry.update(m)
    if cameras and not req['rows']:rpc_status='geometry-wait'
    if req.get('estimate'):
        try:
            if not photo_first:
                atlas=wall_atlas(folder,req,out)
        except Exception as err:
            complete=False
            print('Finish atlas rejected: '+type(err).__name__,file=sys.stderr)
            for row in out:row.pop('finishSlots',None)
        try:
            if blocked is None:blocked=no_plant(req)
            if image is not None:
                trees=canopy(image,cloud,req['span'],blocked,stereo)
            elif stereo_rgb is not None:
                trees=canopy(stereo_rgb,cloud,req['span'],blocked,stereo)
            elif req.get('cover') and not photo_first:
                trees=worldcover(req,blocked,base,Path(sys.argv[2]).parent)
                if trees:credits.append(WC_CREDIT)
            if photo_first:
                trees=[q for q in trees if q[7]=='height']
        except Exception as err:
            complete=False
            print('Canopy unavailable: '+type(err).__name__,file=sys.stderr)
    for candidate,detail in zip(hypotheses,out[originals:]):
        revised=detail.get('inferredHeight')
        if (type(revised) in (int,float) and math.isfinite(revised) and 2.5<=revised<=26. and
            candidate.get('sourceIndex') is not None and candidate.get('heightEvidence') is None):
            candidate.update(height=revised,heightEvidence='single-rpc-outline-estimate')
        if not detail.get('tone') and candidate.get('tone'):
            detail['tone']=candidate['tone']
        candidate['fit']=detail
    # Only publish relative corrections that actually produced a visible
    # source face in the atlas. An untextured footprint remains a prior.
    for entry in out:
        if not entry.get('rpcWalls') and not entry.get('rpcRoof'):
            entry.pop('rpcHouseHeight',None)
    rpc_evidence.pop('includeEvidencePlane',None)
    semantic=sum(v.get('semanticPixels',0) for r in out
                 for v in [r.get('rpcRoof'),*r.get('rpcWalls',[])] if v)
    rect_walls=sum(v.get('rectification')=='calibrated-partial-v1' for r in out for v in r.get('rpcWalls',[]) if v)
    rect_roofs=sum(r.get('rpcRoof',{}).get('rectification')=='calibrated-partial-v1' for r in out)
    for entry in out:entry.pop('_samples',None)
    print(json.dumps(dict(rows=out[:originals],credits=credits,canopy=trees,street=street,atlas=atlas,
                          hypotheses=hypotheses,stereoSamples=support,rpcWalls=rpc_walls,rpcRoofs=rpc_roofs,orthoRoofAligned=aligned_count,
                          semanticTexels=semantic,rectWalls=rect_walls,rectRoofs=rect_roofs,
                          anchorSupport=anchor_support,rpcStatus=rpc_status,complete=complete,rpcGeometryEvidence=rpc_evidence,
                          **({'evidencePolicy':'photo-first-v1'} if photo_first else {})),allow_nan=False))

