"""Window an approved, almost-nadir/oblique raw RPC GeoTIFF without guessing pose."""
import hashlib
from rasterio.rpc import RPC
from pathlib import Path

import numpy as np
import rasterio
from rasterio.enums import ColorInterp, Resampling
from rasterio.transform import RPCTransformer
from rasterio.windows import Window


def prepare_raw_chip(path, expected_hash, req, low, high):
    f=Path(path)
    if not f.is_file() or f.is_symlink() or not 1<=f.stat().st_size<=256*1024*1024:
        raise ValueError('raw image size or type')
    # The RPC still has to be embedded in the exact source bytes. Sidecars
    # must not be allowed to change the calibration silently.
    with rasterio.Env(GDAL_DISABLE_READDIR_ON_OPEN='EMPTY_DIR', GDAL_PAM_ENABLED='NO'):
        started=f.stat()
        h=hashlib.sha256()
        with f.open('rb') as ins:
            total=0
            while block:=ins.read(1048576):
                total+=len(block)
                if total>256*1024*1024:
                    raise ValueError('raw image size')
                h.update(block)
        if h.hexdigest()!=expected_hash:
            raise ValueError('raw image hash')
        with rasterio.open(f,driver='GTiff',sharing=False) as src:
            rpc=src.rpcs
            if not rpc or src.driver!='GTiff' or not 128<=min(src.width,src.height) or max(src.width,src.height)>240000:
                raise ValueError('raw embedded RPC and valid dimensions required')
            try:
                channels=[src.colorinterp.index(c)+1 for c in (ColorInterp.red,ColorInterp.green,ColorInterp.blue)]
            except ValueError:
                if src.count!=3:
                    raise ValueError('raw RGB band mapping unavailable') from None
                channels=[1,2,3]
            # Avoid silently stretching 16-bit radiometry differently between
            # two captures. A future provider adapter can normalize a known
            # gain under the source's calibration and licence.
            if any(src.dtypes[i-1]!='uint8' for i in channels):
                raise ValueError('raw RGB8 required')
            local=np.linspace(0,1,7)
            x,y=np.meshgrid(req['x']+local,req['y']+local)
            lon=(x.ravel()/131072)*360-180
            lat=np.degrees(np.arctan(np.sinh(np.pi*(1-2*y.ravel()/131072))))
            xs=[];ys=[];percent=0.
            with RPCTransformer(rpc) as project:
                for z in np.linspace(low,high,7):
                    row,col=project.rowcol(lon,lat,zs=np.full(lon.shape,z),op=np.positive)
                    row,col=np.array(row),np.array(col)
                    valid=np.isfinite(row)&np.isfinite(col)
                    percent=max(percent,np.mean(valid&(row>=0)&(row<src.height)&(col>=0)&(col<src.width)))
                    xs.extend(col[valid]);ys.extend(row[valid])
            if percent<.25 or not xs:
                raise ValueError('raw image does not cover requested patch')
            left=max(0,int(np.floor(min(xs)))-12);top=max(0,int(np.floor(min(ys)))-12)
            right=min(src.width,int(np.ceil(max(xs)))+12);bottom=min(src.height,int(np.ceil(max(ys)))+12)
            width,height=right-left,bottom-top
            if min(width,height)<128 or max(width,height)>16384:
                raise ValueError('raw patch coverage or projection unsupported')
            scale=min(1.,2048/max(width,height))
            w,h=int(round(width*scale)),int(round(height*scale))
            if min(w,h)<128:
                raise ValueError('raw patch resolution too low')
            win=Window(left,top,width,height)
            rgb=src.read(channels,window=win,out_shape=(3,h,w),resampling=Resampling.bilinear)
            mask=src.dataset_mask(window=win,out_shape=(h,w),resampling=Resampling.nearest)>0
            sx,sy=w/width,h/height
            # Rasterio/GDAL's RPC coordinates outside RPCTransformer use
            # zero-based pixel centres; resize around the pixel centre.
            rpc=RPC.from_gdal({**rpc.to_gdal(),
                'SAMP_OFF':str((rpc.samp_off-left+.5)*sx-.5),'LINE_OFF':str((rpc.line_off-top+.5)*sy-.5),
                'SAMP_SCALE':str(rpc.samp_scale*sx),'LINE_SCALE':str(rpc.line_scale*sy)})
        ended=f.stat()
        if (started.st_size,started.st_mtime_ns)!=(ended.st_size,ended.st_mtime_ns):
            raise ValueError('raw image changed')
        return rpc,rgb.transpose(1,2,0),mask,hashlib.sha256(rgb.tobytes()).hexdigest()
