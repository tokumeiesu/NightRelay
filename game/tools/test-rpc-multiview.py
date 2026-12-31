"""Original RPC multi-angle regression independent of generated game meshes."""
import hashlib
from itertools import combinations
import json
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest

import numpy as np
import rasterio

from rpc_consensus import angle_cliques,geometry_cliques,vote,agreed_stereo
from rpc_house import exclusions,relative_house
from satellite_rpc import load_views,RPCRejected
from scene_features import mean_box

HERE=Path(__file__).parent
F=runpy.run_path(str(HERE/'test-rpc-faces.py'))


class Vote(unittest.TestCase):
    def test_six_images_cliques_and_partial_support(self):
        p=list(combinations(range(6),2))
        opts=angle_cliques(p)
        r=np.full((len(p),3,3),-1.,'f4')
        # 5 independent truly corroborating views; a plausible but inconsistent
        # high correlation from the outlier cannot enter their clique.
        for i,(a,b) in enumerate(p):
            if b<5:r[i,0,0]=.86
            if a==0 and b==5:r[i,0,0]=.94
            if a==1 and b==4:r[i,0,1]=.91
            if b<3 and (a,b)!=(0,2):r[i,0,2]=.81
        _,mask,counts=vote(r,opts)
        np.testing.assert_array_equal(mask[0],[31,18,3])
        np.testing.assert_array_equal(counts[0],[5,2,2])
        p2=[q for q in p if q!=(0,1)]
        _,_,counts=vote(r[1:],angle_cliques(p2))
        self.assertEqual(4,counts[0,0])

    def test_competing_depth_or_isolated_point_is_rejected(self):
        heights=np.full((9,12,12),-1.,'f4'); color=np.ones((12,12,3),'u1')*111
        heights[2,:,:]=.90;heights[6,:4,:4]=.87
        tri=np.full((12,12),3,'u1');tri[8:11,8:11]=2
        _,mask,rank,rgb=agreed_stereo(heights,(heights[2],tri),color,mean_box)
        self.assertEqual(0,mask[:3,:3].sum())
        self.assertTrue((rank[10:,1:7]==3).all())
        self.assertEqual(2,int(rank[9,9]))
        self.assertEqual(0,int(rgb[0,0].sum()))

    def test_relative_height_without_box_and_bad_evidence(self):
        ring=[[.40,.40],[.54,.40],[.54,.52],[.40,.52]]
        votes=np.full((128,128),3,'u1');h=np.full((128,128),44.)
        x,y=(np.meshgrid(np.arange(128),np.arange(128))+np.array(.5))/128
        inside=(x>.40)&(x<.54)&(y>.40)&(y<.52)
        h[inside]=55.
        mask=exclusions([ring]); keep=relative_house(ring,h,votes,mask,256.,1.)
        self.assertEqual(11.,keep['relativeM'])
        self.assertGreater(keep['roofCells'],30)
        self.assertIsNone(relative_house(ring,h,np.where(inside,2,votes),mask,256.,1.))
        self.assertIsNone(relative_house(ring,h,np.where(inside,votes,2),mask,256.,1.))
        self.assertIsNone(relative_house(ring,h,votes,mask,256.,4.))
        self.assertIsNone(relative_house(ring,h,votes,mask,340.,1.))
        self.assertIsNone(relative_house(ring,h,votes,mask|(x>.45),256.,1.))


class Pipeline(unittest.TestCase):
    def test_subthreshold_cameras_reconstruct_but_do_not_invent_changed_roofs(self):
        known=F['building']((.32,.32,.68,.68),14.,gabled=True)
        cameras=F['CAM_WEAK']
        truth=F['reference_height']([known]);roof=truth>4.
        for changed in (False,True):
            with self.subTest(changed=changed), tempfile.TemporaryDirectory() as folder:
                path=Path(folder);req,_=F['fixture'](path,[known],cams=cameras,foreign=changed)
                self.epoch(path,req)
                evidence={}
                z,n,_,_=load_views(req,path,[],evidence)
                self.assertGreater(n,12000)
                self.assertEqual(evidence['usedViews'],4)
                self.assertEqual(evidence['weakGeometryCells'],n)
                roof_count=int(np.count_nonzero(np.isfinite(z)&roof)//16)
                if changed:
                    self.assertEqual(roof_count,0)
                else:
                    self.assertGreater(roof_count,1700)
                    roof_rmse=float(np.sqrt(np.nanmean(np.where(roof,z-truth,np.nan)**2)))
                    self.assertLess(roof_rmse,.45)
                    print('weak four-shot truth:',n,roof_count,roof_rmse)
                # Two weak captures cannot lift heights.
                self.epoch(path,req,count=2)
                with self.assertRaisesRegex(RPCRejected,'parallax'):
                    load_views(req,path)

    def test_eight_views_and_no_repeated_camera_vote(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)
            known=F['building']((.32,.32,.68,.68),14.,gabled=True)
            cameras=F['CAM_EIGHT']
            req,_=F['fixture'](path,[known],cams=cameras)
            self.epoch(path,req)
            evidence={'includeEvidencePlane':True};z,n,_,_=load_views(req,path,[],evidence)
            self.assertGreater(n,15700)
            self.assertEqual(8,evidence['usedViews'])
            self.assertGreater(np.count_nonzero(evidence['evidencePlane']==8),10500)
            truth=F['reference_height']([known])
            rmse=float(np.sqrt(np.nanmean(np.where(truth>4,z-truth,np.nan)**2)))
            self.assertLess(rmse,.6)
            print('strong eight-shot truth:',n,evidence['threePlusCells'],rmse)
            # Even distinct bytes and filenames cannot let practically the
            # same view direction accumulate multiple independent votes.
            _,cliques=geometry_cliques(((0.,0.),(.01,.01),(2.3,0.),(0.,2.4)))
            self.assertTrue(cliques)
            self.assertTrue(all((row[0]&3)!=3 for row in cliques))

    @staticmethod
    def epoch(path,req,count=None):
        file=path/'17-65536-65536.json';d=json.loads(file.read_bytes())
        if count is not None:d['views']=d['views'][:count]
        for v in d['views']:v['captureDate']='2026-07-11'
        file.write_text(json.dumps(d));req['views']=hashlib.sha256(file.read_bytes()).hexdigest()

    def test_dated_independent_rays_preserve_latest_paint_and_reject_moved_building(self):
        stable=F['building']((.22,.25,.43,.55),12.,gabled=True)
        former=F['building']((.60,.33,.83,.66),16.)
        present=F['building']((.69,.36,.88,.62),8.)
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp);req,_=F['fixture'](folder,[stable,former])
            file=folder/'17-65536-65536.json';d=json.loads(file.read_bytes())
            def write_req():
                file.write_text(json.dumps(d));req['views']=hashlib.sha256(file.read_bytes()).hexdigest()
            def rewrite(view,models,repaint=False):
                v=d['views'][view];p=folder/v['file']
                photo=F['draw_image'](F['CAM'][view],models)
                if repaint:
                    # Same coordinates, shape and surveyed camera; different
                    # pigment and illumination in the newest exposure.
                    photo=np.clip(photo*.87+np.array([24.,-8.,17.]),0,255).astype('u1')
                with rasterio.open(p,'r+') as dst:dst.write(photo.transpose(2,0,1))
                v['sha256']=hashlib.sha256(p.read_bytes()).hexdigest()
                return photo
            for i,v in enumerate(d['views']):v['captureDate']=['2020-07-11','2023-07-11','2026-07-11'][i]
            painted=rewrite(2,[stable,former],True);write_req()
            e={};cameras=[]
            z,n,rgb,_=load_views(req,folder,cameras,e)
            self.assertEqual(e['epochCount'],3)
            self.assertEqual(e['latestEpochCells'],0)
            self.assertGreater(n,10000)
            self.assertEqual(e['crossEpochCells'],n)
            self.assertEqual(e['usedViews'],3)
            self.assertEqual(len(cameras[0]),1)
            np.testing.assert_array_equal(cameras[0][0][1],painted)
            u,v=(np.asarray(np.meshgrid(np.arange(512),np.arange(512)))+.5)/512
            parcel=(u>.61)&(u<.86)&(v>.34)&(v<.64)
            observed=np.isfinite(z)
            self.assertGreater(np.count_nonzero(observed&parcel&(z>5))//16,700)
            rewrite(2,[stable,present],True);write_req()
            e={};after,nn,*_=load_views(req,folder,[],e)
            self.assertEqual(np.count_nonzero(np.isfinite(after)&parcel),0)
            self.assertGreater(nn,9700)
            self.assertGreater(np.count_nonzero((u<.45)&np.isfinite(after)&(after>5))//16,130)
            print('3-year RPC recolored scene accepted',n,'moved structure parcel accepted',0,'remaining scene',nn)
            # Same-date recent valid heights and paint must remain exactly
            # those of the accepted same-day stereo when adding older dates.
            all_views=d['views'].copy()
            all_views[1]['captureDate']=all_views[2]['captureDate']
            d['views']=all_views[1:];write_req()
            same,_,same_rgb,_=load_views(req,folder,[])
            d['views']=all_views;write_req()
            mix,_,mix_rgb,_=load_views(req,folder,[])
            proven=np.isfinite(same)
            self.assertGreater(proven.sum(),50000)
            np.testing.assert_array_equal(mix[proven],same[proven])
            np.testing.assert_array_equal(mix_rgb[proven],same_rgb[proven])

    def test_worker_verified_house_and_partial_view(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp); images=root/'satellite-rpc'
            known=F['building']((.39,.37,.54,.55),12.)
            req,_=F['fixture'](images,[known],cams=F['CAM']+((2.92,-2.6),(-2.3,2.5),(.25,4.7)))
            f=images/'17-65536-65536.json';d=json.loads(f.read_bytes())
            for v in d['views']:v['captureDate']='2026-07-11'
            # Remove image 5 from the left region, while leaving it physically
            # present/resolved elsewhere. This changes its digest in the manifest.
            v=d['views'][4];file=images/v['file']
            with rasterio.Env(GDAL_TIFF_INTERNAL_MASK=True),rasterio.open(file,'r+') as dst:
                valid=np.full(dst.shape,255,'u1');valid[:,:305]=0;dst.write_mask(valid)
            v['sha256']=hashlib.sha256(file.read_bytes()).hexdigest()
            f.write_text(json.dumps(d));req['views']=hashlib.sha256(f.read_bytes()).hexdigest()
            evidence={'includeEvidencePlane':True}
            z,n,_,_=load_views(req,images,[],evidence)
            self.assertGreater(n,6000)
            self.assertGreater(evidence['threePlusCells'],5500)
            eps=z-F['reference_height']([known])
            self.assertLess(float(np.sqrt(np.nanmean(eps**2))),1.6)
            req.update(photo=False,estimate=True,evidencePolicy='photo-first-v1',
                       rows=[{**known[0],'height':6.,'heightInferred':True,'flat':True}])
            request=root/'req.json';request.write_text(json.dumps(req))
            result=json.loads(subprocess.check_output([sys.executable,'-B',str(HERE/'surface-fit.py'),
                                                          str(request),str(root/'cloud-grid')]))
            house=result['rows'][0]['rpcHouseHeight']
            self.assertAlmostEqual(12.,house['relativeM'],delta=1.)
            self.assertTrue(result['rows'][0]['rpcRoof'])
            self.assertGreater(sum(q is not None for q in result['rows'][0]['rpcWalls']),1)
            self.assertTrue((root/'rpc-faces.png').is_file())
            print('RPC six-shot truth:',n,evidence['threePlusCells'],float(np.sqrt(np.nanmean(eps**2))),house,
                  result['rpcWalls'],result['rpcRoofs'])
            # Broken epoch policy must fail before reading the rasters.
            d['views'][5]['captureDate']='2025-02-30';f.write_text(json.dumps(d));req['views']=hashlib.sha256(f.read_bytes()).hexdigest()
            with self.assertRaisesRegex(RPCRejected,'dates'):
                load_views(req,images)


if __name__=='__main__':unittest.main()
