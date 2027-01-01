"""Independent affine-camera ray-cast fixtures with known wall/roof identity."""
from pathlib import Path
import hashlib
import json
import os
import sys
import tempfile
import unittest
import warnings
import numpy as np
import rasterio
from rasterio.rpc import RPC
from rpc_faces import bind, roof_mesh, roof_z, relief_gain, pack_pixels, PIX
from satellite_rpc import load_views

SPAN=256
CAM=((2.15,1.05),(4.4,1.90),(-3.40,-1.25))
CAM_EIGHT=CAM+((2.92,-2.6),(-2.3,2.5),(.25,4.7),(3.1,-1.3),(-4.,5.))
CAM_WEAK=tuple((2.15+.172*x,1.05+.172*y) for x in range(2) for y in range(2))
GSD=448
OFFSET=90
SIZE=640
BASE=4.
XYZ={'x':65536,'y':65536,'z':17}
TINT=np.array([(170,49,39),(40,160,178),(84,47,146),(42,151,59),(45,76,157)])

def sha(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()

def building(box=(.36,.35,.60,.66),height=14.,gabled=False,panel=0.):
    a,b,c,d=box
    row={'ring':[[a,b],[c,b],[c,d],[a,d]],'triangles':[0,1,2,0,2,3],
         'height':height,'registered':[],'truthPanelM':panel}
    fit={'kind':'gabled','rise':3.,'direction':90.,'method':'rpc-estimate'} if gabled else {}
    return row,fit

def local_facade_truth(u,v):
    # Two separated broad shapes in a western facade; no support at the
    # parcel border, with a genuinely flat column between the shapes.
    def plateau(q,l,r,w):
        return np.clip(np.minimum(q-l,r-q)/w,0,1)
    left=1.15*plateau(u,.05,.50,.10)*plateau(v,.12,.91,.13)
    right=.95*plateau(u,.56,.97,.10)*plateau(v,.14,.88,.14)
    return left-right

def draw_image(cam,boxes,foreign=False,material=1.):
    """Independently trace each pixel's downward parallel-looking test ray."""
    ax,ay=cam
    vy,ux=np.mgrid[0:SIZE,0:SIZE]
    ox=(ux-OFFSET)/GSD;oy=(vy-OFFSET)/GSD
    best=np.full(ux.shape,-1.e6); rgb=np.zeros((*ux.shape,3),float)
    def put(z,visible,tone,u,v,local):
        work=visible&(z>best)
        s=(24*np.sin(72*u+ 98*v)+18*np.sin(123*u-186*v)+10*np.sin(263*u+54*v)+12*np.cos(175*u-72*v))*material
        rgb[work]=np.clip(tone+s[work,None]*local,6,248)
        best[work]=np.broadcast_to(z,best.shape)[work]
    rx=ox-ax*BASE/GSD; ry=oy-ay*BASE/GSD
    put(BASE,np.ones_like(ox,dtype=bool),np.array([112,118,110]),rx,ry,.88)
    for idx,(row,fit) in enumerate(boxes):
        (a,b),_,(c,d),_=row['ring']
        h=row['height']; upper=BASE+h
        sloped=bool(fit.get('kind'))
        rise=fit.get('rise',0.); mid=(d+b)/2
        q=(0. if idx==0 else .35)
        def top(y):
            return upper-np.maximum(0,(np.abs(y-mid)/(d-b)*2))*rise
        def tone(f):
            return TINT[f]*(1-q)+q*np.array([190,140,124])
        for k,bd in enumerate((b,c,d,a)):
            slope=ay if k%2==0 else ax
            if not slope:continue
            tz=((oy-bd) if k%2==0 else (ox-bd))*GSD/slope
            if k==3 and row.get('truthPanelM'):
                # Independent pixel ray intersection with a known tapered west-facing panel.
                for _ in range(7):
                    t=np.clip((oy-ay*tz/GSD-b)/(d-b),0,1)
                    height_ratio=np.clip((tz-BASE)/h,0,1)
                    dx=row['truthPanelM']*16*t*(1-t)*height_ratio*(1-height_ratio)/SPAN
                    tz=(ox-a+dx)*GSD/ax
            rx=ox-ax*tz/GSD;ry=oy-ay*tz/GSD
            if k==3 and row.get('truthLocalDepth'):
                # Solve the actual view ray against the independently
                # specified nonplanar facade, instead of shifting atlas colours.
                for _ in range(22):
                    uy=(d-(oy-ay*tz/GSD))/(d-b)
                    hv=(tz-BASE)/h
                    delta=local_facade_truth(uy,hv)
                    tz=.45*tz+.55*(ox-a+delta/SPAN)*GSD/ax
                rx.fill(a);ry=oy-ay*tz/GSD
            if k==3 and row.get('truthPanelM'):rx.fill(a)
            good=(tz>=BASE)&(tz<=top(ry))&(rx>=a-1e-9)&(rx<=c+1e-9)&(ry>=b-1e-9)&(ry<=d+1e-9)
            put(tz,good,tone(k),((rx-a) if k%2==0 else (ry-b))*1.65,tz/SPAN*8.,.8)
        for start,end,slope in [(b,mid,2*rise/(d-b)),(mid,d,-2*rise/(d-b))] if sloped else [(b,d,0.)]:
            z=(upper+slope*(oy-mid))/(1+slope*ay/GSD)
            x=ox-ax*z/GSD;y=oy-ay*z/GSD
            good=(x>=a)&(x<=c)&(y>=start)&(y<=end)
            tile_tone=tone(4)
            if foreign and idx==0:tile_tone=tile_tone[[1,2,0]]
            put(z,good,tile_tone,x,y,1.)
    return np.round(rgb).astype('u1')

def reference_height(boxes):
    y,x=(np.mgrid[:128,:128]+.5)/128
    z=np.full((128,128),BASE,dtype=float)
    for row,fit in boxes:
        (a,b),_,(c,d),_=row['ring']
        keep=(x>=a)&(x<=c)&(y>=b)&(y<=d)
        z[keep]=BASE+row['height']-fit.get('rise',0.)*2*abs(y[keep]-(b+d)/2)/(d-b)
    return np.repeat(np.repeat(z,4,axis=0),4,axis=1)

def fixture(path,boxes,cams=CAM,foreign=False,blank=False):
    path=Path(path);path.mkdir(parents=True,exist_ok=True)
    files=[]; photos=[]
    coeff=lambda *a:list(a)+[0.]*(20-len(a))
    dr=180/131072
    for i,(ax,ay) in enumerate(cams):
        rgb=draw_image((ax,ay),boxes,foreign=foreign and i==2,material=0. if blank else 1.)
        f=path/f'view{i}.tif'
        r=RPC(height_off=0.,height_scale=128.,lat_off=-dr,lat_scale=dr,long_off=dr,long_scale=dr,
              line_off=OFFSET+GSD/2,samp_off=OFFSET+GSD/2,line_scale=GSD/2,samp_scale=GSD/2,
              line_den_coeff=coeff(1.),samp_den_coeff=coeff(1.),
              line_num_coeff=coeff(0.,0.,-1.,ay*256/GSD),
              samp_num_coeff=coeff(0.,1.,0.,ax*256/GSD))
        with rasterio.open(f,'w',driver='GTiff',dtype='uint8',count=3,width=SIZE,height=SIZE) as ds:
            ds.write(rgb.transpose(2,0,1))
            ds.update_tags(ns='RPC',**r.to_gdal())
            ds.update_tags(fixture_view=str(i))
        files.append({'file':f.name,'sha256':sha(f)})
        photos.append((r,rgb,np.ones(rgb.shape[:2],bool)))
    d={'schema':1,'patch':XYZ,'datum':'WGS84-ellipsoid','rightsConfirmed':True,
        'registered':True,'derivativesAllowed':True,'source':'synthetic facade assignment fixture',
        'license':'CC0','noncommercial':False,'views':files,'minHeightM':1,'maxHeightM':28,'stepM':1}
    if len(cams)>3:
        for view in files:view['captureDate']='2026-07-11'
    f=path/'17-65536-65536.json';f.write_text(json.dumps(d))
    return {'span':SPAN,**XYZ,'views':sha(f),'rows':[row for row,_ in boxes]}, (photos,np.arange(1.,29.))

class FaceTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.p=Path(self.temp.name)
    def tearDown(self):
        self.temp.cleanup()
    def invoke(self,boxes=None,cams=CAM,settings=None,foreign=False):
        if boxes is None:boxes=[building()]
        req,views=fixture(self.p,boxes,cams,foreign)
        if settings:settings(req)
        result=[fit.copy() for _,fit in boxes]
        stats=bind(req,result,reference_height(boxes),views,self.p)
        pixels=None
        if stats!=(0,0):
            with rasterio.open(self.p/'rpc-faces.png') as ds:
                pixels=ds.read().transpose(1,2,0)
        return result,stats,pixels
    def block(self,pixels,e):
        s=e['slot']; x=s%16*64; y=s//16*64
        return pixels[y+14:y+50,x+14:x+50]
    def test_wall_roof_and_hidden_back(self):
        for cams in (CAM[:2],CAM):
            results,stats,img=self.invoke(cams=cams)
            self.assertGreaterEqual(stats[0],1)
            self.assertEqual(stats[1],1)
            r=results[0]
            if len(cams)==2:
                self.assertIsNone(r['rpcWalls'][1]);self.assertIsNone(r['rpcWalls'][2])
            self.assertGreater(r['rpcWalls'][3]['coverage'],.6)
            wall=self.block(img,r['rpcWalls'][3])[:,:,:3].mean((0,1))
            roof=self.block(img,r['rpcRoof'])[:,:,:3].mean((0,1))
            self.assertGreater(wall[1]-max(wall[0],wall[2]),36.,wall)
            self.assertGreater(roof[2]-max(roof[0],roof[1]),36.,roof)
            np.testing.assert_allclose(r['rpcRoof']['bounds'],[.36,.35,.60,.66])
            self.assertEqual(img.shape,(1024,1024,4))
    def test_all_three_consistent_sources_reach_the_roof(self):
        got,_,_=self.invoke(cams=(CAM[0],CAM[1],(3.,2.4)))
        roof=got[0]['rpcRoof']
        self.assertEqual((roof['views'],roof['viewMask']),(3,7))
        self.assertTrue(all(mask!='0000000000000000' for mask in roof['viewMasks']))
    def test_view_disagreement_does_not_tint_roof(self):
        got,_,img=self.invoke(cams=(CAM[0],CAM[1],(3.,2.4)),foreign=True)
        p=self.block(img,got[0]['rpcRoof'])[:,:,:3].mean((0,1))
        self.assertGreater(p[2]-max(p[:2]),30.)
        self.assertEqual(got[0]['rpcRoof']['viewMask']&3,3)
    def test_registered_face_and_roof_are_untouched(self):
        result,stats,_=self.invoke(settings=lambda r:(r['rows'][0].update(registered=[0,3]),r.update(roofProtected=True)))
        self.assertNotIn('rpcRoof',result[0])
        self.assertIsNone(result[0]['rpcWalls'][0]);self.assertIsNone(result[0]['rpcWalls'][3])
        self.assertGreaterEqual(stats[0],1);self.assertEqual(stats[1],0)
        self.assertEqual(result[0]['rpcWalls'][1]['viewMask'],4)
    def test_foreground_building_occludes_rear_wall(self):
        rear=building()
        fore=building((.275,.29,.35,.71),height=23.)
        got,_,_=self.invoke([rear,fore],cams=CAM[:2])
        self.assertIsNone(got[0].get('rpcWalls',[None]*4)[3])
        self.assertIn('rpcRoof',got[0]) # the whole building is not simply discarded
    def test_pitched_roof_alignment(self):
        b=building(gabled=True)
        results,stats,img=self.invoke([b],cams=CAM[:2])
        self.assertEqual(stats[1],1)
        self.assertIn('rpcRoof',results[0])
        rr,mesh,prof=roof_mesh(*b)
        self.assertEqual(rr,3.)
        np.testing.assert_allclose(roof_z(mesh,np.array([[.50,.505],[.50,.35]])),[3.,0.],atol=1.e-5)
        self.assertGreater(self.block(img,results[0]['rpcRoof'])[:,:,:3].mean((0,1))[2],110.)
    def test_view_a_north_view_b_east_unobserved_south_and_west(self):
        result,stats,img=self.invoke(cams=((.05,3.8),(-3.9,.08)))
        r=result[0];south,west=r['rpcWalls'][2:]
        self.assertIsNone(south);self.assertIsNone(west)
        self.assertEqual(stats,(2,1))
        north,east=r['rpcWalls'][:2]
        self.assertEqual((north['views'],north['viewMask']), (1,1))
        self.assertEqual((east['views'],east['viewMask']), (1,2))
        self.assertEqual(north['pairCoverage'],0.)
        self.assertEqual(east['pairCoverage'],0.)
        n=self.block(img,north)[:,:,:3].mean((0,1))
        e=self.block(img,east)[:,:,:3].mean((0,1))
        self.assertGreater(n[0]-max(n[1:]),60.,n)
        self.assertGreater(min(e[1:])-e[0],55.,e)
        req,_=fixture(self.p,[building()],((.05,3.8),(-3.9,.08)))
        cameras=[]
        measured,support,_,_=load_views(req,self.p,cameras)
        self.assertGreater(support,3500)
        native=[{}]
        self.assertEqual(bind(req,native,measured,cameras,self.p),(2,1))
        self.assertEqual([q and q['viewMask'] for q in native[0]['rpcWalls']],[1,2,None,None])

    def test_panel_shape_from_parallax(self):
        got,_,_=self.invoke([building(panel=.8)],cams=CAM[:2])
        wall=got[0]['rpcWalls'][3]
        if 'depthGrid' in wall:
            from rpc_wall_detail import depth_at
            grid=np.array(wall['depthGrid']).reshape(7,9)
            self.assertGreater(depth_at(grid,np.array(.49),np.array(.51)),.43)
            self.assertGreaterEqual(grid.min(),-.05)
        else:
            self.assertEqual(wall['relief'],.8)
    def test_no_height_or_mask_overflow_does_not_bind(self):
        boxes=[building()];req,views=fixture(self.p,boxes)
        self.assertEqual(bind(req,[{}],np.full((512,512),np.nan),views,self.p),(0,0))
        self.assertEqual(bind({**req,'maskOverflow':True},[{}],reference_height(boxes),views,self.p),(0,0))
    def test_roughness_and_shape_evidence_are_bounded(self):
        g=np.broadcast_to(np.linspace(40,215,PIX)[None,:,None],(PIX,PIX,3))
        seen=np.ones((PIX,PIX),bool); seen[:2]=False
        packed,hint=pack_pixels(g,seen,(88,92,96))
        self.assertTrue(.70<=hint<=.94)
        np.testing.assert_array_equal(packed[2,2,:3],[88,92,96])
        zero=np.zeros((PIX,PIX))
        self.assertEqual(relief_gain((g,seen,zero+10,10,None,seen),(g,seen,zero,0,None,seen)),10.)
        self.assertLess(relief_gain((g*0,seen,zero+10,10,None,seen),(g,seen,zero,0,None,seen)),0.)
    def test_native_rpc_depth_and_texture(self):
        # Full plane sweep from raster files, not the truth height field.
        b=building(); req,_=fixture(self.p,[b])
        cameras=[]
        z,support,_,_=load_views(req,self.p,cameras)
        self.assertGreater(support,3500)
        r=[{}]
        stats=bind(req,r,z,cameras,self.p)
        self.assertGreaterEqual(stats[0],1)
        self.assertEqual(stats[1],1)

if __name__=='__main__':
    warnings.filterwarnings('ignore',category=rasterio.errors.NotGeoreferencedWarning)
    modes={'--fixture':CAM,'--fixture-duplicate':(CAM[0],CAM[0]),'--fixture-eight':CAM_EIGHT,'--fixture-weak':CAM_WEAK,'--fixture-epochs':CAM}
    if len(sys.argv)==3 and sys.argv[1] in modes:
        target=Path(sys.argv[2]);fixture(target,[building()],modes[sys.argv[1]])
        if sys.argv[1]=='--fixture-epochs':
            file=target/'17-65536-65536.json';data=json.loads(file.read_bytes())
            for i,v in enumerate(data['views']):v['captureDate']=['2020-07-11','2023-07-11','2026-07-11'][i]
            file.write_text(json.dumps(data))
        sys.exit()
    unittest.main()

