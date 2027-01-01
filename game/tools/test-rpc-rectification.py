"""Dense single-view holdouts for bounded stretched wall textures."""
from pathlib import Path
import json
import runpy
import tempfile
import sys
import unittest
from unittest.mock import patch

import numpy as np
import rasterio

from rpc_faces import bind
from satellite_rpc import load_views

f=runpy.run_path(str(Path(__file__).with_name('test-rpc-single.py')))
BASE=f['BASE']
TINT=f['TINT']
building,fixture,update=f['building'],f['fixture'],f['use']


class Rectification(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.folder=Path(self.tmp.name)
        self.boxes=[building((x,y,x+.08,y+.072),h) for x,y,h in
            [(.22,.25,8),(.35,.25,10),(.48,.25,12),(.61,.25,11),
             (.22,.43,14),(.35,.43,12),(.48,.43,9),(.61,.43,12)]]
    def tearDown(self):
        self.tmp.cleanup()
    def prepare(self,cam):
        req,_=fixture(self.folder,self.boxes,cams=(cam,))
        manifest=self.folder/'17-65536-65536.json'
        d=json.loads(manifest.read_text('utf-8'))
        d['groundEllipsoidM']=BASE
        req['views']=update(manifest,d)
        cameras=[]
        heights,*_=load_views(req,self.folder,cameras)
        return req,heights,cameras
    def build(self,req,heights,cameras):
        rows=[{} for _ in req['rows']]
        counts=bind(req,rows,heights,cameras,self.folder)
        return rows,counts
    def test_adjacent_weak_faces_increase_coverage_without_repainting_strong_faces(self):
        req,heights,cameras=self.prepare((2.4,.80))
        with patch('rpc_faces.partial_rectification',return_value=None):
            before,old=self.build(req,heights,cameras)
        with rasterio.open(self.folder/'rpc-faces.png') as ds:
            prior=ds.read()
        after,new=self.build(req,heights,cameras)
        self.assertEqual((old,new),((8,8),(16,8)))
        with rasterio.open(self.folder/'rpc-faces.png') as ds:
            atlas=ds.read()
        for i,(a,b) in enumerate(zip(before,after)):
            self.assertEqual(a['rpcWalls'][3],b['rpcWalls'][3])
            self.assertEqual(a['rpcRoof'],b['rpcRoof'])
            for slot in (a['rpcRoof']['slot'],a['rpcWalls'][3]['slot']):
                x,y=slot%16*64,slot//16*64
                self.assertTrue(np.array_equal(prior[:,y:y+64,x:x+64],atlas[:,y:y+64,x:x+64]))
            self.assertIsNone(b['rpcWalls'][1])
            self.assertIsNone(b['rpcWalls'][2])
            weak=b['rpcWalls'][0]
            self.assertEqual(weak['rectification'],'calibrated-partial-v1')
            self.assertEqual((weak['viewMask'],weak['views'],weak['relief']),(1,1,0.))
            self.assertGreaterEqual(weak['coverage'],.28)
            self.assertGreaterEqual(weak['projectiveStretch'],4.8)
            self.assertLessEqual(weak['projectiveStretch'],7.5)
            # The independently traced first building is rich red; its
            # neighbors are distinct shades. Make sure no neighboring roof,
            # opposite face, or unrelated fallback RGB leaks into observed cells.
            s=weak['slot'];x,y=s%16*64,y_index(s)
            expected=TINT[0] if i==0 else .65*TINT[0]+.35*np.asarray([190,140,124])
            rgb=atlas[:3,y+2:y+62,x+2:x+62].transpose(1,2,0)
            support=int(weak['mask'],16);cells=[]
            for j in range(8):
                for k in range(8):
                    if support&(1<<(8*j+k)):
                        cells.append(rgb[j*60//8:(j+1)*60//8,k*60//8:(k+1)*60//8].reshape(-1,3))
            measured=np.median(np.concatenate(cells),axis=0)
            self.assertLess(float(abs(measured-expected).mean()),19)
    def test_poor_near_nadir_and_extreme_stretch_cannot_color_a_wall(self):
        for cam in ((.20,.20),(.5,.5)):
            req,heights,cameras=self.prepare(cam)
            after,new=self.build(req,heights,cameras)
            self.assertEqual(new,(0,8))
            self.assertFalse(any('rpcWalls' in b for b in after))
    def test_consensus_ground_only_applies_inside_its_supported_area(self):
        req,heights,cameras=self.prepare((2.4,.80))
        cameras[2].update(groundMethod='roof-consensus',center=[.26,.286],radiusM=18.)
        after,new=self.build(req,heights,cameras)
        self.assertEqual(new,(2,1))
        self.assertEqual(after[0]['rpcRoof']['groundMethod'],'roof-consensus')
        self.assertEqual(after[0]['rpcWalls'][0]['groundMethod'],'roof-consensus')
        self.assertTrue(all(not hit for hit in after[1:]))

def y_index(slot):
    return slot//16*64

if __name__=='__main__':
    if len(sys.argv)==4 and sys.argv[1]=='--fixture':
        path=Path(sys.argv[2]); path.mkdir(parents=True,exist_ok=True)
        case=Rectification(); case.folder=path; case.setUp()
        case.folder=path
        if sys.argv[3]=='dense':
            cam=(2.4,.80)
            rows=case.boxes
        else:
            cam=(4.4,1.9)
            anchor_fixture=runpy.run_path(str(Path(__file__).with_name('test-rpc-anchor.py')))
            rows=anchor_fixture['boxes']()
        request,_=fixture(path,rows,cams=(cam,))
        data=json.loads((path/'17-65536-65536.json').read_text('utf8'))
        if sys.argv[3]=='dense':data['groundEllipsoidM']=BASE
        update(path/'17-65536-65536.json',data)
        (path/'rows.json').write_text(json.dumps(request['rows']))
        case.tearDown()
    else:
        unittest.main()
