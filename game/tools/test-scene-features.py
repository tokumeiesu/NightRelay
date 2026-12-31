"""Offline validation of the actual RGB, LiDAR, RPC and land-cover workers, not a UE build."""
import hashlib
import json
import math
import os
from pathlib import Path
import runpy
import tempfile
import unittest
import warnings
import numpy as np
import rasterio
from rasterio.rpc import RPC
from rasterio.transform import from_origin
from rasterio.windows import Window
from scene_features import canopy, no_plant, worldcover, wall_atlas
from satellite_rpc import load_views

fit=runpy.run_path(str(Path(__file__).with_name('surface-fit.py')))['fit']
def digest(data):
    return hashlib.sha256(data).hexdigest()

class DetailTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.folder=Path(self.temp.name)
        self.cloud=np.full((512,512,6),np.nan,'f4')
        self.row={'ring':[[.20,.20],[.4,.20],[.4,.40],[.20,.40]],'height':12}
        self.req={'span':256,'x':65536,'y':65536,'rows':[self.row]}
        self.img=np.full((512,512,3),90,'u1')
    def tearDown(self):
        self.temp.cleanup()
    def test_roof(self):
        self.cloud[:,:,0]=36
        self.cloud[150:155,160:166,0]=37.5
        self.cloud[170,140,0]=39
        result=fit(self.row,self.img,self.cloud,256,detail=True)
        self.assertEqual(len(result['roofObjects']),1)
        feature=result['roofObjects'][0]
        self.assertEqual(feature[2:5],[3.,2.5,1.5])
        self.assertAlmostEqual(feature[0],163/512,places=5)
        self.assertNotIn('roofObjects',fit(self.row,self.img,self.cloud,256,detail=False))
        self.assertNotIn('roofObjects',fit({**self.row,'flat':False},self.img,self.cloud,256,detail=True))
    def test_nonflat(self):
        self.cloud[:,:,0]=np.arange(512)[:,None]*.14
        self.assertNotIn('roofObjects',fit(self.row,None,self.cloud,256,detail=True))
    def test_walls(self):
        self.cloud[:,:,0]=32
        self.cloud[102,100:210,1:]=np.array([20,26,176,82,41])
        entry=fit(self.row,self.img,self.cloud,256,detail=True)
        self.assertEqual(entry['edgeColors'][0],'#b05229')
        self.row['registered']=[2]
        self.assertTrue(wall_atlas(self.folder,self.req,[entry]))
        self.assertIsNone(entry['finishSlots'][2])
        self.assertEqual(entry['finishSlots'][0],0)
        with rasterio.open(self.folder/'finish.jpg') as f:
            self.assertEqual(f.shape,(1024,1024))
            rgb=f.read()[:,3:12,4:25].mean((1,2))
            self.assertGreater(rgb[0],rgb[2]+65)
    def test_walls_no_evidence_are_distinct_estimates(self):
        entry={}
        self.assertTrue(wall_atlas(self.folder,self.req,[entry]))
        self.assertEqual(len(entry['finishSlots']),4)
        self.assertGreaterEqual(len(set(entry['finishTones'])),3)
        self.assertNotIn('edgeColors',entry)
        self.assertNotIn('rpcWalls',entry)
        with rasterio.open(self.folder/'finish.jpg') as f:
            pix=f.read()[:,2:14,2:30]
            self.assertLess(pix.mean(),174)
            self.assertGreater(pix.std(),7.)
    def test_canopy_masks(self):
        self.img[120:230,120:230]=[44,119,49]
        self.cloud[120:230,120:230,0:2]=[11,3]
        empty=no_plant(self.req)
        trees=canopy(self.img,self.cloud,256,empty)
        self.assertGreater(len(trees),3)
        self.assertLessEqual(len(trees),192)
        self.assertTrue(all(t[2]==8 and t[-1]=='height' for t in trees))
        road=[[[.0,.415],[.9,.415],12]]
        mask=no_plant({**self.req,'masks':[self.row['ring']],'roads':road})
        trees=canopy(self.img,self.cloud,256,mask)
        self.assertTrue(all(not mask[int(t[1]*512),int(t[0]*512)] for t in trees))
        self.assertEqual(canopy(self.img,self.cloud,256,no_plant({'span':256,'maskOverflow':True})),[])
    def test_no_uniform_lawn(self):
        self.img[:]=[67,146,61]
        self.assertEqual(canopy(self.img,self.cloud,256,no_plant(self.req)),[])
    def test_worldcover(self):
        # A sparse synthetic COG-sized GeoTIFF; only the target 10 m window is allocated.
        wc=self.folder/'worldcover-v200'
        wc.mkdir()
        path=wc/'ESA_WorldCover_10m_2021_v200_N39W075_Map.tif'
        req={'x':38605,'y':49247,'span':231,'onlineCover':False}
        lon=(req['x']+.5)*360/131072-180
        lat=math.degrees(math.atan(math.sinh(math.pi*(1-2*(req['y']+.5)/131072))))
        with rasterio.open(path,'w',driver='GTiff',width=36000,height=36000,dtype='uint8',
                           count=1,crs='EPSG:4326',transform=from_origin(-75,42,1/12000,1/12000),
                           sparse_ok=True,tiled=True,compress='deflate') as f:
            f.write(np.array([[10,10,80,30]],dtype='uint8'),1,window=Window(
                math.floor((lon+75)*12000),math.floor((42-lat)*12000),4,1))
        result=worldcover(req,no_plant(req),None,self.folder)
        self.assertEqual([q[-1] for q in result],['cover','cover'])
        self.assertEqual(worldcover(req,np.ones((512,512),bool),None,self.folder),[])
    def stereo(self,count=2,repeat=False,flat=False,coincident=False):
        # Each image is generated with a known parallax at 12 m above the ellipsoid.
        target=12
        rng=np.random.default_rng(321)
        base=rng.integers(20,238,(3,320,320),dtype='u1')
        if flat:base[:]=100
        coeff=lambda *s:list(s)+[0.]*(20-len(s))
        chips=[]
        angle=[-1.,1.,0.]
        for k in range(count):
            slope=angle[0] if coincident else angle[k]
            arr=np.roll(base,int((angle[0] if repeat else angle[k])*target),axis=2)
            if flat and k:
                arr[:,0:3,:]=80
            f=self.folder/f'view{k}.tif'
            delta=180/131072
            rpc=RPC(height_off=0,height_scale=128,lat_off=-delta,lat_scale=delta,
                    long_off=delta,long_scale=delta,line_off=159.5,samp_off=159.5,
                    line_scale=128,samp_scale=128,line_den_coeff=coeff(1.),
                    samp_den_coeff=coeff(1.),line_num_coeff=coeff(0.,0.,-1.),
                    samp_num_coeff=coeff(0.,1.,0.,slope))
            with rasterio.open(f,'w',driver='GTiff',dtype='uint8',count=3,width=320,height=320) as ds:
                ds.write(arr)
                ds.update_tags(ns='RPC',**rpc.to_gdal())
            chips.append({'file':f.name,'sha256':digest(f.read_bytes())})
        return {'schema':1,'patch':{'z':17,'x':65536,'y':65536},'datum':'WGS84-ellipsoid',
                'rightsConfirmed':True,'registered':True,'derivativesAllowed':True,'source':'test',
                'license':'CC0','noncommercial':False,'views':chips,'minHeightM':2,
                'maxHeightM':22,'stepM':1}
    def invoke(self,d):
        data=json.dumps(d).encode()
        (self.folder/'17-65536-65536.json').write_bytes(data)
        return load_views({**self.req,'views':digest(data),'nc':False},self.folder)
    def test_two_and_three_views(self):
        for n in (2,3):
            z,support,rgb,label=self.invoke(self.stereo(n))
            self.assertGreater(support,128**2*.90)
            self.assertTrue(np.mean(z[np.isfinite(z)]==12)>.98)
            self.assertEqual(rgb.shape,(512,512,3))
            self.assertIn('RPC',label)
    def test_bad_stereo(self):
        for kw in ({'repeat':True},{'coincident':True},{'flat':True}):
            with self.assertRaises(ValueError):
                self.invoke(self.stereo(**kw))
    def test_permission_integrity_and_registration(self):
        d=self.stereo()
        for changes in ({'rightsConfirmed':False},{'derivativesAllowed':False},
                        {'registered':False},{'source':'Google tiles'},{'noncommercial':True},{'license':'CC BY-NC 4.0'},
                        {'datum':'EGM96'},{'patch':{'z':17,'x':65536,'y':65537}},
                        {'maxHeightM':5000},{'views':d['views'][:1],'groundEllipsoidM':False}):
            with self.assertRaises(ValueError):
                self.invoke({**d,**changes})
        # A valid single chip can request a search now. Loading it without
        # a manual ground tie must not create a stereo height or a fake tie:
        # the surface worker still requires independent roof consensus.
        single={**d,'views':d['views'][:1]}
        data=json.dumps(single).encode()
        (self.folder/'17-65536-65536.json').write_bytes(data)
        cameras=[]
        z,support,rgb,_=load_views({**self.req,'views':digest(data),'nc':False},self.folder,cameras)
        self.assertTrue(np.isnan(z).all())
        self.assertEqual((support,rgb,cameras[2]['ground']),(0,None,None))
        (self.folder/'view0.tif').write_bytes(b'invalid')
        with self.assertRaises(ValueError):
            self.invoke(d)

if __name__=='__main__':
    warnings.filterwarnings('ignore',category=rasterio.errors.NotGeoreferencedWarning)
    unittest.main()
