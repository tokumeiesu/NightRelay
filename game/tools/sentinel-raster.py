"""Bounded Sentinel-2 COG tile renderer using Rasterio's bundled GDAL.
No full-scene download; /vsicurl reads source blocks. No user credentials.
"""
import sys
from urllib.parse import urlsplit
import rasterio
from rasterio.vrt import WarpedVRT
from rasterio.transform import from_bounds
from rasterio.enums import Resampling

def render(source, bounds, output):
    with rasterio.Env(GDAL_DISABLE_READDIR_ON_OPEN='EMPTY_DIR', CPL_VSIL_CURL_ALLOWED_EXTENSIONS='.tif', GDAL_HTTP_TIMEOUT='20', GDAL_HTTP_MAX_RETRY='1', GDAL_CACHEMAX=64*1024*1024):
        with rasterio.open(source) as src:
            if src.count < 3 or any(src.dtypes[i] != 'uint8' for i in range(3)):
                raise ValueError('Expected RGB uint8 visual COG')
            with WarpedVRT(src, crs='EPSG:3857', transform=from_bounds(*bounds,256,256), width=256,height=256,resampling=Resampling.bilinear) as vrt:
                rgb=vrt.read([1,2,3],masked=True)
                if rgb.mask.any():
                    # Avoid replacing usable parent imagery with a black nodata patch.
                    raise ValueError('Missing RGB coverage')
                with rasterio.open(output,'w',driver='JPEG',width=256,height=256,count=3,dtype='uint8',quality=90) as dst:
                    dst.write(rgb.data)

def render_tiles(url, level, coords, out):
    from pathlib import Path
    u=urlsplit(url)
    if u.scheme!='https' or u.netloc not in ('sentinel-cogs.s3.us-west-2.amazonaws.com','sentinel-cogs.s3.amazonaws.com') or u.query or u.fragment or not u.path.endswith('.tif'):
        raise ValueError('Invalid COG URL')
    if not 12<=level<=14 or len(coords)>1024:
        raise ValueError('Invalid tile level')
    cells=[tuple(map(int,p.split(','))) for p in coords.split(';')]
    if not 1<=len(cells)<=36 or not all(len(p)==2 and all(0<=v<2**level for v in p) for p in cells):
        raise ValueError('Invalid tile batch')
    half=20037508.342789244
    span=2*half/(2**level)
    with rasterio.Env(GDAL_DISABLE_READDIR_ON_OPEN='EMPTY_DIR', CPL_VSIL_CURL_ALLOWED_EXTENSIONS='.tif',
                      GDAL_HTTP_TIMEOUT='12', GDAL_HTTP_MAX_RETRY='1', GDAL_CACHEMAX=64*1024*1024):
        with rasterio.open('/vsicurl/'+url) as src:
            if src.count<3 or any(dt!='uint8' for dt in src.dtypes[:3]):
                raise ValueError('Expected RGB uint8 visual COG')
            for x,y in cells:
                west,north=x*span-half,half-y*span
                affine=from_bounds(west,north-span,west+span,north,256,256)
                try:
                    with WarpedVRT(src,crs='EPSG:3857',transform=affine,width=256,height=256,
                                   resampling=Resampling.bilinear,add_alpha=src.count==3) as vrt:
                        rgb=vrt.read([1,2,3],masked=True)
                        if rgb.mask.any() or vrt.dataset_mask().min()==0:
                            continue
                    path=Path(out)/f'{x}-{y}.jpg'
                    with rasterio.open(path,'w',driver='JPEG',width=256,height=256,count=3,dtype='uint8',quality=92) as dst:
                        dst.write(rgb.data)
                except rasterio.errors.RasterioError:
                    continue

if __name__=='__main__':
    if len(sys.argv)==6 and sys.argv[1]=='--tiles':
        render_tiles(sys.argv[2],int(sys.argv[3]),sys.argv[4],sys.argv[5])
        raise SystemExit(0)
    if len(sys.argv)!=7: raise SystemExit('usage: URL west south east north output')
    u=urlsplit(sys.argv[1]);bounds=tuple(map(float,sys.argv[2:6]))
    if u.scheme!='https' or u.netloc not in ('sentinel-cogs.s3.us-west-2.amazonaws.com','sentinel-cogs.s3.amazonaws.com') or u.query or u.fragment or not u.path.endswith('.tif'): raise SystemExit('Invalid COG URL')
    if not all(-20037509<=x<=20037509 for x in bounds) or not bounds[0]<bounds[2] or not bounds[1]<bounds[3]: raise SystemExit('Invalid bounds')
    render('/vsicurl/'+sys.argv[1],bounds,sys.argv[6])
