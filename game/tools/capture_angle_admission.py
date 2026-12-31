"""Geometric observability of a calibrated ORIGINAL photo pair, not depth inference.

A known 3-D anchor fixes the local tangent. The difference of the two upward
rays' horizontal slopes gives the putative shift of a 1 m tall object on that
tangent. At ordinary viewing angles require one pixel per 3 m. A weaker but
observable pair may enter a strict reciprocal subpixel and independent-ground
route. A pose or a view angle alone is never sufficient.
"""
import math
import re
from datetime import date

import cv2
import numpy as np


def _unit(x):
    length = np.linalg.norm(x)
    if not np.isfinite(length) or length < 1.e-9:
        raise ValueError('undefined view direction')
    return x / length


def ortho_relief_screening(angles, gsd_m, reference_relief_m=3.):
    """Potential change before orthorectification, NOT a stereo disparity."""
    if not math.isfinite(gsd_m) or gsd_m <= 0 or not 0 < reference_relief_m <= 10000 or not 2 <= len(angles) <= 8:
        raise ValueError('observation scale')
    slopes=[]
    for zen, az in angles:
        if not 0 <= zen < 85 or not 0 <= az < 360:
            raise ValueError('observation angle')
        z,a=map(math.radians,(zen,az))
        slopes.append(math.tan(z)*np.array([math.sin(a),math.cos(a)]))
    max_factor=float(max(np.linalg.norm(a-b) for i,a in enumerate(slopes) for b in slopes[i+1:]))
    return {'referenceReliefM':reference_relief_m,
            'potentialUnrectifiedShiftPx':max_factor*reference_relief_m/gsd_m,
            'supportsMetricGeometry':False}


def _capture_date(d):
    if not isinstance(d,str) or not re.fullmatch(r'\d{4}-\d{2}-\d{2}',d):
        raise ValueError('invalid camera epoch')
    return date.fromisoformat(d)


def _policy(doc):
    if not (doc.get('rightsConfirmed') is True and doc.get('derivativesAllowed') is True and
            doc.get('anchorAuthority')=='independent-survey' and doc.get('framing')=='image-crop-v1'):
        raise ValueError('angle proof requires rights-cleared original exposures and independent control')
    kinds=' '.join(str(doc.get(k,'')) for k in ('source','sourceURL','productType','geometryType')).lower()
    if re.search(r'ortho\w*|mosaic|blue[ _-]?marble|s2cloudless|eoxcloudless|\bl[12][ca]\b|sentinel[^\n]*(?:msil2a|msil1c)|swissimage',kinds):
        raise ValueError('orthorectified map products cannot establish an original camera pair')
    c1,c2=doc['left'],doc['right']
    hashes=(c1.get('sha256'),c2.get('sha256'))
    if any(not isinstance(x,str) or not re.fullmatch(r'[a-f0-9]{64}',x) for x in hashes) or hashes[0]==hashes[1]:
        raise ValueError('independent image bytes are required')
    d1,d2=c1.get('captureDate'),c2.get('captureDate')
    if d1 is not None or d2 is not None or doc.get('temporalCandidate') is True:
        old,new=_capture_date(d2),_capture_date(d1)
        if new!=old and (doc.get('temporalCandidate') is not True or new<=old):
            raise ValueError('different acquisition epochs require a validated temporal candidate with newest reference')
        if doc.get('temporalCandidate') is True and new<=old:
            raise ValueError('temporal candidate requires an independent older epoch')


def _project(cam, points):
    k,d,r,o=cam
    xyz=(points-o)@r
    if np.any(xyz[:,2] <= .2):
        raise ValueError('ground point behind a camera')
    return cv2.projectPoints(xyz,np.zeros(3),np.zeros(3),k,d)[0].reshape(-1,2)


def cropped_pair_angle_proof(doc, first, second, patch_to_ecef):
    _policy(doc)
    w,h=doc['imageSize']
    windows=doc.get('nativeWindows',[(0,0,w,h)]*2)
    a=np.asarray(doc.get('groundAnchors'),dtype=np.float64)
    if a.ndim!=2 or a.shape[1]!=3 or not 4<=len(a)<=12 or not np.isfinite(a).all() or np.any(a[:,:2]<0) or np.any(a[:,:2]>1):
        raise ValueError('invalid independent anchors for angle proof')
    distances=[]; pixels=[]; overlaps=[]; side=[]
    patch=doc['patch']
    for u,v,z in a:
        p=patch_to_ecef(u,v,z,patch)
        up=_unit(patch_to_ecef(u,v,z+1.,patch)-p)
        r1=_unit(first[3]-p);r2=_unit(second[3]-p)
        w1,w2=float(r1@up),float(r2@up)
        if min(w1,w2)<.32:
            # Ground-level viewing cannot divide by a near-zero vertical
            # component. Measure sensitivity along the pair's mean viewing
            # ray instead, using the physical camera projections of a 1m step.
            if min(w1,w2)<-.05:continue
            theta=math.degrees(math.atan2(float(np.linalg.norm(np.cross(r1,r2))),float(r1@r2)))
            if not .65<=theta<=70.:continue
            direction=_unit(r1+r2)
            tangent=_unit(np.cross(np.cross(direction,up),direction))
            try:
                pr=[_project(cam,np.stack((p,p+direction*.5,p-direction*.5,p+tangent*.5,p-tangent*.5))) for cam in (first,second)]
            except (ValueError,cv2.error):continue
            if any(not(np.isfinite(xy).all() and np.all(xy>=[box[0]+6,box[1]+6]) and np.all(xy<[box[2]-6,box[3]-6]))
                   for xy,box in zip(pr,windows)):continue
            signal=min(float(np.linalg.norm(x[1]-x[2])) for x in pr)
            scale=[float(np.linalg.norm(x[3]-x[4])) for x in pr]
            if signal<.35 or min(scale)<1.5 or max(scale)>4.*min(scale):continue
            side.append((u,v,theta,signal))
        if min(w1,w2)<.2:continue
        shift=r1/w1-r2/w2
        slope=float(np.linalg.norm(shift))
        theta=math.degrees(math.atan2(float(np.linalg.norm(np.cross(r1,r2))),float(r1@r2)))
        if theta<.24 or slope<.0042:continue
        tangent=shift/slope
        try: xy1,xy2=(_project(cam,np.stack((p,p+tangent*.5,p-tangent*.5))) for cam in (first,second))
        except (ValueError,cv2.error):continue
        if any(not (np.isfinite(xy).all() and np.all(xy>=[box[0]+6,box[1]+6]) and np.all(xy<[box[2]-6,box[3]-6]))
               for xy,box in zip((xy1,xy2),windows)):
            continue
        signal=slope*min(float(np.linalg.norm(xy[-1]-xy[1])) for xy in (xy1,xy2))
        overlaps.append([u,v]);distances.append(theta);pixels.append(signal)
    # Side-facing, independently checked controls can cluster in a street
    # zone instead of spanning most of the aerial tile. Non-collinear
    # physical ground fixes, optical scale, depth and image holdout remain.
    if len(side)>=4:
        a=np.asarray(side)
        delta=a[:,:2]-a[:,:2].mean(axis=0)
        sig=np.linalg.svd(delta,compute_uv=False)
        if sig[-1]>=.014 and sig[0]>=.037:
            return {'angleSupportAnchors':len(side),'raySeparationMedianDeg':round(float(np.median(a[:,2])),4),
                    'reliefSignalPxPerMP25':round(float(np.quantile(a[:,3],.25)),5),'angleTier':'local-side'}
    if len(overlaps)<4 or np.min(np.ptp(overlaps,axis=0))<.27:
        raise ValueError('independent anchors lack overlap with convergent camera rays')
    min_px_per_m=float(np.quantile(pixels,.25))
    angle=float(np.median(distances))
    fine=angle<1. or min_px_per_m<1./3.
    # Only the same dated camera exposures may enter the lower confidence
    # search. The actual image matcher must still show the signal.
    if fine and (min_px_per_m<.125 or not doc['left'].get('captureDate') or not doc['right'].get('captureDate')):
        raise ValueError('camera rays cannot resolve relief at the actual pixel scale')
    return {'angleSupportAnchors':len(overlaps),'raySeparationMedianDeg':round(angle,4),
            'reliefSignalPxPerMP25':round(min_px_per_m,5),'angleTier':'reciprocal-subpixel' if fine else 'ordinary'}
