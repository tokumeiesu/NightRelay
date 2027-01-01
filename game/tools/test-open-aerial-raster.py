from importlib.util import spec_from_file_location, module_from_spec
from pathlib import Path
import tempfile
import numpy as np
import rasterio
from rasterio.enums import ColorInterp
from rasterio.transform import from_bounds
spec=spec_from_file_location('oam_raster',Path(__file__).with_name('open-aerial-raster.py'))
m=module_from_spec(spec);spec.loader.exec_module(m)
rgb=np.broadcast_to(np.array([45,93,166,255],dtype='u1')[:,None,None],(4,1024,1024)).copy()
with tempfile.TemporaryDirectory() as out:
    root=Path(out)
    for holes in [False,True]:
        if holes:rgb[3,512:570,500:600]=0
        p=root/(str(holes)+'.tif')
        with rasterio.open(p,'w',driver='GTiff',tiled=True,dtype='uint8',count=4,width=1024,height=1024,
             crs='EPSG:3857',transform=from_bounds(0,0,300,300,1024,1024),photometric='RGB') as f:
            f.colorinterp=(ColorInterp.red,ColorInterp.green,ColorInterp.blue,ColorInterp.alpha)
            f.write(rgb)
        if holes:
            try:m.render(str(p),(20,20,270,270),root)
            except ValueError as err:assert 'continuous image' in str(err)
            else:raise AssertionError('NoData was accepted as dark imagery')
        else:
            m.render(str(p),(20,20,270,270),root)
            for i in range(4):
                with rasterio.open(root/(str(i)+'.jpg')) as child:
                    assert (child.width,child.height)==(256,256)
                    assert np.max(np.abs(child.read()[:,90,100].astype('f4')-rgb[:3,0,0]))<4
print('PASS actual OAM COG rendering with 4 correctly coloured JPEG children; missing pixels rejected')
