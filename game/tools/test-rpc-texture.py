"""Quantified regressions for RGB seams, displaced patterns and real RPC binding."""
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
import warnings
import numpy as np
import rasterio
from rasterio.transform import RPCTransformer
from rpc_faces import U,V,PIX,bind,matches,project
from rpc_texture import combine,exposure
from satellite_rpc import _sample, load_views

spec=importlib.util.spec_from_file_location('rpc_camera_fixture',Path(__file__).with_name('test-rpc-faces.py'))
fixture=importlib.util.module_from_spec(spec);spec.loader.exec_module(fixture)
Y,X=np.mgrid[:PIX,:PIX]
INSIDE=np.ones((PIX,PIX),bool)
PX=np.dstack((50+2*X,50+2*Y))


def frame():
    pattern=19*np.sin(Y*.48)+12*np.cos(X*.42)
    pattern+=15*((X//4+Y//8)%2)+8*np.sin(.15*Y+.21*X)
    return np.array([85.,117.,146.])+pattern[...,None]


def record(c,ok,number,strength):
    return c,ok.copy(),PX,.85,number,strength,True


class TextureTests(unittest.TestCase):
    def test_camera_gain_colour_bias_only_changes_secondary_gap(self):
        a=frame();b=np.rint(a*1.18+np.array([15.,18.,20.]))
        ma=X<37;mb=X>=12
        # These pixels simulate a nearer object; RGB must not leak from them.
        invalid=(Y>=7)&(Y<15)&(X>=22)&(X<30)
        b[invalid]=(41,212,40);mb[invalid]=False
        v=combine([record(a,ma,0,1.),record(b,mb,1,.79)],INSIDE)
        rgb,seen,bits,paired,anchor,adjusted=v
        self.assertTrue(seen.all())
        self.assertEqual((anchor,adjusted),(1,2))
        np.testing.assert_array_equal(rgb[ma],a[ma])
        self.assertTrue((bits[invalid]==1).all())
        self.assertGreater(paired.sum(),.35*INSIDE.size)
        # On the first two texels to the right of the seam, compare only
        # relative colour error (not the source pattern's real step).
        fringe=(X>=37)&(X<=38)
        seam0=np.mean(abs(b[fringe]-a[fringe]))
        seam1=np.mean(abs(rgb[fringe]-a[fringe]))
        self.assertGreater(seam0,30.);self.assertLess(seam1,1.)
        print(f'Exposure seam (RGB mean absolute error): {seam0:.2f} -> {seam1:.2f}')

    def test_repeated_camera_keeps_real_gaps_but_not_independent_votes(self):
        a=frame()
        ma=X<36;mb=X>=22
        mask=np.array([[False,False],[False,False]])
        rgb,seen,bits,paired,_,_=combine([record(a,ma,0,1.),record(a,mb,1,.92)],INSIDE,independent=mask)
        self.assertTrue(seen.all())
        np.testing.assert_array_equal(rgb,a)
        self.assertFalse(paired.any())
        self.assertTrue((bits[ma]==1).all())
        self.assertTrue((bits[~ma]==2).all())
        # Two almost-coincident textures plus a genuinely different angle
        # must report no more than two independent votes at any texel.
        mask=np.array([[False,False,True],[False,False,True],[True,True,False]])
        _,_,bits,paired,_,_=combine([record(a,INSIDE,2,1.2),record(a,INSIDE,0,1.),
            record(a,INSIDE,1,.91)],INSIDE,independent=mask)
        self.assertTrue(paired.all())
        self.assertFalse(np.any((bits&3)==3))

    def test_displaced_windows_are_not_averaged(self):
        # In .73, a small enough disagreement led to two softer vertical edges.
        a=np.broadcast_to(np.array([104.,124.,151.]),(PIX,PIX,3)).copy()
        a+=(X>=29)[...,None]*25.
        b=np.roll(a,2,axis=1);b[:,:2]=a[:,:2]
        class Pull:
            def __init__(self,c):self.c=c
            def pull(self,*args):return self.c,INSIDE.copy(),PX
        legacy=matches([Pull(a),Pull(b)],np.dstack((U,V,U)),1,[.93,.70],INSIDE)
        new=combine(legacy[6],INSIDE)
        region=(X>=29)&(X<=30)
        ghost0=np.mean(abs(legacy[0][region]-a[region]))
        ghost1=np.mean(abs(new[0][region]-a[region]))
        self.assertGreater(ghost0,8.);self.assertEqual(ghost1,0.)
        self.assertFalse(new[3][region].any())
        self.assertTrue(new[1][region].all())
        self.assertEqual(new[5],0)
        print(f'Displaced window (RGB mean absolute error): {ghost0:.2f} -> {ghost1:.2f}')

    def test_no_fit_for_flat_shadow_disagreement_or_low_native_support(self):
        a=frame();other=np.roll(a,9,axis=1)
        self.assertIsNone(exposure(a,other,INSIDE,PX,PX,INSIDE.size))
        b=np.full_like(a,118.)
        self.assertIsNone(exposure(b,b+25.,INSIDE,PX,PX,INSIDE.size))
        self.assertIsNone(exposure(a,a+25.,INSIDE,PX,np.zeros_like(PX),INSIDE.size))
        c=a+26.
        c[:,PIX//2:]-=45.
        self.assertIsNone(exposure(a,c,INSIDE,PX,PX,INSIDE.size))
        # A single qualified observation remains original. An unseen one
        # remains absent, not painted as if verified by another camera.
        take=X<36
        rgb,seen,bits,paired,anchor,adjusted=combine([record(a,take,1,.9)],INSIDE)
        self.assertEqual((anchor,adjusted),(2,0))
        np.testing.assert_array_equal(seen,take)
        np.testing.assert_array_equal(rgb[take],a[take])
        self.assertFalse(paired.any())
        self.assertTrue((bits[take]==2).all())
        self.assertFalse(bits[~seen].any())

    def test_opaque_disagreement_cannot_seed_comparable_views(self):
        a=frame(); b=np.flip(a,axis=1)+np.array([26,-58,52])
        rgb,seen,bits,paired,_,adjusted=combine([record(a,INSIDE,0,.92),record(b,INSIDE,1,.90)],INSIDE)
        self.assertFalse(seen.any());self.assertFalse(bits.any())
        self.assertFalse(paired.any());self.assertEqual(adjusted,0)
        self.assertFalse(rgb.any())

    def test_complementary_rpc_roof_uses_original_colour_and_bound_second_camera(self):
        building=fixture.building()
        with tempfile.TemporaryDirectory() as tmp:
            req,(photos,levels)=fixture.fixture(tmp,[building],fixture.CAM[:2])
            native=[]
            for i,(rpc,rgb,_) in enumerate(photos):
                pos=(np.indices(rgb.shape[:2])[1]-fixture.OFFSET-fixture.CAM[i][0]*18.)/fixture.GSD
                if i==0:
                    ma=pos<.565
                    native.append((rpc,rgb,ma))
                else:
                    mb=pos>.411
                    light=np.round(np.clip(rgb.astype(float)*1.15+[16,18,21],0,255)).astype('u1')
                    native.append((rpc,light,mb))
            record_=[{}]
            self.assertEqual(bind(req,record_,fixture.reference_height([building]),(native,levels),tmp)[1],1)
            reference=record_[0]['rpcRoof']
            self.assertEqual((reference['textureReference'],reference['exposureAdjustedViews']),(1,2))
            self.assertEqual(reference['viewMask'],3)
            self.assertGreater(reference['coverage'],.94)
            self.assertGreater(reference['pairCoverage'],.45)
            with rasterio.open(Path(tmp)/'rpc-faces.png') as ds:
                s=reference['slot'];top=64*(s//16)+2;left=64*(s%16)+2
                actual=ds.read()[:3,top:top+PIX,left:left+PIX].transpose(1,2,0)
            uv=np.array([.36,.35])+np.stack((U,1-V),-1)*[.24,.31]
            p=np.dstack((uv,np.full_like(U,18.)))
            with RPCTransformer(photos[0][0]) as t:
                xy=project(t,req,p)
            target,_=_sample(photos[0][1],photos[0][2],xy.transpose(2,0,1))
            with RPCTransformer(native[1][0]) as t:
                xy2=project(t,req,p)
            bright,_=_sample(native[1][1],native[1][2],xy2.transpose(2,0,1))
            alone=(uv[:,:,0]>.573)&(uv[:,:,0]<.592)&(V>.04)&(V<.96)
            primary=(uv[:,:,0]<.53)&(uv[:,:,0]>.39)&(V>.04)&(V<.96)
            ref_error=np.mean(abs(actual[primary]-target[primary]))
            old_error=np.mean(abs(bright[alone]-target[alone]))
            new_error=np.mean(abs(actual[alone]-target[alone]))
            self.assertLess(ref_error,.52)
            self.assertGreater(old_error,20.)
            self.assertLess(new_error,4.)
            print(f'Complementary roof through RPC atlas: {old_error:.2f} -> {new_error:.2f} RGB MAE; reference {ref_error:.2f}')


    def test_embedded_masks_and_exposure_survive_native_stereo(self):
        # The fit is now measured from registered GeoTIFF bytes, not a
        # supplied height field. Keep the outside area to locate the ground.
        b=fixture.building()
        with tempfile.TemporaryDirectory() as tmp:
            req,(photos,_) = fixture.fixture(tmp,[b],fixture.CAM[:2])
            root=Path(tmp)
            m=root/'17-65536-65536.json';manifest=json.loads(m.read_text())
            for i,(_,a,_) in enumerate(photos):
                yy,xx=np.indices(a.shape[:2])
                x=(xx-fixture.OFFSET-fixture.CAM[i][0]*18.)/fixture.GSD
                y=(yy-fixture.OFFSET-fixture.CAM[i][1]*18.)/fixture.GSD
                keep=((x<.565) if i==0 else (x>.411))|(y<.335)|(y>.677)|(x<.345)|(x>.615)
                if i==1:a=np.round(np.clip(a.astype(float)*1.15+[16,18,21],0,255)).astype('u1')
                path=root/f'view{i}.tif'
                with rasterio.Env(GDAL_TIFF_INTERNAL_MASK=True):
                    with rasterio.open(path,'r+') as ds:
                        ds.write(a.transpose(2,0,1));ds.write_mask(keep.astype('u1')*255)
                manifest['views'][i]['sha256']=fixture.sha(path)
            m.write_text(json.dumps(manifest));req['views']=fixture.sha(m)
            cams=[];height,support,_,_=load_views(req,tmp,cams)
            self.assertGreater(support,10_000)
            self.assertTrue(all((~m).any() for _,_,m in cams[0]))
            result=[{}]
            self.assertEqual(bind(req,result,height,cams,tmp)[1],1)
            roof=result[0]['rpcRoof']
            self.assertEqual((roof['textureReference'],roof['exposureAdjustedViews']),(1,2))
            self.assertGreater(roof['coverage'],.94)
            self.assertGreater(roof['pairCoverage'],.45)


if __name__=='__main__':
    warnings.filterwarnings('ignore',category=rasterio.errors.NotGeoreferencedWarning)
    unittest.main()

