"""Physical ordinary aerial cameras: common coordinates, dates and roof changes."""
import importlib.util
import hashlib
import json
from pathlib import Path
import sys
import cv2
import numpy as np
spec=importlib.util.spec_from_file_location('raw',Path(__file__).with_name('capture-reconstruct.py'))
capture=importlib.util.module_from_spec(spec);spec.loader.exec_module(capture)

def create(folder, scenario='coordinates'):
    n,F,alt=1104,1340.,155.
    p={'z':17,'x':65536,'y':65536}
    c=capture.patch_to_ecef(.5,.5,50.,p)
    up=capture.patch_to_ecef(.5,.5,51.,p)-c;up/=np.linalg.norm(up)
    east=capture.patch_to_ecef(.5001,.5,50.,p)-c;east-=up*np.dot(up,east);east/=np.linalg.norm(east)
    south=np.cross(-up,east)
    axes=np.stack((east,south,-up),axis=1)
    k=np.array([[F,0.,(n-1)*.5],[0.,F,(n-1)*.5],[0.,0.,1.]])
    j,i=np.indices((n,n),dtype='f4');x=(i-k[0,2])/F;y=(j-k[1,2])/F
    rng=np.random.default_rng(1983)
    fine=rng.integers(40,210,(512,512,3),'u1')
    tex=cv2.resize(fine,(1700,1700),interpolation=cv2.INTER_CUBIC)
    cameras=[]
    views=[(0.,0.,'2026-01-02'),(-12.,-1.,'2023-06-10'),(2.,-12.,'2018-08-15')]
    if scenario in ('wide20','wide32'):
        # Seed a correctly overlapping new same-day stereo pair, plus 18
        # independent poses from older years (same geographic patch).
        views=[(0.,0.,'2026-01-02'),(-12.,-1.,'2026-01-02')]+[(float(a*6),float(b*6),f'{2001+i:04d}-08-15')
              for i,(a,b) in enumerate((a,b) for a in range(-2,3) for b in range(-2,3) if a and b or a==0 and abs(b)==2)]
        assert len(views)==20
    if scenario=='wide32':
        # 12 additional calibrated rays, sampled at other positions from the
        # proven overlapping twenty, not copies or synthetic duplicate poses.
        views += [(9.+a*6.,9.+b*6.,f'{1980+i:04d}-08-15')
                  for i,(a,b) in enumerate((a,b) for a in range(-2,2) for b in range(-2,1))]
        assert len(views)==32
    for idx,(ox,oy,date) in enumerate(views):
        if scenario=='two-only' and idx==2:break
        ex=x*alt+ox;ey=y*alt+oy;tone=np.zeros((n,n),bool)
        for m,(a,b,u,v,h) in enumerate([(-22,-5,-20,-6,5.),(8,22,-14,0,9.),(-14,-4,8,17,3.5),(11,17,10,16,2.8)]):
            if scenario=='moved' and idx>0 and m==1:
                a+=4.;b+=4.;h+=3.
            zx=x*(alt-h)+ox;zy=y*(alt-h)+oy
            mask=(zx>=a)&(zx<=b)&(zy>=u)&(zy<=v)
            ex=np.where(mask,zx,ex);ey=np.where(mask,zy,ey)
            if m==0:tone|=mask
        rgb=cv2.remap(tex,(ex*12+850).astype('f4'),(ey*12+850).astype('f4'),cv2.INTER_LINEAR)
        # Paint and exposure are different, but are not geometric rejection
        # criteria. The same roof texture supplies local contrast/bearings.
        if idx!=0:
            changed=rgb[tone].astype('f4')*.61+np.array([35.+idx%5*3,44.,57.])
            rgb[tone]=np.clip(changed,0,255).astype('u1')
        name=f'camera-{idx}.png';f=folder/name;cv2.imwrite(str(f),rgb[:,:,::-1])
        cameras.append(dict(K=k.tolist(),cameraToECEF=axes.tolist(),distortion=[0]*5,centerECEF=(c+ox*east+oy*south+alt*up).tolist(),
          captureDate=date,file=name,sha256=hashlib.sha256(f.read_bytes()).hexdigest()))
    d=dict(schema=2,patch=p,datum='WGS84-ellipsoid',rightsConfirmed=True,derivativesAllowed=True,noncommercial=False,
      source='Known independent original fixture',license='Fixture self authored',framing='image-crop-v1',imageSize=[n,n],poseErrorM=.08,
      anchorAuthority='independent-survey',groundAnchors=[[x,y,50.] for x in (.349,.5,.651) for y in (.349,.5,.651)],
      depthRangeM=[138.,159.],views=cameras)
    (folder/'17-65536-65536.json').write_text(json.dumps(d),encoding='utf8')

if __name__=='__main__':
    d=Path(sys.argv[1]);d.mkdir(parents=True,exist_ok=True)
    create(d,sys.argv[2] if len(sys.argv)>2 else 'coordinates')
