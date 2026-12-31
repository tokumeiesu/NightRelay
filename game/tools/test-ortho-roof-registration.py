"""Orthophoto registration moves UV, not the independently known building."""
import json
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest

import numpy as np
import rasterio
from ortho_roof_registration import align,context

root=Path(__file__).parent
fit=runpy.run_path(str(root/'surface-fit.py'))['fit']
y,x=np.mgrid[:512,:512]+.5
SPAN=128.
BASE=np.asarray([75,117,104],dtype='u1')
ROOF=np.asarray([172,85,55],dtype='u1')

def picture(ring,dx,dy):
    image=np.empty((512,512,3),'u1');image[:]=BASE
    l,b=np.asarray(ring[0])*512+[dx,dy];r,t=np.asarray(ring[2])*512+[dx,dy]
    image[(x>l)&(x<r)&(y>b)&(y<t)]=ROOF
    return image

class OrthoRegistration(unittest.TestCase):
    def setUp(self):
        self.ring=[[.30,.37],[.347,.37],[.347,.423],[.30,.423]]
    def test_known_shift_and_rgb_recovery(self):
        im=picture(self.ring,12,-6)
        support=context({'span':SPAN,'masks':[self.ring]})
        record=align(self.ring,im,SPAN,support)
        self.assertIsNotNone(record)
        self.assertEqual(record['orthoRoofEdgeCount'],4)
        h=np.asarray(record['orthoRoofOffset'])*512
        self.assertLess(float(np.linalg.norm(h-[12,-6])),2.8)
        cloud=np.full((512,512,6),np.nan,'f4')
        row={'ring':self.ring,'height':8.,'flat':True}
        prior=fit(row,im,cloud,SPAN,detail=True)
        new=fit(row,im,cloud,SPAN,detail=True,roof_registration=record)
        self.assertNotEqual(prior['tone'],'#ac5537')
        self.assertEqual(new['tone'],'#ac5537')
        self.assertEqual(row,{'ring':self.ring,'height':8.,'flat':True})
        self.assertNotIn('height',new)
    def test_no_shift_when_perimeter_already_matches_or_border_grazes(self):
        self.assertIsNone(align(self.ring,picture(self.ring,0,0),SPAN))
        edge=np.asarray(self.ring);edge[:,0]-=.28;edge=edge.tolist()
        self.assertIsNone(align(edge,picture(edge,7,0),SPAN))
        self.assertIsNone(align(self.ring,picture(self.ring,22,0),SPAN))
    def test_neighbor_roof_and_vegetation_cannot_supply_pixels(self):
        im=picture(self.ring,11,-5)
        neighbor=(np.asarray(self.ring)+np.array([11.,-5.])/512).tolist()
        protection=context({'span':SPAN,'masks':[self.ring,neighbor]})
        self.assertIsNone(align(self.ring,im,SPAN,protection))
        vegetation=im.copy()
        vegetation[np.all(im==ROOF,axis=2)]=[35,155,62]
        self.assertIsNone(align(self.ring,vegetation,SPAN))
    def test_actual_python_worker_emits_only_photo_registration(self):
        im=picture(self.ring,11,-5)
        row={'ring':self.ring,'height':8.,'flat':True}
        req={'x':112807,'y':52863,'span':SPAN,'photo':True,'rows':[row],'estimate':True,'masks':[self.ring]}
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)
            for j in range(4):
                rr,cc=divmod(j,2)
                with rasterio.open(p/f'{j}.jpg','w',driver='JPEG',width=256,height=256,count=3,dtype='uint8',quality=95) as ds:
                    ds.write(im[rr*256:(rr+1)*256,cc*256:(cc+1)*256].transpose(2,0,1))
            q=p/'fit.json';q.write_text(json.dumps(req))
            args=[sys.executable,'-B',str(root/'surface-fit.py'),str(q),str(p/'cloud-grid')]
            reply=json.loads(subprocess.check_output(args))
            self.assertTrue(reply['complete'])
            self.assertEqual(reply['orthoRoofAligned'],1)
            self.assertIn('orthoRoofOffset',reply['rows'][0])
            self.assertNotIn('rpcWalls',reply['rows'][0])
            req['roofProtected']=True;q.write_text(json.dumps(req))
            reply=json.loads(subprocess.check_output(args))
            self.assertEqual(reply['orthoRoofAligned'],0)

if __name__=='__main__':unittest.main()
