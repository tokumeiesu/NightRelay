from importlib.util import spec_from_file_location,module_from_spec
from pathlib import Path
import json,tempfile,sys
import numpy as np
import rasterio
from rasterio.rpc import RPC
from rasterio.transform import RPCTransformer
from rasterio.windows import Window
from rpc_chip import prepare_raw_chip
from satellite_rpc import load_views
from rpc_faces import bind
spec=spec_from_file_location('test_rpc_faces',Path(__file__).with_name('test-rpc-faces.py'))
f=module_from_spec(spec);spec.loader.exec_module(f)

def make_raw(root):
    req,_=f.fixture(root,[f.building()])
    path=root/'17-65536-65536.json'
    raw=json.loads(path.read_text())
    r0,c0=884,924
    for view in raw['views']:
        thumb=root/view['file']
        with rasterio.open(thumb) as a:
            pix=a.read();gt=a.rpcs.to_gdal()
        gt['LINE_OFF']=str(float(gt['LINE_OFF'])+r0)
        gt['SAMP_OFF']=str(float(gt['SAMP_OFF'])+c0)
        large=root/('raw-'+view['file'])
        with rasterio.Env(GDAL_TIFF_INTERNAL_MASK=True):
            with rasterio.open(large,'w',driver='GTiff',tiled=True,compress='deflate',width=3072,height=2600,count=3,dtype='uint8') as a:
                a.write(pix,window=Window(c0,r0,640,640));a.update_tags(ns='RPC',**gt)
        view.update(file=large.name,sha256=f.sha(large),kind='raw-geotiff')
    path.write_text(json.dumps(raw),encoding='utf8');req['views']=f.sha(path)
    return req,raw

if __name__=='__main__':
    if len(sys.argv)>1:
        make_raw(Path(sys.argv[1]));raise SystemExit(0)
    with tempfile.TemporaryDirectory() as d:
        root=Path(d)
        req,raw=make_raw(root)
        item=raw['views'][0]
        chip,rgb,mask,_=prepare_raw_chip(root/item['file'],item['sha256'],req,1,28)
        assert 128<=min(rgb.shape[:2])<=max(rgb.shape[:2])<=2048 and mask.mean()>.95
        with rasterio.open(root/item['file']) as a:r=a.rpcs
        dataset=([.001,.0015,.002],[-.001,-.0014,-.0017],[4.,13.,18.])
        with RPCTransformer(chip) as b,RPCTransformer(r) as a:
            x=np.array(a.rowcol(*dataset[:2],zs=dataset[-1],op=np.positive))
            y=np.array(b.rowcol(*dataset[:2],zs=dataset[-1],op=np.positive))
            offset=(x-y).mean(1)
            assert np.abs(x-y-offset[:,None]).max()<1.e-7
            assert np.all(offset>800.)
        cameras=[]
        elevation,support,_,credit=load_views(req,root,cameras)
        assert 'RPC stereo' in credit and support>3500
        rows=[{}]
        walls,roofs=bind(req,rows,elevation,cameras,root)
        assert walls>0 and roofs==1
        assert rows[0]['rpcWalls'][1]['viewMask']==4
        assert (root/'rpc-faces.png').stat().st_size>2000
        try:prepare_raw_chip(root/item['file'],'0'*64,req,1,28)
        except ValueError as e:assert 'hash' in str(e)
        else:raise AssertionError('tampered input was accepted')
    print('PASS large original RPC inputs are cropped, pose preserved and observed wall/roof RGB reaching the normal atlas')
