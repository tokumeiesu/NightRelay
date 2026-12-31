"""Independent georeferencing offsets and quality/safety acceptance tests."""
from copy import copy
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import warnings
import numpy as np
import rasterio
from rasterio.transform import RPCTransformer
from rpc_faces import U,V,PIX,View,bind,project,scene
from rpc_registration import OFFSETS,_fit
from satellite_rpc import _sample,load_views

spec=importlib.util.spec_from_file_location('nr_projective_fixture',Path(__file__).with_name('test-rpc-faces.py'))
f=importlib.util.module_from_spec(spec);spec.loader.exec_module(f)


def roof_case(path,offset=(.5,-.5)):
    b=f.building()
    req,(raw,levels)=f.fixture(path,[b],f.CAM[:2])
    views=[]
    for i,(rpc,rgb,_) in enumerate(raw):
        y,x=np.indices(rgb.shape[:2])
        q=(x-f.OFFSET-f.CAM[i][0]*18.)/f.GSD
        mask=q<.565 if i==0 else q>.411
        if i==1:
            rpc=copy(rpc)
            rpc.samp_off+=offset[0];rpc.line_off+=offset[1]
        views.append((rpc,rgb,mask))
    return req,views,levels,f.reference_height([b]),raw


def read_rgb(path,entry):
    slot=entry['slot'];y,x=64*(slot//16)+2,64*(slot%16)+2
    with rasterio.open(Path(path)/'rpc-faces.png') as ds:
        return ds.read()[:3,y:y+PIX,x:x+PIX].transpose(1,2,0).astype(float)


def evaluate(req,views,levels,height,path):
    rows=[{}]
    result=bind(req,rows,height,(views,levels),path)
    assert result[1]==1,(result,rows)
    entry=rows[0]['rpcRoof']
    return entry,read_rgb(path,entry)


class RegistrationTests(unittest.TestCase):
    def test_reference_unchanged_and_other_image_sharpens_where_reference_hidden(self):
        with tempfile.TemporaryDirectory() as path:
            req,views,levels,height,raw=roof_case(path)
            with patch('rpc_faces.ALIGN_LIMIT',0):
                prev,old=evaluate(req,views,levels,height,path)
            now,new=evaluate(req,views,levels,height,path)
            self.assertEqual((prev['textureReference'],now['textureReference']),(1,1))
            self.assertEqual(now['textureRegistrationPx'],[None,[-.5,.5]])
            self.assertEqual(now['viewMask'],3)
            self.assertGreater(now['coverage'],.94)
            self.assertGreaterEqual(now['pairCoverage'],prev['pairCoverage']-.02)
            uv=np.array([.36,.35])+np.stack((U,1-V),-1)*[.24,.31]
            xyz=np.dstack((uv,np.full_like(U,18.)))
            with RPCTransformer(raw[1][0]) as tr:
                xy=project(tr,req,xyz).transpose(2,0,1)
            target,ok=_sample(raw[1][1],raw[1][2],xy)
            in_secondary=(uv[:,:,0]>.574)&(uv[:,:,0]<.591)&(V>.035)&(V<.965)&ok
            in_primary=(uv[:,:,0]>.38)&(uv[:,:,0]<.54)&(V>.035)&(V<.965)
            old_error=float(np.mean(abs(old[in_secondary]-target[in_secondary])))
            new_error=float(np.mean(abs(new[in_secondary]-target[in_secondary])))
            np.testing.assert_array_equal(old[in_primary],new[in_primary])
            self.assertGreater(old_error,4.)
            self.assertLess(new_error,old_error*.40)
            print(f'Known half-pixel RPC offset on complementary roof: {old_error:.2f} -> {new_error:.2f} RGB MAE')

    def test_correctly_aligned_views_are_not_moved(self):
        with tempfile.TemporaryDirectory() as path:
            req,views,levels,height,_=roof_case(path,(0.,0.))
            entry,_=evaluate(req,views,levels,height,path)
            self.assertNotIn('textureRegistrationPx',entry)

    def test_registered_geotiffs_stereo_and_subpixel_atlas(self):
        with tempfile.TemporaryDirectory() as path:
            req,views,_,_,_=roof_case(path)
            folder=Path(path);m=folder/'17-65536-65536.json';doc=json.loads(m.read_bytes())
            for i,(r,rgb,mask) in enumerate(views):
                y,x=np.indices(rgb.shape[:2])
                qy=(y-f.OFFSET-f.CAM[i][1]*18.)/f.GSD
                qx=(x-f.OFFSET-f.CAM[i][0]*18.)/f.GSD
                # Keep unmasked ground around the roof for height registration.
                mask|=(qy<.335)|(qy>.677)|(qx<.345)|(qx>.615)
                file=folder/f'view{i}.tif'
                with rasterio.Env(GDAL_TIFF_INTERNAL_MASK=True):
                    with rasterio.open(file,'r+') as ds:
                        ds.update_tags(ns='RPC',**r.to_gdal())
                        ds.write_mask(mask.astype('u1')*255)
                doc['views'][i]['sha256']=f.sha(file)
            m.write_text(json.dumps(doc));req['views']=f.sha(m)
            cams=[]
            z,count,_,_=load_views(req,path,cams)
            self.assertGreater(count,10_000)
            self.assertTrue(all((~mask).any() for _,_,mask in cams[0]))
            result,_=evaluate(req,*cams,z,path)
            self.assertEqual(result['textureRegistrationPx'],[None,[-.5,.5]])
            self.assertGreater(result['coverage'],.94)

    def test_visible_mask_does_not_move_into_another_face(self):
        with tempfile.TemporaryDirectory() as path:
            req,views,levels,height,_=roof_case(path)
            meshes,semantic,posts=scene(req,[{}],height,levels)
            f0=semantic[0]['owners'][0]
            rgb,mask=views[0][1:]
            with RPCTransformer(views[0][0]) as tr:
                cam=View(tr,rgb,mask,req,meshes,posts,levels[0])
                xyz=np.array([[[.48,.50,18.]]])
                c,v,xy=cam.pull(xyz,f0,2.4)
                self.assertTrue(v.item())
                self.assertTrue(cam.observe(xyz,f0,xy+[.5,.5],2.4)[1].item())
                self.assertFalse(cam.observe(xyz,f0+1,xy+[.5,.5],2.4)[1].item())
                # Shifted position moves across an explicitly masked area.
                x,y=np.floor(xy[0,0]+[.5,.5]).astype(int)
                old=cam.mask[y:y+2,x:x+2].copy()
                cam.mask[y:y+2,x:x+2]=False
                self.assertFalse(cam.observe(xyz,f0,xy+[.5,.5],2.4)[1].item())
                cam.mask[y:y+2,x:x+2]=old

    def test_rejects_one_direction_or_conflicting_quadrants(self):
        y,x=np.indices((30,30));seen=np.ones(x.shape,bool)
        def line(x,y):
            return np.repeat((110+40*np.sin(x*.85))[...,None],3,axis=-1)
        def texture(x,y):
            v=30*np.sin(x*.75+y*.30)+22*np.cos(x*.40-y*.88)
            return np.array([103,123,140])+v[...,None]
        shifted=[(s,line(x+s[0]-.5,y+s[1]),seen) for s in OFFSETS]
        self.assertIsNone(_fit(line(x,y),seen,shifted))
        mismatch=np.where((y<15)&(x<15),.5,-.5)
        ambiguous=[(s,texture(x+s[0]-mismatch,y+s[1]),seen) for s in OFFSETS]
        self.assertIsNone(_fit(texture(x,y),seen,ambiguous))

if __name__=='__main__':
    warnings.filterwarnings('ignore',category=rasterio.errors.NotGeoreferencedWarning)
    unittest.main()

