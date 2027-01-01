"""At an actual mapped outline, recover absent surfaces from independent evidence.

Colour is sampled from the canonical orthophoto interior, never represented as
facade pixels. Height from local reference controls is not absolute altitude.
"""
from pathlib import Path
from hashlib import sha256
from io import BytesIO
from sys import argv
import json
import math
from time import monotonic
import numpy as np
from PIL import Image
from shapely import LineString, Point, Polygon, STRtree, contains_xy
from shapely.affinity import translate
from shapely.errors import GEOSException

N=512
DATA_FAILURE=(ValueError,TypeError,IndexError,ArithmeticError,GEOSException)
OPTIONAL_FAILURE=(ImportError,)+DATA_FAILURE

def checked_tint(source, expected):
        # Decode exactly the verified original bytes, not a second file open.
        if not 0<source.stat().st_size<=4*1024*1024:
            raise ValueError('invalid local roof evidence size')
        data=source.read_bytes()
        if not 0<len(data)<=4*1024*1024 or sha256(data).hexdigest()!=expected:
            raise ValueError('mismatched local roof evidence')
        with Image.open(BytesIO(data)) as im:
            if im.size!=(256,256) or im.format!='JPEG':raise ValueError('invalid roof evidence')
            return np.asarray(im.convert('RGB'),dtype=np.float32)


def make_photo(folder, tier, expected, pieces):
    if tier=='z17':return checked_tint(folder/'roof-evidence.jpg',expected)
    if tier=='partial-z18':
        available={q['index'] for q in pieces}
        if not 1<=len(available)==len(pieces)<=4 or not available.issubset({0,1,2,3}):
            raise ValueError('invalid partial aerial evidence')
        canvas=np.zeros((N,N,3),dtype=np.float32)
        for q in pieces:
            i=q['index'];y=i//2*256;x=i%2*256
            canvas[y:y+256,x:x+256]=checked_tint(folder/f'roof-evidence-{i}.jpg',q['sha256'])
        return canvas
    if tier!='z18':raise ValueError('unavailable aerial color')

    canvas=np.zeros((N,N,3),dtype=np.float32)
    for i in range(4):
        with Image.open(folder/f'{i}.jpg') as source:
            if source.size!=(256,256) or source.format!='JPEG': raise ValueError('invalid photo tile')
            y=(i//2)*256;x=(i%2)*256
            canvas[y:y+256,x:x+256]=np.asarray(source.convert('RGB'),dtype=np.uint8)
    return canvas


def col(x):
    return '#%02x%02x%02x'%tuple(np.clip(np.rint(x),0,255).astype('i4'))


def region(poly,pad,size=N):
    lo,hi,right,bottom=poly.bounds
    left=max(0,int(math.floor(lo-pad)));top=max(0,int(math.floor(hi-pad)))
    right=min(size,int(math.ceil(right+pad)));bottom=min(size,int(math.ceil(bottom+pad)))
    if left>=right or top>=bottom or (right-left)*(bottom-top)>52_000:return None
    y,x=np.mgrid[top:bottom,left:right]+.5
    return np.s_[top:bottom,left:right],x,y


def photo_color(poly,pixels,pitch,full=True,known_height=False):
    # Only documented, georeferenced high-resolution original tile pixels.
    # Subselect the interior; a varying roof and a low-contrast real outline
    # can still enter, but vegetation, cloud and uniform nodata must not.
    b=region(poly,max(2.,2./pitch),pixels.shape[0])
    if b is None:return None
    sl,x,y=b
    inner=poly.buffer(-min(1.8,max(.62,.38/pitch)))
    if inner.is_empty:return None
    inside=contains_xy(inner,x,y)
    window=pixels[sl];rgb=window[inside]
    small=poly.area*pitch*pitch<13.
    minimum=(7 if small else 12) if full else (6 if known_height else 10)
    if len(rgb)<minimum or len(rgb)<.32*inner.area:return None
    red,green,blue=rgb.T
    lum=(red+2*green+blue)*.25
    green_mask=(green-red>10.)&(green-blue>9.)
    valid=(lum>18.)&(lum<252.)&~green_mask
    visible=float(valid.mean())
    if (visible<(.65 if small else .37) or valid.sum()<minimum or np.quantile(lum[valid],.75)<24.):
        return None

    roof=rgb[valid];tone=np.median(roof,axis=0)
    outside=contains_xy(poly.buffer(max(2.,2./pitch)),x,y)&~contains_xy(poly.buffer(max(.65,.48/pitch)),x,y)
    ground=window[outside]
    # Unavailable quadrants are not dark surface samples or contrast edges.
    ground=ground[np.max(ground,axis=1)>18.]
    spread=float(np.quantile(np.max(abs(roof-tone),axis=1),.72))
    contrast=float(np.linalg.norm(tone-np.median(ground,axis=0))) if len(ground)>=9 else 0.
    partial=visible<.72 or float(np.median(lum[valid]))<35. or small
    if partial:
        # Spatially separated clear pixels are needed for an occluded
        # footprint. Partial and small patches supply colour, not full UVs.
        xx=x[inside][valid];yy=y[inside][valid]
        reach=min(np.ptp(xx),np.ptp(yy))
        if reach<(1.8 if small else 3.) or contrast<(10. if small else 14.) and spread<8.:
            return None
    elif contrast<8.5 and spread<4.0:
        # Explicit registered roof elevation + a real complete footprint is
        # independent of color. Permit low-contrast true image tint only when
        # at least 80% of the interior is clear and metric sampling is adequate.
        # It is not the photographic observation of a roof edge or wall.
        if not known_height or visible<.80 or len(rgb)<minimum+3 or lum[valid].mean()<44.:
            return None
        partial=True
    if not full and not known_height and (poly.area*pitch*pitch<28. or contrast<13.):
        return None
    # The borrowed palette is explicitly an estimated wall finish. Avoid a
    # white mass and don't copy one roof photo onto another facade.
    wall=tone.copy() # photo-derived base tone, no fabricated facade patterns
    return tone,wall,bool(full and not partial),visible


def ground_at(center,anchors):
    """Local, well-conditioned relative ground, never a new datum alignment."""
    delta=anchors[:,:2]-center
    dist=np.linalg.norm(delta,axis=1)
    ids=np.argsort(dist)[:7]
    ids=ids[dist[ids]<=102.]
    if len(ids)<4 or dist[ids].min()>48.:return None
    q=delta[ids]/40.
    # Bound extrapolation beyond sampled terrain rather than inventing it.
    if not Polygon(anchors[ids,:2]).convex_hull.buffer(12.).covers(Point(center)):return None
    design=np.column_stack((q,np.ones(len(q))))
    w=1./np.maximum(8.,dist[ids])
    a,_,rank,_=np.linalg.lstsq(design*w[:,None],anchors[ids,2]*w,rcond=None)
    e=abs(design@a-anchors[ids,2])
    if rank!=3 or np.quantile(e,.65)>3.8 or np.linalg.norm(a[:2])>31.:return None
    return lambda v: (v-center)@a[:2]/40.+a[2]


def measured(data,span):
    if not data:return None
    anchors=np.asarray(data['anchors'],'f8')
    anchors[:,:2]*=span
    roof=[];wall=[]
    for hint,polygon in data['faces']:
        raw=np.asarray(polygon,'f8');a=raw[:,:3].copy()
        rgb=np.median(raw[:,3:],axis=0) if raw.shape==(3,6) else None
        a[:,:2]*=span
        cross=np.cross(a[1]-a[0],a[2]-a[0]);norm=np.linalg.norm(cross)
        if norm<.09:continue
        center=a.mean(0)
        slope=abs(cross[2])/norm
        if hint==1 or hint==0 and slope>.64:
            geo=Polygon(a[:,:2])
            if geo.is_valid and geo.area>.025:roof.append((geo,center,rgb))
        elif (hint==2 or slope<.5) and np.ptp(a[:,2])>.85:
            wall.append((Point(center[:2]),a,rgb))
    return (anchors,roof,STRtree([x[0] for x in roof]),wall,STRtree([x[0] for x in wall]))


def support(poly,index):
    if index is None:return None,False,[],None
    anchors,roof,rt,wall,wt=index
    ctr=np.asarray(poly.representative_point().coords[0])
    ground=ground_at(ctr,anchors)
    if ground is None:return None,False,[],None
    count=0.;seen=[];colours=[];ids=rt.query(poly,predicate='intersects')
    for k in ids:
        g,z,rgb=roof[k]
        if not poly.buffer(.24).covers(Point(z[:2])):continue
        h=float(z[2]-ground(z[:2]))
        if not 2.15<=h<=95.:continue
        common=poly.intersection(g).area
        if common<.03:continue
        count+=common;seen.append(h)
        if rgb is not None:colours.append((h,rgb))
    if len(seen)<3 or count<max(.85,.065*poly.area):return None,False,[],None
    roof_h=float(np.median(seen))
    if np.quantile(abs(np.asarray(seen)-roof_h),.7)>6.0:return None,False,[],None
    # The source faces stay authoritative. A verified elevated roof is not
    # copied, and only those sides that lack vertical evidence receive fill.
    verts=np.asarray(poly.exterior.coords[:-1])
    protected=[]
    for j,a in enumerate(verts):
        b=verts[(j+1)%len(verts)]
        edge=LineString([a,b]);border=edge.buffer(1.05,cap_style=2)
        for k in wt.query(border,predicate='intersects'):
            g,t,_=wall[k];heights=t[:,2]-ground(t[:,:2])
            if np.ptp(heights)>max(.65,.20*roof_h) and np.max(heights)>.34*roof_h and np.min(heights)<roof_h:
                protected.append(j);break
    agree=[rgb for h,rgb in colours if abs(h-roof_h)<=1.25]
    return roof_h,True,protected,np.median(agree,axis=0) if len(agree)>=2 else None


def fitted_building_surface(poly,index,span,observed_height):
    """A dense roof can support a connected plane, not a flat extrusion.
    All finish samples are scoped to the same façade; gaps are inference.
    """
    if index is None or poly.area<15.:return None,None
    anchors,roof,rt,wall,wt=index
    origin=np.asarray(poly.centroid.coords[0])
    vertices=np.asarray(poly.exterior.coords[:-1])
    g=ground_at(origin,anchors)
    if g is None:return None,None
    rows=[];areas=[];foot=poly.buffer(.18)
    for k in rt.query(poly,predicate='intersects')[:360]:
        tri,mid,_=roof[k]
        if not foot.covers(Point(mid[:2])):continue
        h=float(mid[2]-g(origin))
        overlap=poly.intersection(tri).area
        if overlap<.06 or not 1.8<=h<=95:continue
        rows.append([*mid[:2],h]);areas.append(tri.intersection(poly))
    plane=None
    if len(rows)>=10:
        q=np.asarray(rows)
        covered=sum(t.area for t in areas)
        # A fit cannot extrapolate from a single corner to the whole building.
        hull=Polygon(q[:,:2]).convex_hull
        if covered>=.14*poly.area and hull.area>=.45*poly.area:
            x=np.column_stack((q[:,:2]-origin,np.ones(len(q))))
            par,_,rank,_=np.linalg.lstsq(x,q[:,2],rcond=None)
            error=abs(x@par-q[:,2]);keep=error<=.38
            if rank==3 and np.count_nonzero(keep)>=max(9,.80*len(q)):
                par,_,rank,_=np.linalg.lstsq(x[keep],q[keep,2],rcond=None)
                error=abs(x@par-q[:,2])
                corners=(vertices-origin)@par[:2]+par[2]
                median=float(np.quantile(error,.8));rise=float(np.ptp(corners))
                if rank==3 and median<=.35 and .025<=np.linalg.norm(par[:2])<=.72 and .24<=rise<=5.0 and np.min(corners)>1.75 and abs(float(np.max(corners))-observed_height)<2.75:
                    plane={'method':'locally-surveyed-roof-plane-v1','heights':[round(float(h),3) for h in corners],
                           'samples':len(q),'residualM':round(median,3),'coverage':round(hull.area/poly.area,3)}
    hues=[]
    for a,b in zip(vertices,np.roll(vertices,-1,axis=0)):
        edge=LineString([a,b]);band=edge.buffer(.75,cap_style=2);votes=[];seen=[]
        for k in wt.query(band,predicate='intersects')[:128]:
            _,tri,rgb=wall[k]
            if rgb is None:continue
            center=tri.mean(0);y=float(center[2]-g(center[:2]))
            if not .65<y<observed_height+.5:continue
            votes.append(rgb);seen.append(edge.project(Point(center[:2])))
        if len(votes)>=3 and np.ptp(seen)>=min(1.5,edge.length*.30):
            hsv=np.median(np.asarray(votes),axis=0);hues.append(col(hsv) if np.quantile(np.linalg.norm(np.asarray(votes)-hsv,axis=1),.7)<=75 else None)
        else:hues.append(None)
    return plane,hues


def roof_samples(row,grid,span,pixels,other,full,known_height):
    raster=Polygon(np.asarray(row['ring'])*grid)
    sampled=photo_color(raster,pixels,span/grid,full,known_height) if pixels is not None else None
    second=photo_color(Polygon(np.asarray(row['ring'])*256),other,span/256,False,known_height) if other is not None else None
    samples=int(sampled is not None or second is not None)
    if sampled is None:sampled=second
    elif second is not None:
        # A coherent roof can use both real palettes. Do not add a false
        # seam from images that disagree substantially on a local surface.
        if np.linalg.norm(sampled[0]-second[0])<=33.:
            w=float(np.clip(.72*sampled[3]/max(.45,second[3]),.40,.77))
            sampled=tuple(w*c+(1-w)*a for c,a in zip(sampled[:2],second[:2]))+(False,max(sampled[3],second[3]))
            samples=2
        elif sampled[3]<.56<second[3]:
            sampled=second
    return raster,sampled,samples


def measured_ridge(poly, ridge, index):
    """Fit the rise to surveyed samples while the photo constrains its axis.
    A flat or contradicted scan is not bent to match a line in the photo.
    """
    if index is None:return None
    anchors,roof,rt,_,_=index
    ctr=np.asarray(poly.representative_point().coords[0])
    ground=ground_at(ctr,anchors)
    if ground is None:return None
    bearing=np.deg2rad(ridge['direction'])
    axis=np.array([np.sin(bearing),-np.cos(bearing)])
    normal=np.array([-axis[1],axis[0]])
    vertices=np.asarray(poly.exterior.coords[:-1]); uv=vertices@normal
    lo,hi=float(min(uv)),float(max(uv))
    width=hi-lo
    extent=vertices@axis
    if width<3:return None
    centers=[];seen=set()
    for k in rt.query(poly,predicate='intersects')[:160]:
        geom,z,_=roof[k]
        if geom.area<.05 or not poly.buffer(.18).covers(Point(z[:2])):continue
        tag=tuple(np.floor(z[:2]/.55).astype(int))
        if tag in seen:continue
        seen.add(tag)
        h=float(z[2]-ground(z[:2]))
        if 2.15<=h<=95.:centers.append((z[:2],h))
    if len(centers)<9:return None
    pts=np.asarray([p for p,_ in centers]); z=np.asarray([h for _,h in centers])
    f=np.clip((pts@normal-lo)/width,0,1)
    mid=float(ridge['ridgeFraction']) if ridge['kind']=='gabled' else .5
    a=np.minimum(f/mid,(1.-f)/(1.-mid))
    if ridge['kind']=='hipped':
        u=pts@axis;low,high=min(extent),max(extent)
        run=min(width,high-low)/2.
        a=np.minimum.reduce([a, (u-low)/run, (high-u)/run])
    a=np.clip(a,0,1)
    if np.ptp(a)<.40 or (f<mid-.07).sum()<2 or (f>mid+.07).sum()<2:return None
    # The spatial sampling of the roof can be clustered. Use a robust
    # slope determined by separately sampled eaves and ridge zones.
    upper=a>=np.quantile(a,.67);lower=a<=np.quantile(a,.33)
    if upper.sum()<3 or lower.sum()<3:return None
    separation=np.median(a[upper])-np.median(a[lower])
    if separation<.32:return None
    rise=float((np.median(z[upper])-np.median(z[lower]))/separation)
    if not .38<=rise<=min(4.,.55*width):return None
    flat=np.median(abs(z-np.median(z)))
    b=z-rise*a;eave=float(np.median(b))
    residual=float(np.quantile(abs(b-eave),.7))
    if residual>max(.43,.33*rise) or residual>flat*.94+.12:return None
    return {'rise':round(rise,3),'samples':len(centers),'residualM':round(residual,3),
            'peakM':round(eave+rise,3),'method':'measured-shape-photo-ridge-v1'}


def interior_roof_palette(raster,pixels):
    """Geographically indexed interior-only samples, never made into facade data."""
    if pixels is None:return []
    lo,top,hi,bottom=raster.bounds
    interior=raster.buffer(-1.1)
    if interior.is_empty or min(hi-lo,bottom-top)<5:return []
    size=pixels.shape[0]
    taps=[]
    for y in np.linspace(top,bottom,7)[1:-1]:
        for x in np.linspace(lo,hi,7)[1:-1]:
            c=int(x);r=int(y)
            if c<1 or r<1 or c>=size-1 or r>=size-1:continue
            ox,oy=np.meshgrid(np.arange(c-1,c+2)+.5,np.arange(r-1,r+2)+.5)
            p=pixels[r-1:r+2,c-1:c+2].reshape(-1,3)
            lum=(p[:,0]+2*p[:,1]+p[:,2])*.25
            mask=contains_xy(interior,ox,oy).ravel()&(lum>22)&(lum<250)&~((p[:,1]>p[:,0]+11)&(p[:,1]>p[:,2]+10))
            if mask.sum()<4:continue
            taps.append([round((c+.5)/size,7),round((r+.5)/size,7),col(np.median(p[mask],axis=0))])
    return taps if len(taps)>=5 else []


def refine(details,pixels,span,inp,index):
    """Optional shape/texture detail cannot suppress the admitted base faces."""
    if not details:return
    # The core result is complete. Time-limit costly optical searches on a
    # busy machine, and never charge that time to the stable base admission.
    deadline=monotonic()+.85
    try:
        from aerial_roofs import optical_roof_shape
        from ortho_roof_registration import align, context
        photo_ctx=context({'footprints':[row['ring'] for row in inp['known']],
                           'roads':inp['ways'],'water':inp['water'],'span':span})
    except OPTIONAL_FAILURE:return
    lum=(pixels[...,0]+2*pixels[...,1]+pixels[...,2])*.25
    pitch=span/N
    remaining_align=28
    # Resolve measured/photo candidates first: these are cheap, independent
    # of photo-perimeter search, and unlikely to be revisited by the player.
    scanned=[x for x in details if x[-1]['observed']]
    plain=[x for x in details if not x[-1]['observed']]
    order=scanned[:48]+plain[:148]
    plain_started=False
    for row,poly,raster,r in order:
        if not r['observed'] and not plain_started:
            deadline=monotonic()+2.0
            plain_started=True
        if monotonic()>=deadline:
            if r['observed']:continue
            break
        try:
            ridge=optical_roof_shape(raster,pixels,pitch,r['height'],lum,shortHeight=True)
            if ridge:
                r['ridge']=ridge
                if r['observed']:
                    fit=measured_ridge(poly,ridge,index)
                    if fit:r['ridgeMeasured']=fit
                continue
        except DATA_FAILURE:pass
        if not r['observed'] and remaining_align>0 and 26.<poly.area<1000.:
            remaining_align-=1
            try:
                a=align(row['ring'],pixels,span,photo_ctx)
                if a:
                    dx,dy=a['orthoRoofOffset'];shifted=translate(raster,dx*N,dy*N)
                    alternate=photo_color(shifted,pixels,pitch,True,row['mapped'] is not None)
                    if alternate is not None and alternate[2]:
                        raster=shifted;r['perimeter']=a;r['tone']=col(alternate[0]);r['wall']=col(alternate[1])
            except DATA_FAILURE:pass
        if monotonic()>=deadline:break
        try:
            ridge=optical_roof_shape(raster,pixels,pitch,r['height'],lum)
            if ridge:
                r['ridge']=ridge
                if r['observed']:
                    fit=measured_ridge(poly,ridge,index)
                    if fit:r['ridgeMeasured']=fit
        except DATA_FAILURE:pass


def complete_roof_halo(raster,pieces,pitch):
    # Segmentation and small georeferencing shifts must see original pixels
    # around the whole roof, not a dark boundary of an absent image quadrant.
    available={q['index'] for q in pieces}
    lo,top,hi,bottom=raster.bounds
    padding=max(12.,6.5/pitch)
    if lo<padding or top<padding or hi>N-padding or bottom>N-padding:
        return False
    return all(y*2+x in available
               for y in range(int((top-padding)//256),int((bottom+padding)//256)+1)
               for x in range(int((lo-padding)//256),int((hi+padding)//256)+1))


def main(inp,folder):
    span=inp['span'];tier=inp['photo'];full=tier=='z18'
    grid=256 if tier=='z17' else N;pitch=span/grid
    if not .04<=pitch<=(.65 if full else 1.22):raise ValueError('metric scale')
    water=[]
    for parts in inp['water']:
        obj=Polygon(np.asarray(parts[0])*span,[np.asarray(q)*span for q in parts[1:]])
        if obj.is_valid:water.append(obj)
        else:
            # A faulty polygon must not silently permit a roof over actual
            # water. The upstream localizer also keeps malformed hazards.
            x0,y0,x1,y1=obj.bounds
            if np.isfinite([x0,y0,x1,y1]).all() and x1>x0 and y1>y0:
                water.append(Polygon([(x0,y0),(x1,y0),(x1,y1),(x0,y1)]))
    wt=STRtree(water)
    roads=[LineString(np.asarray([a,b])*span).buffer(max(.6,min(12.,.32*w)),cap_style=2) for a,b,w in inp['ways']]
    ot=STRtree(roads)
    try:pixels=make_photo(folder,tier,inp['photoId'],inp.get('parts')) if tier else None
    except (OSError,ValueError):pixels=None
    other=None
    if inp.get('alternate'):
        try:other=checked_tint(folder/'roof-evidence.jpg',inp['alternate'])
        except (OSError,ValueError):
            # A compound colour receipt promises both inputs. Keep existing
            # independent surface evidence, not an unverifiable blend.
            pixels=None
    try:index=measured(inp['model'],span)
    except DATA_FAILURE:index=None
    results=[];details=[];clear_footprints=[]
    reason={k:0 for k in ['noRoofEvidence','waterConflict','roadConflict','invalidOutline','missingImagePixels',
                          'exclusionBudget','candidateAnalysisFailed']}
    for i,row in enumerate(inp['known']):
        if inp['skip'][i]:
            results.append({'index':i,'observed':True});continue
        if inp.get('blocked') and inp['blocked'][i]:
            reason['exclusionBudget']+=1;continue
        try:
            poly=Polygon(np.asarray(row['ring'])*span)
            if not poly.is_valid or not 5<=poly.area<=9000:
                reason['invalidOutline']+=1;continue
            if any(poly.intersection(water[k]).area>.045*poly.area for k in wt.query(poly,predicate='intersects')):
                reason['waterConflict']+=1;continue
            if any(poly.intersection(roads[k]).area>.18*poly.area for k in ot.query(poly,predicate='intersects')):
                reason['roadConflict']+=1;continue
            clear_footprints.append(i)
            height,roof_ok,wall_edges,camera_roof_tone=support(poly,index)
            known_height=row['mapped'] is not None
            raster,sampled,samples=roof_samples(row,grid,span,pixels,other,full,known_height)
            r={'index':i,'roofSamples':samples,'observed':roof_ok,'observedWallEdges':wall_edges,'roofImageEvidence':sampled is not None,'surfaceColorEvidence':roof_ok and camera_roof_tone is not None}
            if not roof_ok and sampled is None:
                reason['noRoofEvidence' if pixels is not None or other is not None else 'missingImagePixels']+=1;continue
            if roof_ok:
                r.update(height=round(height,2),heightEvidence='relative-lidar-envelope')
                if inp['model']['kind']=='surveyed':
                    plane,tones=fitted_building_surface(poly,index,span,height)
                    if plane:r['surveyPlane']=plane
                    if any(tones or []):r['surveyWallColours']=tones
            elif known_height:
                r.update(height=round(row['mapped'],2),heightEvidence='mapped-height-attribute')
            elif row['floors'] is not None:
                r.update(height=round(row['floors']*3.0,2),heightEvidence='mapped-floor-estimate')
            else:
                rect=np.asarray(poly.minimum_rotated_rectangle.exterior.coords[:-1])
                if len(rect)!=4:
                    reason['invalidOutline']+=1;continue
                width=min(np.linalg.norm(rect-np.roll(rect,-1,axis=0),axis=1))
                height=float(np.clip(2.65+.25*width,2.8,12.))
                r.update(height=round(height,2),heightEvidence='photo-footprint-estimate')
            if sampled is None:
                if camera_roof_tone is None:
                    reason['missingImagePixels']+=1;continue
                sampled=(camera_roof_tone,camera_roof_tone,False)
            r.update(tone=col(sampled[0]),wall=col(sampled[1]),roofTextureEligible=bool(sampled[2]))
            if not roof_ok and r['roofImageEvidence'] and pixels is not None:
                try:r['roofPixelSamples']=interior_roof_palette(raster,pixels)
                except DATA_FAILURE:pass
            if pixels is not None and r['roofImageEvidence'] and (
                full and sampled[2] or inp.get('worldOpenRoof') is True and tier=='partial-z18' and
                complete_roof_halo(raster,inp.get('parts') or [],pitch)):
                if not full:r['worldOpenRoof']=True
                details.append((row,poly,raster,r))
            results.append(r)
        except DATA_FAILURE:
            # Reject this footprint, not neighbours. Never bypass exclusions
            # or turn a ring whose validity cannot be established into walls.
            reason['candidateAnalysisFailed']+=1
    refine(details,pixels,span,inp,index)
    return {'rows':results,'clearFootprints':clear_footprints,'unresolvedReasons':reason}


def probe():
    # Exercising actual APIs is more reliable than package imports only.
    p=Polygon([(0,0),(2,0),(2,2),(0,2)])
    assert bool(contains_xy(p,1.,1.)) and int(STRtree([p]).query(p,predicate='intersects')[0])==0
    memory=BytesIO();Image.new('RGB',(2,2),(173,111,92)).save(memory,format='JPEG')
    assert Image.open(BytesIO(memory.getvalue())).size==(2,2)
    assert np.isfinite(np.linalg.lstsq(np.eye(2),np.ones(2),rcond=None)[0]).all()
    return {'ready':True,'schema':1}


if __name__=='__main__':
    path=Path(argv[1])
    data=probe() if argv[1]=='--probe' else main(json.loads(path.read_bytes()),path.parent)
    print(json.dumps(data,separators=(',',':'),allow_nan=False))
