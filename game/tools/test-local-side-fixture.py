
"""Independently ray-render a front wall and terrain for low oblique photos."""
from pathlib import Path
import hashlib
import json
import runpy
import sys
import cv2

def create(root,wide=False):
    known=runpy.run_path(str(Path(__file__).with_name('test-capture-mesh.py')))
    fixture=known['fixture']
    origins=[[-2.,-13.,2.4],[-1.25,-13.,2.4],[-2.,-12.,3.5],[-1.25,-12.,3.5]]
    if wide:
        origins=[[-2.+side*.75+(j%4)*.022,-13.+(j//4)*.028,2.4+(j%3)*.017] for side in range(2) for j in range(20)]
        origins += [[-2.+side*.75,-12.+j*.022,4.9+j*.032] for side in range(2) for j in range(4)]
    source,imgs,span=fixture(camera_origins=origins)
    anchors=[[.5+x/span,.5-y/span,40.] for x in (-5,0,5) for y in(-5,-1,2.2,4.6)]
    for i,(v,im) in enumerate(zip(source['origins'],imgs)):
        f=root/f'side-{i}.png'
        cv2.imwrite(str(f),im[...,::-1])
        v.update(file=f.name,captureDate='2026-06-10',sha256=hashlib.sha256(f.read_bytes()).hexdigest())
    d={k:source[k] for k in ('schema','patch','imageSize')}
    d.update(views=source['origins'],datum='WGS84-ellipsoid',rightsConfirmed=True,derivativesAllowed=True,framing='image-crop-v1',
             noncommercial=False,source='Known local-pose simulated photos',license='Fixture self authored',anchorAuthority='independent-survey',poseErrorM=.08,groundAnchors=anchors)
    (root/'17-65536-65536.json').write_text(json.dumps(d),encoding='utf-8')

if __name__=='__main__':
    root=Path(sys.argv[1]);root.mkdir(parents=True,exist_ok=True);create(root,len(sys.argv)>2)
