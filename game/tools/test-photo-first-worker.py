"""Worker must never promote map tags or a lone photo into a solid."""
import json
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest

import numpy as np
import rasterio
from rpc_faces import bind

p=Path(__file__).parent
photo=runpy.run_path(str(p/'test-roof-optics.py'))
f=runpy.run_path(str(p/'test-rpc-faces.py'))

POLICY='photo-first-v1'


def worker(folder,request):
    q=folder/'fit.json'
    q.write_text(json.dumps(request))
    return json.loads(subprocess.check_output([sys.executable,'-B',str(p/'surface-fit.py'),str(q),
                                              str(folder/'cloud-grid')]))


def chips(folder,image):
    for j in range(4):
        y,x=divmod(j,2)
        k=image[y*256:(y+1)*256,x*256:(x+1)*256]
        with rasterio.open(folder/f'{j}.jpg','w',driver='JPEG',width=256,height=256,count=3,dtype='uint8',quality=96) as ds:
            ds.write(k.transpose(2,0,1))

class PhotoFirst(unittest.TestCase):
    def test_tags_photo_and_footprint_are_not_geometry(self):
        ring,image=photo['fixture'](0,'gabled')
        ring=(ring/512).tolist()
        req={'x':65536,'y':65536,'span':512*.24,'photo':True,'optical':True,'estimate':True,
             'photoOnly':True,'mappedOnlyHeights':True,'footprints':[ring],
             'mapped':[{'triangles':[0,1,2,0,2,3]}],
             'rows':[{'ring':ring,'height':9.45,'floors':3,'heightInferred':True,'flat':True,
                      'facadeColor':'#fcfcfc','roofColor':'#998877'}]}
        with tempfile.TemporaryDirectory() as tmp:
            d=Path(tmp);chips(d,image)
            old=worker(d,req)
            self.assertTrue(old['hypotheses'])
            self.assertTrue(old['atlas'])
            reply=worker(d,{**req,'evidencePolicy':POLICY})
            self.assertEqual(reply['evidencePolicy'],POLICY)
            self.assertEqual(reply['hypotheses'],[])
            self.assertEqual(reply['rows'],[{}])
            self.assertFalse(reply['atlas'])
            self.assertEqual(reply['rpcWalls'],0)
            self.assertEqual(reply['rpcRoofs'],0)
    def test_lidar_can_support_shape_but_optical_color_alone_cannot(self):
        ring,img=photo['fixture'](0,'gabled')
        row={'ring':(ring/512).tolist(),'height':9.,'flat':True}
        cloud=np.full((512,512,6),np.nan,'f4')
        real=photo['fit'](row,img,cloud,512*.24,detail=True,allow_optical_shape=False)
        self.assertNotIn('kind',real)
        self.assertIn('tone',real)
        cloud[:,:,0]=27.+2.5*(1.-abs(photo['Y']-225)/19.)
        real=photo['fit'](row,img,cloud,512*.24,detail=True,allow_optical_shape=False)
        self.assertEqual(real['method'],'lidar-fit')
        self.assertAlmostEqual(real['rise'],2.5,places=2)
    def test_calibrated_photo_keeps_true_bindings_not_guessed_shell(self):
        model=[f['building']()]
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)
            request,cameras=f['fixture'](path,model,cams=f['CAM'])
            elev=f['reference_height'](model)
            good=[{}]
            request['evidencePolicy']=POLICY
            counts=bind(request,good,elev,cameras,path)
            self.assertGreater(counts[0],0)
            self.assertEqual(counts[1],1)
            request['rows'][0].update(heightInferred=True,mappedFootprint=True,floors=4)
            rejected=[{}]
            self.assertEqual(bind(request,rejected,elev,cameras,path),(0,0))
            self.assertNotIn('rpcWalls',rejected[0])
            self.assertNotIn('inferredHeight',rejected[0])
    def test_registered_facade_keeps_priority(self):
        model=[f['building']()]
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)
            req,cams=f['fixture'](path,model,cams=f['CAM'][:2])
            req['evidencePolicy']=POLICY
            req['rows'][0]['registered']=[3]
            fit=[{}]
            self.assertEqual(bind(req,fit,f['reference_height'](model),cams,path)[1],1)
            self.assertIsNone((fit[0].get('rpcWalls') or [None]*4)[3])

if __name__=='__main__':unittest.main()
