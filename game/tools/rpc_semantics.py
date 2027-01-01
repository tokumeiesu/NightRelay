"""Validate and conservatively use semantic rasters in their source RGB pixel grid."""
from hashlib import sha256
from pathlib import Path
import re
import numpy as np
import rasterio

DOMAIN = 'rpc-native-rgb-v1'
HIGH_CONFIDENCE = 192
UNKNOWN, ROOF, WALL, OTHER = range(4)


def read_mask(folder, entry, shape):
    spec = entry.get('surfaceMask')
    if spec is None and 'surfaceMask' not in entry:
        return None
    if (not isinstance(spec,dict) or spec.get('domain')!=DOMAIN or
        spec.get('imageSha256')!=entry.get('sha256') or entry.get('kind')=='raw-geotiff' or
        not re.fullmatch(r'[a-z0-9_-]{1,80}\.tiff?',str(spec.get('file','')),re.I)):
        raise ValueError('invalid surface-mask metadata')
    root=Path(folder)
    path=root/spec['file']
    if path.is_symlink() or path.resolve().parent!=root.resolve() or not path.is_file() or path.stat().st_size>12*1024*1024:
        raise ValueError('surface mask file or limit')
    with path.open('rb') as f:
        data=f.read(12*1024*1024+1)
    if len(data)>12*1024*1024 or sha256(data).hexdigest()!=spec.get('sha256'):
        raise ValueError('surface mask hash')
    # No sidecars or reprojecting an unrelated segmentation raster.
    with rasterio.io.MemoryFile(data) as mem, mem.open(driver='GTiff') as ds:
        if ds.driver!='GTiff' or (ds.height,ds.width)!=shape or ds.count!=2 or ds.dtypes!=('uint8','uint8'):
            raise ValueError('surface mask must match RGB and use two UInt8 bands')
        if not 128<=min(shape)<=max(shape)<=2048:
            raise ValueError('surface mask dimensions')
        label,confidence=ds.read()
    if np.any(label>OTHER):
        raise ValueError('unknown surface mask labels')
    return label,confidence


def eligible(mask,label,x,y):
    if mask is None or label not in (ROOF,WALL):
        return np.ones(np.broadcast(x,y).shape,dtype=bool)
    values,conf=mask
    yy=np.clip(y,0,values.shape[0]-1)
    xx=np.clip(x,0,values.shape[1]-1)
    seen=values[yy,xx]; firm=conf[yy,xx]>=HIGH_CONFIDENCE
    return ~firm | (seen==UNKNOWN) | (seen==label)


def confirmed(mask,label,x,y):
    t,c=mask
    xx=np.clip(x,0,t.shape[1]-1);yy=np.clip(y,0,t.shape[0]-1)
    return (t[yy,xx]==label)&(c[yy,xx]>=HIGH_CONFIDENCE)
