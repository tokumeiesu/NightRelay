"""Proven source pixels and mesh UVs (raw synthetic camera rays, not fake RGB)."""
from pathlib import Path
import json
import runpy
import subprocess
import sys
import tempfile
import unittest

import cv2
import numpy as np

from capture_photo import with_photo,BASIS
from capture_mesh import stereo_mesh

root=Path(__file__).parent
fixture=runpy.run_path(str(root/'test-capture-mesh.py'))
capture=fixture['capture']


class CapturePhoto(unittest.TestCase):
    def test_lossless_reference_rgb_and_non_generated_texture(self):
        doc,pair,_=fixture['fixture']()
        data=capture.stereo(doc,*pair)
        original=stereo_mesh(doc,data,capture.ecef_to_patch)
        saved=[]
        mesh=stereo_mesh(doc,data,capture.ecef_to_patch,save_texture=lambda a:(saved.append(a) or True))
        self.assertEqual(mesh['vertices'],original['vertices'])
        self.assertEqual(mesh['triangles'],original['triangles'])
        self.assertEqual(mesh['sourceColourFaces'],original['sourceColourFaces'])
        self.assertTrue(set(mesh['texturedFaces']).issubset(mesh['sourceColourFaces']))
        self.assertEqual(mesh['textureBasis'],BASIS)
        self.assertGreater(len(mesh['texturedFaces']),450)
        self.assertGreater(mesh['texturePixels'],60000)
        self.assertEqual(len(mesh['uvDepth']),len(mesh['vertices']))
        self.assertEqual(len(mesh['uv']),len(mesh['vertices']))
        pixels=saved[0]
        x,y,w,h=mesh['textureWindow']
        mask=pixels[:,:,3]==255
        self.assertTrue(np.isin(pixels[:,:,3],[0,255]).all())
        self.assertEqual(mask.sum(),mesh['texturePixels'])
        self.assertEqual(mesh['sourceSize'],[data['image'].shape[1],data['image'].shape[0]])
        self.assertTrue(data['valid'][y:y+h,x:x+w][mask].all())
        self.assertTrue(np.array_equal(pixels[mask,:3],data['image'][y:y+h,x:x+w][mask]))
        self.assertFalse(np.any(pixels[~mask]))
        # Native texel coordinates corresponding to each geometry vertex.
        uv=np.asarray(mesh['uv'])
        xx,yy=np.rint(uv*np.array([w,h])-.5).astype(int).T
        self.assertTrue(np.array_equal(data['image'][y+yy,x+xx],np.asarray(mesh['vertices'])[:,3:]))
    def test_invalid_sky_and_occlusion_all_taps_even_inside_triangle(self):
        w,h=64,64
        yy,xx=np.mgrid[:h,:w]
        positions=np.asarray([[6,6],[6,29],[29,6],[29,29],[36,8],[36,51],[54,8],[54,51]])
        z=np.full(len(positions),5.)
        geom={'vertices':[[0,0,0,50,100,180]]*8,'triangles':[[0,1,2],[2,1,3],[4,5,6],[6,5,7]]}
        image=np.full((h,w,3),[168,73,53],'u1')
        valid=np.ones((h,w),bool)
        depth=np.full((h,w),5.)
        valid[17:19,17:19]=False # invalid sky hole with a valid triangle's plane around it
        depth[25:28,45:48]=2.4 # nearer occluder, never repaint onto the far surface
        image[~valid]=[0,160,255]
        image[depth<3]=[81,252,91]
        saved=[]
        m=with_photo(geom.copy(),positions,z,image,depth,valid,lambda a:(saved.append(a) or True))
        self.assertIn('texturedFaces',m)
        a=saved[0]
        l,t,k,b=m['textureWindow']
        self.assertEqual(a[16-t:20-t,16-l:20-l,3].sum(),0)
        self.assertEqual(a[24-t:29-t,44-l:49-l,3].sum(),0)
        self.assertFalse(np.any(a[:,:,1][a[:,:,3]>0]==252))
        failed=with_photo(geom.copy(),positions,z,image,np.full((h,w),2.4),valid,lambda a:self.fail('unsupported source written'))
        self.assertNotIn('texturePixels',failed)
    def test_measured_small_fragments_keep_exact_photo_without_crossing_occluder(self):
        shape=(64,64)
        flat=[[6,6],[6,29],[29,6],[29,29],[35,34],[35,57],[56,34],[56,57]]
        tiny=[[38,12],[40,12],[38,14],[48,12],[50,12],[48,14]]
        pts=np.array(flat+tiny,dtype='i4')
        surface={'triangles':[[0,1,2],[2,1,3],[4,5,6],[6,5,7],[8,9,10],[11,12,13]],
                 'vertices':[[0,0,0,40,50,60]]*len(pts)}
        im=np.full((*shape,3),[40,50,60],'u1')
        im[11:16,37:41]=[121,193,23]
        im[11:16,47:51]=[224,23,212]
        z=np.full(shape,5.)
        z[13,49]=2.4
        saved=[]
        mesh=with_photo(surface,pts,np.full(len(pts),5.),im,z,np.ones(shape,bool),lambda a:(saved.append(a) or True))
        self.assertIn(4,mesh['texturedFaces']) # six original supported texels
        self.assertNotIn(5,mesh['texturedFaces']) # same dimensions, occluded
        tex=saved[0]
        self.assertEqual(np.count_nonzero(np.all(tex==[121,193,23,255],axis=2)),6)
        self.assertEqual(np.count_nonzero(np.all(tex==[224,23,212,255],axis=2)),0)
    def test_shape_exists_when_texture_write_refused(self):
        doc,img,_=fixture['fixture']()
        data=capture.stereo(doc,*img)
        a=stereo_mesh(doc,data,capture.ecef_to_patch,save_texture=lambda _:False)
        self.assertGreater(len(a['triangles']),360)
        self.assertNotIn('uv',a)
        self.assertNotIn('texturePixels',a)
    def test_cli_lossless_rgba_and_separate_output(self):
        doc,img,_=fixture['fixture']()
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)
            (p/'capture.json').write_text(json.dumps(doc))
            for name,a in zip(('left.png','right.png'),img):
                cv2.imwrite(str(p/name),a[...,::-1])
            cmd=[sys.executable,'-B',str(root/'capture-reconstruct.py'),
                 *(str(p/n) for n in ('capture.json','left.png','right.png','output.json','atlas.jpg','photo.png'))]
            subprocess.check_call(cmd)
            reply=json.loads((p/'output.json').read_text())
            tex=cv2.imread(str(p/'photo.png'),cv2.IMREAD_UNCHANGED)
            self.assertEqual(tex.shape[2],4)
            self.assertGreater(int((tex[:,:,3]>0).sum()),60000)
            self.assertFalse((p/'atlas.jpg').exists())
            self.assertEqual(reply['stats']['meshTexturePixels'],int((tex[:,:,3]>0).sum()))
            untouched=(p/'photo.png').read_bytes()
            subprocess.check_call(cmd)
            clean=json.loads((p/'output.json').read_text())
            self.assertNotIn('uv',clean['captureMesh'])
            self.assertEqual((p/'photo.png').read_bytes(),untouched)

if __name__=='__main__':unittest.main()
