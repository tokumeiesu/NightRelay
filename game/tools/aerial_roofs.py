"""Bounded optical roof hypotheses, never survey geometry or collision.

The orthophoto estimates coverage and roof colour, not wall pixels or height.
Unknown outlines need clean structural and cast-shadow evidence. Independent
street context can support weaker shadows. Source footprints stay distinct
from photo-only candidates, and all inferred heights stay visual only.
"""
import math

import numpy as np
from rasterio.features import rasterize, shapes
from shapely import LineString, Polygon, contains_xy
from shapely.geometry import shape

from scene_features import mean_box, no_plant

SIZE = 512
PHOTO_CAP = 48
ACTIVE_PHOTO_CAP = 112
MAPPED_CAP = 256


def _shape_mask(polygons):
    if not polygons:
        return np.zeros((SIZE, SIZE), bool)
    return rasterize(((p, 1) for p in polygons), out_shape=(SIZE, SIZE),
                     all_touched=True, dtype='uint8').astype(bool)


def _polygon(ring, holes=()):
    p = Polygon(np.asarray(ring) * SIZE, [np.asarray(h) * SIZE for h in holes])
    return p if p.is_valid and not p.is_empty else None


def _water(req):
    result = []
    for item in req.get('water', []):
        if not item:
            continue
        p = _polygon(item[0], item[1:])
        if p is not None:
            result.append(p)
    return _shape_mask(result)


def _road_context(req, pitch):
    return _shape_mask([LineString(np.asarray([a, b]) * SIZE).buffer(
        (min(24., width / 2.) + 28.) / pitch, quad_segs=2)
        for a, b, width in req.get('roads', [])])


def _polygon_samples(poly, image, lum, avoid, pitch):
    """Sample the interior and context, never promote water/vegetation pixels."""
    pad = max(3., 2.8 / pitch)
    l, t, r, b = poly.bounds
    if min(l,t) < 1 or max(r,b) > SIZE-1:
        return None
    x0, y0 = max(0, int(l-pad)), max(0, int(t-pad))
    x1, y1 = min(SIZE, math.ceil(r+pad)), min(SIZE, math.ceil(b+pad))
    yy, xx = np.mgrid[y0:y1,x0:x1]+.5
    window = np.s_[y0:y1,x0:x1]
    mid = contains_xy(poly.buffer(-max(.65,.32/pitch)), xx, yy)
    outer = (contains_xy(poly.buffer(pad),xx,yy) &
             ~contains_xy(poly.buffer(max(1.,.55/pitch)),xx,yy) & ~avoid[window])
    if mid.sum()<18 or outer.sum()<20:
        return None
    pixels = image[window][mid]
    tone = np.median(pixels,axis=0)
    m = np.median(lum[window][mid])
    surround = lum[window][outer]
    color_delta = float(np.linalg.norm(tone - np.median(image[window][outer],axis=0)))
    texture = float(np.median(np.abs(lum[window][mid]-m)))
    green_ratio = float(((pixels[:,1]-pixels[:,0]>8) & (pixels[:,1]-pixels[:,2]>10)).mean())
    if not (34 < m < 252) or green_ratio > .27:
        return None
    return (tone,m,float(np.median(surround)),color_delta,texture)


def _edge_support(rect, image, lum, forbidden, pitch):
    """Verify opposed straight colour edges and an outside darker edge."""
    result = []
    lengths = []
    bounds = np.asarray(rect.exterior.coords[:-1],float)
    center = bounds.mean(0)
    for a,b in zip(bounds,np.roll(bounds,-1,axis=0)):
        axis = b-a
        width = float(np.linalg.norm(axis))
        lengths.append(width*pitch)
        if width < 6:
            result.append((False,False))
            continue
        points = a + np.linspace(.16,.84, max(5,min(30,int(width/2))))[:,None]*axis
        inward = (center-(a+b)*.5)
        inward /= np.linalg.norm(inward)
        offset = max(1.7,min(4.,1.05/pitch))
        ij_in = np.floor(points + offset*inward).astype(int)
        ij_out = np.floor(points - offset*inward).astype(int)
        if min(ij_in.min(),ij_out.min())<0 or max(ij_in.max(),ij_out.max())>=SIZE:
            result.append((False,False))
            continue
        xi,yi = ij_in.T
        xo,yo = ij_out.T
        allowed = ~forbidden[yo,xo]
        if allowed.mean()<.55:
            result.append((False,False))
            continue
        delta = np.linalg.norm(image[yi,xi]-image[yo,xo],axis=1)[allowed]
        shade = (lum[yi,xi]-lum[yo,xo])[allowed]
        result.append((np.mean(delta>=22.)>=.65, np.mean(shade>=19.)>=.70))
    opposite=any(result[i][0] and result[i+2][0] for i in range(2))
    return (min(lengths),max(lengths),opposite and sum(s[0] for s in result)>=3,
            any(s[1] for s in result),all(t[0] for t in result))


def _fit_ridge(poly, rect, lum):
    """Use the central ridge and, separately, four predicted hip lines.

    This is optical shape evidence only. Roof rise is not observable from
    two bands of colour in one orthorectified photo.
    """
    corners=np.asarray(rect.exterior.coords[:-1],float)
    if len(corners)!=4:
        return None
    a,b,c,d=corners
    length0,length1=np.linalg.norm(b-a),np.linalg.norm(d-a)
    if min(length0,length1)<10 or max(length0,length1)>240:
        return None
    def sample(xy):
        px=np.floor(xy).astype(int)
        x,y=px[...,0],px[...,1]
        valid=(x>=0)&(x<SIZE)&(y>=0)&(y<SIZE)
        return lum[np.clip(y,0,SIZE-1),np.clip(x,0,SIZE-1)],valid
    def contrast(u,v,l,r):
        xx=a+l[...,None]*u+r[...,None]*v
        inside=contains_xy(poly,xx[...,0],xx[...,1])
        values,valid=sample(xx)
        return values,inside&valid,valid
    def hip_edge(start,end):
        axis=end-start
        distance=np.linalg.norm(axis)
        if distance<5.:
            return False
        axis/=distance
        normal=np.array([-axis[1],axis[0]])
        center=start+axis*(distance*np.linspace(.23,.77,8))[:,None]
        taps=np.stack([center+normal*s for s in (-2.,-1.15,1.15,2.)])
        tone,valid=sample(taps)
        if not (valid&contains_xy(poly,taps[...,0],taps[...,1])).all():
            return False
        delta=tone[:2].mean(0)-tone[2:].mean(0)
        mid=float(np.median(delta))
        return abs(mid)>=12. and (delta*np.sign(mid)>=max(7.,abs(mid)*.45)).sum()>=6
    def trace(axis,across,offset,along_positions,colour,sign):
        # Locate a real signed edge at many offsets along the roof, rather
        # than assuming the tested roof's apparent division is centred.
        width=np.linalg.norm(across)
        step=max(.012,.8/width)
        candidate=np.linspace(.5+offset-.095,.5+offset+.095,21)
        uu,vv=np.meshgrid(along_positions,candidate,indexing='ij')
        left,ok1,_=contrast(axis,across,uu,vv-step)
        right,ok2,_=contrast(axis,across,uu,vv+step)
        score=(left-right)*sign
        score[~(ok1&ok2)]=0
        best=np.argmax(score,axis=1)
        level=score[np.arange(len(best)),best]
        found=level>=max(7.5,.24*colour)
        if found.sum()<.72*len(best):return None
        center=float(np.median(candidate[best[found]]))
        if np.quantile(abs(candidate[best[found]]-center),.75)>max(.032,1.45/width):
            return None
        return center
    choices=[]
    for along,across in ((b-a,d-a),(d-a,b-a)):
        length,width=np.linalg.norm(along),np.linalg.norm(across)
        # Narrow probes test where the ridge lies. Farther probes reject a
        # single painted line, while extending outside tests it is building-local.
        half=min(.14,max(.06,1.55/width))
        shifts=np.array([-.28,-.16,-half,half,.16,.28])
        run=min(width,length)/2
        hip=run/length
        central=np.linspace(max(.23,hip+.045),min(.77,1-hip-.045),11)
        if central[0]>=central[-1] or (central[-1]-central[0])*length<7:
            central=np.linspace(.32,.68,11)
        # Evaluate a small ridge-offset tolerance; off-centre guesses cannot
        # change the observed base footprint or force an unrelated slope.
        for offset in (0.,-.065,.065,-.13,.13,-.19,.19):
            u,v=np.meshgrid(central,.5+offset+shifts,indexing='ij')
            pr,valid,_=contrast(along,across,u,v)
            covered=valid.all(axis=1)
            if covered.sum()<9:
                continue
            pr=pr[covered]
            left,right=np.median(pr[:,:3],1),np.median(pr[:,3:],1)
            delta=left-right
            mid=float(np.median(delta)); sign=np.sign(mid)
            if abs(mid)<17 or (delta*sign>=abs(mid)*.58).mean()<.82:
                continue
            near=(pr[:,2]-pr[:,3])*sign
            if np.median(near)<10 or (near>=6).mean()<.72 or min(np.median(left),np.median(right))<39:
                continue
            # Quiet planes; refuse striped parking lots and textured leaves.
            if max(np.median(np.ptp(pr[:,:3],axis=-1)),np.median(np.ptp(pr[:,3:],axis=-1)))>abs(mid)*.72:
                continue
            outside=np.r_[np.linspace(-.17,-.045,5),np.linspace(1.045,1.17,5)]
            u,v=np.meshgrid(outside,.5+offset+shifts,indexing='ij')
            outer,_,visible=contrast(along,across,u,v)
            clear=(np.median(outer[:,:3],1)-np.median(outer[:,3:],1))*sign
            if any((clear[j:j+5][visible[j:j+5].all(axis=1)]>=abs(mid)*.64).sum()>=3 for j in (0,5)):
                continue
            checks=np.r_[np.linspace(.08,.2,6),np.linspace(.8,.92,6)]
            u,v=np.meshgrid(checks,.5+offset+np.array([-half,half]),indexing='ij')
            ends,valid,_=contrast(along,across,u,v)
            end_delta=(ends[:,0]-ends[:,1])*sign
            persists=all(((end_delta[j:j+6]>=max(8.,abs(mid)*.42))&valid[j:j+6].all(axis=1)).sum()>=4 for j in (0,6))
            dissipates=all(((abs(end_delta[j:j+6])<=max(9.,abs(mid)*.32))&valid[j:j+6].all(axis=1)).sum()>=4 for j in (0,6))
            if persists:
                kind,evidence='gabled','optical-continuous-ridge'
            elif (dissipates and abs(offset)<.01 and length>=width*1.2 and poly.area>=.986*rect.area):
                start=a+along*hip+across*.5; end=a+along*(1-hip)+across*.5
                confirmed=[hip_edge(pt,target) for pt,target in
                           ((a,start),(a+across,start),(a+along,end),(a+along+across,end))]
                if sum(confirmed)<3 or not any(confirmed[:2]) or not any(confirmed[2:]):
                    continue
                kind,evidence='hipped','optical-ridge-and-hips'
            else:
                continue
            # Similar scores in both orientations are ambiguous rather than
            # permission to choose an arbitrary gable.
            score=abs(mid)*.70+float(np.median(near))*.30-abs(offset)*20
            direction=math.degrees(math.atan2(float(along[0]),-float(along[1])))%180
            trace_mid=trace(along,across,offset,central,abs(mid),sign)
            if kind=='gabled' and trace_mid is None:continue
            along_pos=.5 if kind=='hipped' else trace_mid
            direct=np.deg2rad(direction);normal=np.array([np.cos(direct),np.sin(direct)])
            interval=corners@normal
            fraction=float(((a+across*along_pos)@normal-interval.min())/np.ptp(interval))
            if not .22<=fraction<=.78:continue
            choices.append((score,direction,kind,evidence,width,fraction))
    if not choices:
        return None
    choices.sort(reverse=True)
    chosen=choices[0]
    if any(q[0]>=chosen[0]*.82 and abs((q[1]-chosen[1]+90)%180-90)>30 for q in choices[1:]):
        return None
    return chosen[1:]


def _roof_ridge(poly, rect, lum):
    return _fit_ridge(poly,rect,lum) is not None


def optical_roof_shape(poly,image,pitch,height,luminance=None,shortHeight=False):
    if image is None or image.shape!=(SIZE,SIZE,3) or not .045<=pitch<=.86 or not (2.85 if shortHeight else 3.4)<=height<=45.:
        return None
    rect=poly.minimum_rotated_rectangle
    if rect.is_empty or rect.geom_type!='Polygon' or rect.area<=0 or poly.area<.88*rect.area:
        return None
    x0,y0,x1,y1=map(int,poly.bounds)
    if x0<2 or y0<2 or x1>SIZE-3 or y1>SIZE-3:
        return None
    y,x=np.mgrid[y0:y1,x0:x1]+.5
    valid=contains_xy(poly,x,y)
    if valid.sum()<70 or valid.size>22000:
        return None
    rgb=image[y0:y1,x0:x1][valid].astype('f4')
    if ((rgb[:,1]-rgb[:,0]>9)&(rgb[:,1]-rgb[:,2]>9)).mean()>.22:
        return None
    if luminance is None:
        r,g,b=image.astype('f4').transpose(2,0,1)
        luminance=(r+2*g+b)*.25
    result=_fit_ridge(poly,rect,luminance)
    if result is None:
        return None
    direction,kind,evidence,width,fraction=result
    # This is a conservative rise prior, not inferred metric slope. Total
    # building envelope height and surveyed roof geometries stay unchanged.
    rise=min(width*pitch*.17,height*.24,3.8)
    if rise<.46:
        return None
    return dict(kind=kind,direction=round(direction,3),rise=round(float(rise),3),
                method='aerial-ridge-estimate',roofShapeEvidence=evidence,ridgeFraction=round(fraction,4),
                roofRiseEvidence='modelled-from-footprint')

def _cast_shadow(rect, lum, avoid, pitch):
    # Four independent samples along a compact footprint, two look distances
    # and recovery to brighter background. A black field/river or colour
    # edge alone is not a shadow and cannot establish a photo-only building.
    vertices=np.asarray(rect.exterior.coords[:-1],float)
    center=vertices.mean(0)
    for a,b in zip(vertices,np.roll(vertices,-1,axis=0)):
        edge=b-a
        if np.linalg.norm(edge)*pitch<3.8:
            continue
        p=a+edge*np.linspace(.23,.77,7)[:,None]
        outward=(a+b)*.5-center
        outward/=np.linalg.norm(outward)
        ds=np.array([-1.1,.9,1.7,3.0,4.5,6.0])/pitch
        taps=np.floor(p[None,...]+outward*ds[:,None,None]).astype(int)
        if taps.min()<0 or taps.max()>=SIZE or avoid[taps[1:,...,1],taps[1:,...,0]].any():
            continue
        upper,near,second,*far=lum[taps[...,1],taps[...,0]]
        far=np.max(far,axis=0)
        shadow=(upper-near>27)&(upper-second>21)&(far-np.maximum(near,second)>24)&(near<100)
        if shadow.sum()>=5:
            return True
    return False


def _mapped_height(poly, cloud, span, terrain_block):
    # LAS points and nearby low returns share one vertical basis. A published
    # minimum terrain cell and absolute geodetic height are not subtracted.
    if cloud is None:
        return None
    pad=4*SIZE/span
    a,b,c,d=poly.bounds
    a,b=max(0,int(a-pad)),max(0,int(b-pad))
    c,d=min(SIZE,math.ceil(c+pad)),min(SIZE,math.ceil(d+pad))
    if (c-a)*(d-b)>30000:
        return None
    y,x=np.mgrid[b:d,a:c]+.5
    inner=contains_xy(poly.buffer(-.65*SIZE/span),x,y)
    outer=contains_xy(poly.buffer(pad),x,y)&~contains_xy(poly.buffer(.95*SIZE/span),x,y)&~terrain_block[b:d,a:c]
    top=cloud[b:d,a:c,0][inner]; ground=cloud[b:d,a:c,1][outer]
    good,below=np.isfinite(top),np.isfinite(ground)
    if good.sum()<20 or good.mean()<.55 or below.sum()<28 or below.mean()<.35:
        return None
    base=float(np.median(ground[below]))
    if np.quantile(abs(ground[below]-base),.75)>1.2:
        return None
    height=float(np.quantile(top[good],.68)-base)
    if not 2.4<=height<=65 or np.quantile(top[good]-base,.2)<height*.58:
        return None
    return round(height,2)


def _hypothesis(poly, tone, pitch, source_index, kind):
    original = poly.simplify(max(1.65,.55/pitch),preserve_topology=True)
    ring = list(original.exterior.coords)[:-1]
    if not 3<=len(ring)<=24 or not .86<=original.area/poly.area<=1.14:
        return None
    rect = np.asarray(poly.minimum_rotated_rectangle.exterior.coords[:-1])
    if len(rect)!=4:
        return None
    breadth = min(np.linalg.norm(rect-np.roll(rect,-1,axis=0),axis=1))*pitch
    # Only a conservative optical envelope. No claim of measured height/floor count.
    height = float(np.clip(2.9+.205*breadth, 3.4, 8.4))
    return {'ring':[[round(x/SIZE,7),round(y/SIZE,7)] for x,y in ring],
            'tone':'#%02x%02x%02x'%tuple(np.clip(np.rint(tone),0,255).astype(int)),
            'height':round(height,2),'sourceIndex':source_index,'evidence':kind}


def roof_hypotheses(req, pixels, cloud=None):
    if req.get('maskOverflow'):
        return []
    pitch = req['span']/SIZE
    if not .045 <= pitch <= .86:
        return []
    rgb=pixels.astype('f4') if pixels is not None and pixels.shape==(SIZE,SIZE,3) else None
    if rgb is not None:
        r,g,b = rgb.transpose(2,0,1)
        lum = (r+2*g+b)*.25
        vegetation = (g-r>10)&(g-b>10)
    water = _water(req)
    # The known-footprint route preserves the real footprint. Only a shallow
    # illustrative volume is proposed when the aligned image has a roof signal.
    road_block=no_plant({**req,'masks':[]})|water
    terrain_block=no_plant(req)|water if cloud is not None and np.isfinite(cloud[...,1]).any() else None
    answers=[]; received=[]
    for index,ring in enumerate(req.get('footprints',[])[:MAPPED_CAP]):
        poly = _polygon(ring)
        if poly is None or not 10 <= poly.area*pitch*pitch <= 7800:
            continue
        # Independent structure geometry is a stronger prior. Reject mapped
        # transport/water intersections, not light-coloured/low contrast roofs.
        occupied=_shape_mask([poly])
        if occupied.sum()<12 or (occupied&water).any() or (occupied&road_block).sum()>.09*occupied.sum():
            continue
        sample=_polygon_samples(poly,rgb,lum,road_block,pitch) if rgb is not None else None
        strong=False
        if sample is not None:
            tone,center,background,delta,texture=sample
            strong=delta>=17 and (abs(center-background)>=7 or delta>=29) and texture<=42
        if not strong:
            if not req.get('mappedOnlyHeights'):
                continue
            # A verified footprint can use an explicit footprint-only height
            # prior even where photo coverage is incomplete. No wall/roof
            # photography is claimed; any later validated roof takes over.
            tone=None
        if strong:
            item=_hypothesis(poly,tone,pitch,index,'mapped-footprint-optical-roof')
        else:
            rect=np.asarray(poly.minimum_rotated_rectangle.exterior.coords[:-1])
            if len(rect)!=4:
                continue
            breadth=min(np.linalg.norm(rect-np.roll(rect,-1,axis=0),axis=1))*pitch
            item={'height':round(float(np.clip(2.8+breadth*.19,3.4,9.8)),2),
                  'sourceIndex':index,'evidence':'mapped-footprint-height-prior'}
        if item:
            height=_mapped_height(poly,cloud,req['span'],terrain_block) if terrain_block is not None else None
            if height is not None:
                item.update(height=height,heightEvidence='relative-lidar-envelope')
            answers.append(item)
            received.append(poly)
        if len(answers)>=MAPPED_CAP:
            break
    active=req.get('activeOptics') is True
    if rgb is None or req.get('geometryProtected') or not .12<=pitch<=(.85 if active else .73):
        return answers
    avoid = no_plant(req)|water
    shops = _road_context(req,pitch) if req.get('streetContext') else np.zeros((SIZE,SIZE),bool)
    if not shops.any() and not req.get('photoOnly'):
        return answers
    # Contrast segmentation, then topology. Region hues, roof age and colour
    # vary; category masks overlap. Their label is never a type prediction.
    sr = mean_box(r,1)
    sg = mean_box(g,1)
    sb = mean_box(b,1)
    smooth=(sr+2*sg+sb)*.25
    spread=np.maximum.reduce([sr,sg,sb])-np.minimum.reduce([sr,sg,sb])
    ratio=np.minimum.reduce([sr,sg,sb])
    residual=smooth-mean_box(smooth,max(5,min(28,int(6.5/pitch))))
    keep=(smooth>42)&(smooth<253)&~vegetation&~water
    zones = [
        keep&(sr-sb>14)&(sr-sg>7)&(spread>22)&(residual>3),
        keep&(sb-sr>9)&(sb-sg>5)&(sg-sr<23)&(residual>7),
        keep&(spread<31)&(smooth>110)&(residual>11),
        keep&(spread<30)&(ratio>47)&(residual<-7)
    ]
    if active:
        # Lower contrast changes and darker roofs get a second chance at
        # structural validation. This mask itself does not create a house.
        zones.extend([keep&(spread<38)&(abs(residual)>6.5),
                      keep&(abs(residual)>8)&(spread>12)&(g-r<8)&(g-b<8)])
    ranked=[]
    for zone in zones:
        simplified=mean_box(zone,1)>.56
        for idx,(geo,value) in enumerate(shapes(simplified.astype('uint8'),mask=simplified,connectivity=4)):
            if idx>=1800:
                break
            if not value:
                continue
            poly=shape(geo)
            if not poly.is_valid or poly.geom_type!='Polygon' or not (13 if active else 17)<=poly.area*pitch*pitch<=(1180 if active else 820):
                continue
            rect=poly.minimum_rotated_rectangle
            if rect.area<=0 or poly.area<.72*rect.area or len(poly.interiors)>1:
                continue
            mid=rect.centroid
            x,y=int(mid.x),int(mid.y)
            if not 0<=x<SIZE or not 0<=y<SIZE or avoid[y,x]:
                continue
            near=shops[y,x]
            if not near and not req.get('photoOnly'):
                continue
            lo,hi,edges,shadow,all_edges=_edge_support(rect,rgb,lum,avoid,pitch)
            if lo<(2.95 if active else 3.4) or hi>(46 if active else 38) or hi/lo>3.45 or not edges:
                continue
            if not active and (not shadow or not near and (not all_edges or poly.area<.83*rect.area or
                             not _cast_shadow(rect,lum,avoid,pitch))):
                continue
            if active and not near and poly.area<.79*rect.area:
                continue
            l,t,r,b=rect.bounds
            if min(l,t)<max(3.,1.4/pitch) or max(r,b)>SIZE-max(3.,1.4/pitch):
                continue
            # This conservative full-extent test covers junction and waterfront
            # adversarial cases, not just the hypothesis centre.
            x0,y0,x1,y1=math.floor(l),math.floor(t),math.ceil(r),math.ceil(b)
            yy,xx=np.mgrid[y0:y1,x0:x1]+.5
            if (contains_xy(rect,xx,yy)&avoid[y0:y1,x0:x1]).any():
                continue
            sample=_polygon_samples(poly,rgb,lum,avoid,pitch)
            if sample is None:
                continue
            tone,center,background,delta,texture=sample
            if delta<(23 if near else 30 if active else 32) or (abs(center-background)<(8 if active else 10) and delta<35) or texture>30:
                continue
            rank=1
            if active:
                cast=_cast_shadow(rect,lum,avoid,pitch) if shadow else False
                ridge=_roof_ridge(poly,rect,lum)
                # A plausible grouped roof needs at least two independent
                # image/location cues beyond its silhouette. Roads and water
                # remain exclusions, never positive appearance classes.
                if near:
                    if not shadow and not (ridge and all_edges):
                        continue
                elif not ((all_edges and cast) or (all_edges and shadow and delta>=38 and
                       poly.area>.84*rect.area and texture<18 and not poly.interiors) or
                       (ridge and (all_edges or cast))):
                    continue
                rank=2 if cast and all_edges else 1
            ranked.append((rank,float(delta*poly.area/rect.area),poly,rect,tone))
    mapped_count=len(answers)
    for _,_,poly,rect,tone in sorted(ranked,key=lambda v:(-v[0],-v[1])):
        if any(rect.intersects(p) for p in received):
            continue
        item=_hypothesis(poly,tone,pitch,None,'optical-roof-candidate')
        if item:
            answers.append(item)
            received.append(rect)
        if len(answers)-mapped_count>=(ACTIVE_PHOTO_CAP if active else PHOTO_CAP):
            break
    return answers
