from tempfile import TemporaryDirectory
from pathlib import Path
import numpy as np
import rasterio
from rasterio.transform import from_bounds
from importlib.util import spec_from_file_location, module_from_spec
spec=spec_from_file_location('sentinel_raster',Path(__file__).with_name('sentinel-raster.py'));m=module_from_spec(spec);spec.loader.exec_module(m)
with TemporaryDirectory() as d:
    src=Path(d)/'fixture.tif';dst=Path(d)/'tile.jpg';box=(-1000,-1000,1000,1000)
    data=np.zeros((3,512,512),dtype='uint8');data[0]=40;data[1]=100;data[2]=180
    with rasterio.open(src,'w',driver='GTiff',width=512,height=512,count=3,dtype='uint8',crs='EPSG:3857',transform=from_bounds(*box,512,512)) as f:f.write(data)
    m.render(str(src),(-500,-500,500,500),str(dst))
    with rasterio.open(dst) as f:
        assert f.width==256 and f.height==256 and f.count==3
        assert np.abs(f.read().astype(float).mean(axis=(1,2))-[40,100,180]).max()<5
print('PASS real Rasterio/GDAL local RGB GeoTIFF -> cropped JPEG')
