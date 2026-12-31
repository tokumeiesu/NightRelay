"""Ground-tied single photography: native oblique fixtures with held-out geometry."""
import json
from pathlib import Path
import runpy
import sys
import tempfile
import unittest

import numpy as np
import rasterio
from rpc_faces import bind
from rpc_single import restrained_stretch
from satellite_rpc import load_views, RPCRejected

f=runpy.run_path(str(Path(__file__).with_name('test-rpc-faces.py')))
BASE=f['BASE'];CAM=f['CAM'];TINT=f['TINT']
building,fixture,sha=f['building'],f['fixture'],f['sha']


def use(manifest,req):
    manifest.write_text(json.dumps(req))
    return sha(manifest)


class SingleRPC(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.p=Path(self.temp.name)
    def tearDown(self):
        self.temp.cleanup()
    def setup_case(self, cam=CAM[1], **opts):
        boxes=[building()]
        req,_=fixture(self.p,boxes,cams=(cam,),**opts)
        manifest=self.p/'17-65536-65536.json'
        data=json.loads(manifest.read_text())
        data['groundEllipsoidM']=BASE
        req['views']=use(manifest,data)
        return req,manifest,data
    def check(self,req):
        cameras=[]
        elev,support,rgb,source=load_views(req,self.p,cameras)
        self.assertEqual(support,0)
        self.assertIsNone(rgb)
        self.assertTrue(np.isnan(elev).all())
        self.assertTrue(source.endswith(' / RPC single-view (ground-tied)'))
        self.assertEqual(cameras[2],{'ground':BASE})
        results=[{} for _ in req['rows']]
        counts=bind(req,results,elev,cameras,self.p)
        return results,counts
    def test_only_visible_wall_is_preserved(self):
        req,*_=self.setup_case()
        results,counts=self.check(req)
        self.assertGreaterEqual(counts[0],1)
        self.assertEqual(counts[1],1)
        observed=results[0]
        self.assertIsNone(observed['rpcWalls'][1])
        self.assertIsNone(observed['rpcWalls'][2])
        west=observed['rpcWalls'][3]
        self.assertEqual(west['views'],1)
        self.assertEqual(west['groundEllipsoidM'],BASE)
        self.assertEqual(west['relief'],0)
        with rasterio.open(self.p/'rpc-faces.png') as src:
            atlas=src.read().transpose(1,2,0)
        for edge,entry in [(3,west),(4,observed['rpcRoof'])]:
            x,y=entry['slot']%16*64,entry['slot']//16*64
            tone=np.median(atlas[y+13:y+51,x+13:x+51,:3],axis=(0,1))
            self.assertLess(float(abs(tone-TINT[edge]).mean()),19.)
    def with_mask(self,req,manifest,data,style):
        path=self.p/'labels.tif'
        entry=data['views'][0]
        with rasterio.open(self.p/entry['file']) as src:
            rgb=src.read().transpose(1,2,0).astype(float)
        rows,cols=rgb.shape[:2]
        colors=np.r_[TINT,[[112,118,110]]].astype(float)
        c=colors-colors.mean(1,keepdims=True)
        d=rgb-rgb.mean(2,keepdims=True)
        nearest=np.argmin(np.sum((d[:,:,None,:]-c)**2,axis=-1),axis=-1)
        labels=np.choose(nearest,[2,2,2,2,1,3]).astype('u1')
        conf=np.full_like(labels,240)
        if style=='wall-veto':labels[labels==2]=1
        if style=='all-wall':labels.fill(2)
        if style=='weak-veto':
            labels[labels==2]=1
            conf.fill(32)
        if style=='bad-label':
            labels[100,100]=7
        if style=='bad-grid':
            labels,conf=labels[:-1],conf[:-1]
        with rasterio.open(path,'w',driver='GTiff',dtype='uint8',count=2,width=cols,height=len(labels)) as dst:
            dst.write(np.asarray([labels,conf]))
        entry['surfaceMask']={'file':path.name,'sha256':sha(path),'imageSha256':entry['sha256'],'domain':'rpc-native-rgb-v1'}
        req['views']=use(manifest,data)
        return entry['surfaceMask']
    def test_semantics_veto_roof_wall_confusion_without_changing_rgb(self):
        req,manifest,data=self.setup_case()
        baseline,_=self.check(req)
        with rasterio.open(self.p/'rpc-faces.png') as src:
            old=src.read().copy()
        self.with_mask(req,manifest,data,'ok')
        row,counts=self.check(req)
        slot=row[0]['rpcWalls'][3]['slot']
        self.assertEqual(counts[1],1)
        self.assertGreater(row[0]['rpcWalls'][3]['semanticPixels'],1500)
        self.assertGreater(row[0]['rpcRoof']['semanticPixels'],1500)
        self.assertEqual(baseline[0]['rpcWalls'][3]['slot'],slot)
        x,y=slot%16*64,slot//16*64
        with rasterio.open(self.p/'rpc-faces.png') as src:
            new=src.read()
        self.assertTrue(np.array_equal(old[:3,y+16:y+46,x+16:x+46],new[:3,y+16:y+46,x+16:x+46]))
        self.with_mask(req,manifest,data,'wall-veto')
        row,counts=self.check(req)
        self.assertEqual(counts,(0,1))
        self.assertNotIn('rpcWalls',row[0])
        self.with_mask(req,manifest,data,'weak-veto')
        row,counts=self.check(req)
        self.assertGreater(counts[0],0)
        self.assertEqual(row[0]['rpcWalls'][3]['semanticPixels'],0)
    def test_labels_cannot_authorize_nadir_wall(self):
        req,manifest,data=self.setup_case(cam=(0.,0.))
        self.with_mask(req,manifest,data,'all-wall')
        _,counts=self.check(req)
        self.assertEqual(counts,(0,0))
    def test_malformed_unpaired_surface_metadata_is_rejected(self):
        req,manifest,data=self.setup_case()
        for kind in ('bad-label','bad-grid','bad-hash','foreign-rgb'):
            meta=self.with_mask(req,manifest,data,kind)
            if kind=='bad-hash':meta['sha256']='0'*64
            if kind=='foreign-rgb':meta['imageSha256']='1'*64
            req['views']=use(manifest,data)
            with self.assertRaisesRegex(RPCRejected,'surface mask'):
                load_views(req,self.p,[])
    def test_projective_stretch_limit_is_local(self):
        v,u=np.mgrid[:16,:16].astype(float)
        xyz=np.dstack((u/256,v/256,np.zeros_like(u)))
        px=np.dstack((u*2,v*2))
        self.assertTrue(restrained_stretch(xyz,px,256).all())
        px=np.dstack((u*2,v*.2))
        self.assertFalse(restrained_stretch(xyz,px,256).any())
        px=np.dstack((u*2,v*np.where(u<8,2.,.12)))
        keep=restrained_stretch(xyz,px,256)
        self.assertTrue(keep[:,:7].all())
        self.assertFalse(keep[:,9:].any())
    def test_nadir_never_projects_roof_color_as_wall(self):
        req,*_=self.setup_case(cam=(0.,0.))
        results,counts=self.check(req)
        self.assertEqual(counts,(0,1))
        self.assertNotIn('rpcWalls',results[0])
    def test_missing_ground_tie_stays_unresolved_and_cannot_project(self):
        req,manifest,data=self.setup_case()
        del data['groundEllipsoidM']
        req['views']=use(manifest,data)
        cameras=[]
        elev,support,_,_=load_views(req,self.p,cameras)
        self.assertEqual(support,0)
        self.assertIsNone(cameras[2]['ground'])
        self.assertEqual(bind(req,[{}],elev,cameras,self.p),(0,0))
    def test_explicit_bad_ground_tie_rejected(self):
        req,manifest,data=self.setup_case()
        for value in [None,False,9000.,-100.]:
            data['groundEllipsoidM']=value
            req['views']=use(manifest,data)
            with self.assertRaisesRegex(RPCRejected,'anchor'):
                load_views(req,self.p,[])
    def test_weak_stereo_may_use_only_one_verified_camera_with_explicit_ground(self):
        boxes=[building()]
        req,_=fixture(self.p,boxes,cams=((2.4,1.12),(2.44,1.14)))
        manifest=self.p/'17-65536-65536.json'
        data=json.loads(manifest.read_text())
        with self.assertRaisesRegex(RPCRejected,'parallax'):
            load_views(req,self.p,[])
        data['groundEllipsoidM']=BASE
        req['views']=use(manifest,data)
        cameras=[]
        elev,support,_,_=load_views(req,self.p,cameras)
        self.assertEqual(support,0)
        self.assertEqual(len(cameras[0]),1)
        self.assertEqual(cameras[2]['fallbackReason'],'insufficient-parallax')
        counts=bind(req,[{}],elev,cameras,self.p)
        self.assertGreater(counts[0],0)
        self.assertEqual(counts[1],1)

    def test_unknown_height_is_regularized_by_real_roof_outline(self):
        req,*_=self.setup_case()
        req['rows'][0].update(height=5.0,heightInferred=True,mappedFootprint=True)
        results,counts=self.check(req)
        self.assertAlmostEqual(results[0].get('inferredHeight',-10),14.,delta=1.)
        self.assertGreaterEqual(counts[0],1)
        self.assertEqual(counts[1],1)
    def test_unknown_height_without_independent_footprint_is_not_relabelled(self):
        req,*_=self.setup_case()
        req['rows'][0].update(height=5.0,heightInferred=True)
        results,counts=self.check(req)
        self.assertNotIn('inferredHeight',results[0])
        self.assertEqual(counts,(0,0))
    def test_shifted_footprint_does_not_take_the_roof_or_adjacent_wall(self):
        req,*_=self.setup_case()
        row=req['rows'][0]
        row.update(height=5.,heightInferred=True,mappedFootprint=True)
        row['ring']=[[x+.085,y] for x,y in row['ring']]
        results,counts=self.check(req)
        self.assertNotIn('inferredHeight',results[0])
        self.assertEqual(counts,(0,0))
    def test_unknown_height_in_nadir_is_not_invented(self):
        req,*_=self.setup_case(cam=(0.,0.))
        req['rows'][0].update(height=5.,heightInferred=True,mappedFootprint=True)
        results,counts=self.check(req)
        self.assertNotIn('inferredHeight',results[0])
        self.assertEqual(counts,(0,0))

if __name__=='__main__':
    if len(sys.argv) in (3,4) and sys.argv[1]=='--fixture':
        folder=Path(sys.argv[2]);folder.mkdir(exist_ok=True,parents=True)
        case=SingleRPC()
        case.p=folder
        req,manifest,data=case.setup_case()
        if len(sys.argv)==4:
            case.with_mask(req,manifest,data,sys.argv[3])
    else:
        unittest.main()
