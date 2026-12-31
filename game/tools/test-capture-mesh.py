"""Calibrated multi-angle physical rays of a box over textured ground."""
import math
import importlib.util
import pathlib
import tempfile
import unittest
import json
import subprocess
import sys
from copy import deepcopy
import cv2
import numpy as np
from capture_mesh import stereo_mesh

root=pathlib.Path(__file__).parent
S=importlib.util.spec_from_file_location('capture',root/'capture-reconstruct.py')
capture=importlib.util.module_from_spec(S);S.loader.exec_module(capture)
W,H=640,480
F=390.
N=2**17
P={'z':17,'x':65536,'y':65536}
RATIO=1.
DEST=np.array([0.,2.,1.35])
Q=np.meshgrid(np.arange(W),np.arange(H))
u,v=(Q[0]-W/2)/F,(Q[1]-H/2)/F

def rotation(o,dest=DEST):
    forward=(dest-o)/np.linalg.norm(dest-o)
    right=np.cross(forward,[0,0,1]);right/=np.linalg.norm(right)
    down=np.cross(forward,right)
    return np.column_stack((right,down,forward))

def fixture(distance=1.,location=(.5,.5),camera_origins=None,architectural=False):
    origin=capture.patch_to_ecef(*location,40,P)
    lon=((P['x']+location[0])/N*2-1)*math.pi
    lat=math.atan(math.sinh(math.pi*(1-2*(P['y']+location[1])/N)))
    up=np.array([math.cos(lat)*math.cos(lon),math.cos(lat)*math.sin(lon),math.sin(lat)])
    east=np.array([-math.sin(lon),math.cos(lon),0]);north=np.cross(up,east)
    enu=np.column_stack((east,north,up))
    k=[[F,0,W/2],[0,F,H/2],[0,0,1]]
    rng=np.random.default_rng(83)
    noise=rng.integers(0,256,(512,512),dtype='uint8')
    coarse=cv2.resize(cv2.GaussianBlur(noise,(11,11),2),(512,512))
    texture=(.68*cv2.GaussianBlur(noise,(3,3),.56)+.55*coarse-27.).astype('f4')
    imgs=[]; cameras=[]
    for viewpoint in (camera_origins or [[-.65,-8.2,6.2],[.65,-8.2,6.2]]):
        o=np.array(viewpoint)*distance
        c=rotation(o,DEST*distance)
        cameras.append({'K':k,'cameraToECEF':(enu@c).tolist(),'centerECEF':(origin+enu@o).tolist(),'distortion':[0]*5})
        rays=np.stack((u,v,np.ones_like(u)),axis=-1)@c.T
        nearest=np.full((H,W),np.inf); image=np.zeros((H,W,3),'u1')
        # Physical planar sides checked with independently calculated ray hits.
        def put(axis,level,normal,a,lo,hi,b,ls,hs,col):
            with np.errstate(divide='ignore',invalid='ignore'):
                depth=(level*distance-o[axis])/rays[...,axis]
                pts=(o+rays*depth[...,None])/distance
            keep=(depth>0)&(depth<nearest)&(rays[...,axis]*normal<0)&(pts[...,a]>=lo)&(pts[...,a]<=hi)&(pts[...,b]>=ls)&(pts[...,b]<=hs)
            xx=np.mod((pts[...,a][keep]+16)*32,512).astype('f4')
            yy=np.mod((pts[...,b][keep]+18)*32,512).astype('f4')
            ix,iy=np.floor(xx).astype(int),np.floor(yy).astype(int)
            ax,ay=xx-ix,yy-iy
            ix%=512;iy%=512 # float32 may round a wrapped 511.99999 up to 512
            jx,jy=(ix+1)%512,(iy+1)%512
            detail=((1.-ax)*texture[iy,ix]+ax*texture[iy,jx])*(1.-ay)+((1.-ax)*texture[jy,ix]+ax*texture[jy,jx])*ay
            if len(xx):
                detail=(detail-128.)*.67
                image[keep]=np.clip(np.asarray(col)+detail[:,None],12.,242.)
                nearest[keep]=depth[keep]
        put(2,0,1,0,-100,100,1,-100,100,(82,149,93))
        put(2,3.4,1,0,-2.5,2.5,1,1.2,5.7,(179,115,51))
        put(1,1.2,-1,0,-2.5,2.5,2,0,3.4,(86,123,185))
        put(0,-2.5,-1,1,1.2,5.7,2,0,3.4,(153,92,112))
        put(0,2.5,1,1,1.2,5.7,2,0,3.4,(218,175,48) if camera_origins else (153,92,112))
        if architectural:
            # Window patch has no depth. A physical projecting slab, on the
            # other hand, intersects the rays before the front wall does.
            at=(1.2*distance-o[1])/rays[...,1]
            xyz=(o+rays*at[...,None])/distance
            window=(abs(nearest-at)<1.e-5)&(xyz[...,0]>.55)&(xyz[...,0]<1.62)&(xyz[...,2]>1.32)&(xyz[...,2]<2.40)
            image[window]=(image[window]*.35+np.array([32.,26.,16.])).astype('u1')
            put(2,1.25,1,0,-1.95,-.15,1,.78,1.2,(195,190,170))
            put(1,.78,-1,0,-1.95,-.15,2,1.07,1.25,(195,190,170))
        imgs.append(image)
    return {'schema':2,'imageSize':[W,H],'mesh':True,'patch':P,'poseErrorM':2.5,
            'left':cameras[0],'right':cameras[1],'grids':[],**({'origins':cameras} if camera_origins else {})},imgs,span()

def span():
    return 40075016.68557849/131072

class CaptureMesh(unittest.TestCase):
    def test_measured_ground_roof_and_vertical_wall_survive(self):
        doc,imgs,sz=fixture()
        data=capture.stereo(doc,*imgs)
        out=stereo_mesh(doc,data,capture.ecef_to_patch)
        self.assertIsNotNone(out)
        self.assertGreater(len(out['triangles']),360)
        self.assertLessEqual(len(out['triangles']),2048)
        self.assertLessEqual(len(out['vertices']),1536)
        self.assertEqual(data['stats']['poseUncertaintyM'],2.5)
        self.assertLess(data['stats']['maxDepthEnvelopeM'],1.5)
        v=np.asarray(out['vertices'])
        cols=v[:,3:].astype(int)
        ground=(cols[:,1]-cols[:,0]>45)&(cols[:,1]-cols[:,2]>45)
        roof=(cols[:,0]-cols[:,1]>45)&(cols[:,1]-cols[:,2]>45)
        wall=(cols[:,2]-cols[:,1]>45)&(cols[:,1]-cols[:,0]>24)
        self.assertGreater(ground.sum(),50)
        self.assertGreater(roof.sum(),15)
        self.assertGreater(wall.sum(),15)
        # Ground and roof truth flat; wall truth is vertical, not a height-map.
        self.assertLess(float(np.median(abs(v[ground,2]-40))),.1)
        self.assertLess(float(np.median(abs(v[roof,2]-43.4))),.1)
        self.assertLess(float(np.median(abs((.5-v[wall,1])*sz-1.2))),.18)
        self.assertGreater(np.ptp(v[wall,2]),2.)
        tri=np.asarray(out['triangles'])
        self.assertFalse(((ground[tri].any(axis=1))&(roof[tri].any(axis=1))).any())
        self.assertTrue(any(wall[tri].all(axis=1)))
        self.assertTrue(any(roof[tri].all(axis=1)))
        self.assertEqual(out['colorSource'],'visible-reference-camera-srgb')
    def test_sensitive_narrow_visible_wall(self):
        # Oblique physical images, not a painted mock mesh. First produce
        # the accepted reciprocal matches exactly as the normal stereo worker,
        # then exercise the narrow-field subdivision used by cropped sources.
        doc,imgs,sz=fixture(camera_origins=[[3.5,-4,14],[4.8,-3.85,14]])
        data=capture.stereo(doc,*imgs)
        doc['framing']='image-crop-v1'
        m=stereo_mesh(doc,data,capture.ecef_to_patch,save_texture=lambda _:True)
        v=np.asarray(m['vertices']);tri=np.asarray(m['triangles']);color=v[tri][:,:,3:]
        wall=((color[:,:,2]-color[:,:,1]>30)&(color[:,:,1]-color[:,:,0]>13)).all(axis=1)
        ground=((color[:,:,1]-color[:,:,0]>45)&(color[:,:,1]-color[:,:,2]>45))
        roof=((color[:,:,0]-color[:,:,1]>35)&(color[:,:,1]-color[:,:,2]>32))
        self.assertGreaterEqual(wall.sum(),35)
        self.assertGreaterEqual(len(set(np.flatnonzero(wall))&set(m['texturedFaces'])),6)
        self.assertLess(float(np.quantile(abs((.5-v[tri[wall]][:,:,1])*sz-1.2),.9)),.075)
        self.assertGreater(m['observedWallRefinementFaces'],0)
        self.assertFalse((wall&ground.any(axis=1)).any())
        self.assertFalse((ground.any(axis=1)&roof.any(axis=1)).any())
        self.assertEqual(len({tuple(sorted(t)) for t in m['triangles']}),len(m['triangles']))
        # Let the photo colors remain unchanged but invalidate the reference
        # witness for all visible blue pixels: they cannot make a side mesh.
        mask=(data['image'][:,:,2].astype(int)-data['image'][:,:,1]>30)&(data['image'][:,:,1].astype(int)-data['image'][:,:,0]>13)
        cells=data['reciprocal'].copy();cells[mask]=-1
        no=stereo_mesh(doc,{**data,'reciprocal':cells},capture.ecef_to_patch)
        self.assertIsNotNone(no)
        recovered=np.asarray(no['vertices'])[:,3:]
        self.assertFalse(((recovered[:,2]-recovered[:,1]>30)&(recovered[:,1]-recovered[:,0]>13)).any())

    def test_structure_keeps_window_pixels_and_observed_balcony_relief(self):
        for cams,want_window,want_slab in (
          ([[3.5,-4,14],[4.8,-3.85,14]],7,0),
          ([[-.65,-8.2,6.2],[.65,-8.05,6.2]],1,8)):
            doc,imgs,span=fixture(camera_origins=cams,architectural=True)
            data=capture.stereo(doc,*imgs)
            doc['framing']='image-crop-v1'
            m=stereo_mesh(doc,data,capture.ecef_to_patch,save_texture=lambda _:True)
            v=np.asarray(m['vertices'])
            pts=np.array([(v[:,0]-.5)*span,(.5-v[:,1])*span,v[:,2]-40]).T
            u,q,z=pts.T
            window=(abs(q-1.2)<.16)&(u>=.55)&(u<=1.62)&(z>=1.32)&(z<=2.4)
            slab=(u>=-1.95)&(u<=-.15)&(q>=.65)&(q<1.16)&(z>=1.)&(z<1.4)
            faces=np.asarray(m['triangles'])
            self.assertGreaterEqual(window[faces].all(axis=1).sum(),want_window)
            self.assertGreaterEqual(slab[faces].all(axis=1).sum(),want_slab)
            self.assertTrue(m['texturedFaces'])
    def test_colour_is_bound_to_reciprocal_rays_not_added_as_paint(self):
        doc,imgs,_=fixture()
        data=capture.stereo(doc,*imgs)
        seen=[]
        mesh=stereo_mesh(doc,data,capture.ecef_to_patch,save_witness=lambda m,p:seen.append(p.copy()))
        self.assertEqual(mesh['sourceColourBasis'],'rectified-observed-vertices-v1')
        self.assertEqual(mesh['sourceColourFaces'],list(range(len(mesh['triangles']))))
        xx,yy=seen[0].T
        target=data['reciprocal'][yy,xx]
        self.assertTrue((target>=0).all())
        right=target[np.asarray(mesh['triangles'])]
        self.assertTrue(np.all(np.diff(np.sort(right,axis=1),axis=1)>0))
        self.assertTrue(np.array_equal(np.asarray(mesh['vertices'])[:,3:],data['image'][yy,xx]))
        # The same valid-shaped input without independent source addresses
        # cannot produce polygons. Duplicate matches also cannot masquerade.
        for invalid in (-1,0,data['valid'].size):
            corrupt={**data,'reciprocal':np.full_like(data['reciprocal'],invalid)}
            self.assertIsNone(stereo_mesh(doc,corrupt,capture.ecef_to_patch))
        with self.assertRaisesRegex(ValueError,'appearance'):
            stereo_mesh(doc,{**data,'reciprocal':None},capture.ecef_to_patch)
    def test_requested_accurate_depth_band(self):
        doc,imgs,_=fixture()
        doc['depthRangeM']=[4.5,22.]
        data=capture.stereo(doc,*imgs)
        self.assertGreater(data['stats']['acceptedPixels'],10000)
        doc['depthRangeM']=[80.,120.]
        with self.assertRaisesRegex(ValueError,'contradicts'):capture.stereo(doc,*imgs)
    def test_patch_overlap_halo_and_no_hidden_fill(self):
        doc,imgs,_=fixture(location=(.997,.5))
        data=capture.stereo(doc,*imgs)
        m=stereo_mesh(doc,data,capture.ecef_to_patch)
        self.assertIsNotNone(m)
        v=np.asarray(m['vertices'])
        self.assertTrue((v[:,0]>1).any())
        self.assertTrue((v[:,0]<=1.035).all())
        bad={**data,'valid':data['valid'].copy()}
        bad['valid'][:]=False
        self.assertIsNone(stereo_mesh(doc,bad,capture.ecef_to_patch))
        legacy=deepcopy(doc);legacy['schema']=1
        m=stereo_mesh(legacy,data,capture.ecef_to_patch)
        self.assertTrue(all(0<=q[0]<=1 for q in m['vertices']))
    def test_aerial_baseline_beyond_legacy_limit(self):
        location=capture.patch_to_ecef(.5,.5,40.,P)
        lon=math.pi/N
        lat=math.atan(math.sinh(-math.pi/N))
        up=np.array([math.cos(lat)*math.cos(lon),math.cos(lat)*math.sin(lon),math.sin(lat)])
        east=np.array([-math.sin(lon),math.cos(lon),0.]);north=np.cross(up,east)
        rot=np.column_stack((east,-north,-up))
        altitude=260.
        shift=179
        baseline=altitude*shift/F
        self.assertGreater(baseline,100.)
        k=[[F,0,W/2],[0,F,H/2],[0,0,1]]
        cam=lambda pt:{'K':k,'cameraToECEF':rot.tolist(),'centerECEF':pt.tolist(),'distortion':[0]*5}
        o=location+altitude*up
        doc={'schema':2,'mesh':True,'patch':P,'poseErrorM':2.5,'left':cam(o),'right':cam(o+baseline*east)}
        rng=np.random.default_rng(15)
        texture=cv2.GaussianBlur(rng.integers(0,256,(H,W+shift,3),dtype='u1'),(3,3),.6)
        l,r=texture[:,:W].copy(),texture[:,shift:shift+W].copy()
        data=capture.stereo(doc,l,r)
        m=stereo_mesh(doc,data,capture.ecef_to_patch)
        self.assertIsNotNone(m)
        self.assertGreater(len(m['triangles']),300)
        self.assertLess(data['stats']['maxDepthEnvelopeM'],1.5)
        self.assertLess(float(np.median(abs(np.asarray(m['vertices'])[:,2]-40))),.15)
        doc.update(schema=1,poseErrorM=.1)
        with self.assertRaisesRegex(ValueError,'baseline'):capture.stereo(doc,l,r)

    def test_vertical_epipolar_pair_and_reverse_reference(self):
        # The exact same physical ground plane, with north/south baseline.
        center=capture.patch_to_ecef(.5,.5,40.,P)
        lon=math.pi/N;lat=math.atan(math.sinh(-math.pi/N))
        up=np.array([math.cos(lat)*math.cos(lon),math.cos(lat)*math.sin(lon),math.sin(lat)])
        east=np.array([-math.sin(lon),math.cos(lon),0.]);north=np.cross(up,east)
        rot=np.column_stack((east,-north,-up))
        k=[[F,0,W/2],[0,F,H/2],[0,0,1]]
        cam=lambda pt:{'K':k,'cameraToECEF':rot.tolist(),'centerECEF':pt.tolist(),'distortion':[0]*5}
        depth=18.;disparity=56;o=center+depth*up
        rng=np.random.default_rng(324)
        tex=cv2.GaussianBlur(rng.integers(0,256,(H+disparity,W,3),dtype='u1'),(3,3),.6)
        l,r=tex[:H].copy(),tex[disparity:disparity+H].copy()
        a,b=cam(o),cam(o-north*depth*disparity/F)
        for reverse in (False,True):
            req={'schema':2,'mesh':True,'patch':P,'poseErrorM':.2,
                 'left':b if reverse else a,'right':a if reverse else b}
            data=capture.stereo(req,r if reverse else l,l if reverse else r)
            self.assertEqual(data['stats']['rectificationAxis'],'vertical')
            self.assertEqual(data['stats']['referenceMirrored'],reverse)
            mesh=stereo_mesh(req,data,capture.ecef_to_patch)
            self.assertGreater(len(mesh['vertices']),150)
            self.assertEqual(mesh['sourceColourFaces'],list(range(len(mesh['triangles']))))
            self.assertLess(float(np.median(abs(np.asarray(mesh['vertices'])[:,2]-40))),.15)
    def test_python_entry_point(self):
        doc,imgs,_=fixture()
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d)
            (p/'capture.json').write_text(json.dumps(doc))
            for name,image in zip(('left.png','right.png'),imgs):
                cv2.imwrite(str(p/name),image[...,::-1])
            subprocess.check_call([sys.executable,'-B',str(root/'capture-reconstruct.py'),
                *(str(p/n) for n in ('capture.json','left.png','right.png','output.json','atlas.jpg'))])
            out=json.loads((p/'output.json').read_text())
            self.assertIn('captureMesh',out)
            self.assertGreater(out['stats']['meshTriangles'],360)
            self.assertEqual(out['stats']['meshSourceColourFaces'],out['stats']['meshTriangles'])

class FineHalfSelection(unittest.TestCase):
    def test_refining_a_half_cell_never_overlays_the_verified_half(self):
        from capture_mesh import _missing_half
        xi=yi=np.array([0,10],dtype='i4')
        nw=[[1,1],[2,1],[1,2]]
        se=[[9,9],[7,9],[9,7]]
        sw=[[1,9],[3,9],[1,7]]
        ne=[[9,1],[9,3],[7,1]]
        crossing=[[1,1],[9,1],[2,9]]
        examples=[(0,se,nw),(1,nw,se),(2,ne,sw),(3,sw,ne)]
        for code,allowed,blocked in examples:
            a=np.asarray([allowed,blocked,crossing])
            self.assertEqual(_missing_half(a,xi,yi,np.array([code])).tolist(),[True,False,False])
        # A fully uncovered cell can use any separately proven fine triangle.
        self.assertTrue(_missing_half(np.array([crossing]),xi,yi,np.array([-1])).all())

if __name__=='__main__':unittest.main()
