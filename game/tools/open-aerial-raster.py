"""Window an approved public OpenAerialMap visual COG. No full-scene import."""
import math
from pathlib import Path
from urllib.parse import urlsplit
import re
import sys

import numpy as np
import rasterio
from rasterio.enums import ColorInterp, Resampling
from rasterio.vrt import WarpedVRT
from rasterio.transform import from_bounds
from rasterio.warp import transform_bounds
from contextlib import ExitStack

HOSTS = {'oin-hotosm-prod.s3.us-east-1.amazonaws.com',
         'oin-hotosm-temp.s3.us-east-1.amazonaws.com'}


def render(source, coords, path, partial=False):
    with rasterio.Env(GDAL_DISABLE_READDIR_ON_OPEN='EMPTY_DIR',
                      CPL_VSIL_CURL_ALLOWED_EXTENSIONS='.tif,.tiff',
                      GDAL_HTTP_TIMEOUT='4', GDAL_HTTP_MAX_RETRY='0',
                      GDAL_CACHEMAX=48*1024*1024):
        with ExitStack() as stack:
            src=stack.enter_context(rasterio.open(source,sharing=False))
            if (src.driver!='GTiff' or src.count not in (3,4)
                or not src.crs or not src.is_tiled
                or tuple(src.colorinterp[:3])!=(ColorInterp.red,ColorInterp.green,ColorInterp.blue)
                or src.count==4 and src.colorinterp[-1]!=ColorInterp.alpha
                or any(a!='uint8' for a in src.dtypes[:3])):
                raise ValueError('Expected RGB8 tiled visual GeoTIFF')
            # A drone mosaic may have centimetre pixels but a display-sized
            # 512px patch needs only an appropriate internal COG overview.
            # Choose in native CRS so high latitudes cannot trigger huge reads.
            l,b,r,t=transform_bounds('EPSG:3857',src.crs,*coords,densify_pts=21)
            source_pixels=max((r-l)/src.res[0],(t-b)/src.res[1])
            factor=max(1.,source_pixels/640.)
            choices=[(d,i) for i,d in enumerate(src.overviews(1)) if d<=factor]
            if choices:
                _,i=max(choices)
                src=stack.enter_context(rasterio.open(source,sharing=False,overview_level=i))
            elif source_pixels>4800:
                raise ValueError('No suitable bounded COG overview')
            with WarpedVRT(src,crs='EPSG:3857',transform=from_bounds(*coords,512,512),width=512,height=512,
                           resampling=Resampling.bilinear,add_alpha=src.count==3) as view:
                rgb=view.read([1,2,3])
                if view.count!=4:
                    raise ValueError("No source coverage mask")
                valid=view.read(4)>=250
                if not partial and not np.all(valid):
                    raise ValueError('No continuous image coverage for entire patch')
                count=0
                for k in range(4):
                    row,col=divmod(k,2)
                    if not np.all(valid[row*256:(row+1)*256,col*256:(col+1)*256]):continue
                    count+=1
                    with rasterio.open(path/(str(k)+'.jpg'),'w',driver='JPEG',
                                       width=256,height=256,count=3,dtype='uint8',quality=92) as out:
                        out.write(rgb[:,row*256:(row+1)*256,col*256:(col+1)*256])


                if not count:raise ValueError("No complete native roof-evidence quadrant")

if __name__=='__main__':
    if len(sys.argv) not in (7,8) or len(sys.argv)==8 and sys.argv[7]!='--roof-parts':
        raise SystemExit('usage: URL west south east north output')
    u=urlsplit(sys.argv[1]);coords=tuple(map(float,sys.argv[2:6]))
    if (u.scheme!='https' or u.netloc not in HOSTS or u.query or u.fragment or
        not re.fullmatch(r'/[a-zA-Z0-9_./%(-]+\.tiff?',u.path,re.I) or '..' in u.path or
        re.search(r'%(2f|5c|2e)',u.path,re.I)):
        raise SystemExit('OpenAerialMap URL policy')
    if not all(math.isfinite(x) and abs(x)<=20037509 for x in coords) or not (0<coords[2]-coords[0]<=400 and 0<coords[3]-coords[1]<=400):
        raise SystemExit('OpenAerialMap patch bounds')
    render('/vsicurl/'+sys.argv[1],coords,Path(sys.argv[6]),partial=len(sys.argv)==8)
