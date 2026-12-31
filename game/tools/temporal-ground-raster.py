
"""Read aligned display pixels and SCL from bounded Sentinel-2 COG windows.

This executes no three-dimensional operation and consumes no camera model.
Local sensor incidence only guides color preference in existing consensus;
all parent images use the same fixed 256 px Web Mercator footprint.
"""
import hashlib, json, math, re, sys
from pathlib import Path
from urllib.parse import urlsplit
import numpy as np
import rasterio
from rasterio.vrt import WarpedVRT
from rasterio.transform import from_bounds
from rasterio.enums import Resampling
from PIL import Image
from temporal_ground import fuse_ground

HOSTS={'sentinel-cogs.s3.us-west-2.amazonaws.com','sentinel-cogs.s3.amazonaws.com'}
SIZE=256
def valid_url(text,file):
    if not isinstance(text,str) or len(text)>300 or not re.fullmatch(r'https://[a-z0-9./_-]+',text,re.I):return False
    u=urlsplit(text)
    return u.scheme=='https' and u.netloc in HOSTS and u.path.startswith('/sentinel-s2-l2a-cogs/') and '..' not in u.path and u.path.endswith('/'+file)
def rgb_file(path,digest):
    if not path.is_file() or not 128<path.stat().st_size<1024*1024:return None
    if hashlib.sha256(path.read_bytes()).hexdigest()!=digest:raise ValueError('context integrity')
    with Image.open(path) as im:
        if im.size!=(SIZE,SIZE) or im.format!='JPEG':raise ValueError('context geometry')
        return np.asarray(im.convert('RGB'))
def cog(url,transform,classification):
    names=('SCL.tif',) if classification else ('TCI.tif','visual.tif')
    if not any(valid_url(url,n) for n in names):raise ValueError('unapproved Sentinel-2 data URL')
    with rasterio.open(url) as s:
        count=1 if classification else 3
        if s.driver!='GTiff' or s.count<count or any(s.dtypes[i]!='uint8' for i in range(count)) or not s.crs or not s.is_tiled or max(s.width,s.height)>16000:
            raise ValueError('unexpected Sentinel-2 raster')
        # These approved assets are native orthorectified UTM grids. Reject
        # skew, unknown CRS and accidentally substituted map/other resolution.
        nominal=20 if classification else 10
        native=s.transform
        if (s.crs.to_epsg() not in {*range(32601,32661), *range(32701,32761)}
                or native.a!=nominal or native.e!=-nominal or native.b!=0 or native.d!=0):
            raise ValueError('unverified Sentinel-2 coordinate grid')
        interp=Resampling.nearest if classification else Resampling.bilinear
        with WarpedVRT(s,crs='EPSG:3857',transform=transform,width=SIZE,height=SIZE,resampling=interp,nodata=0) as v:
            a=v.read(list(range(1,count+1)),masked=True)
            grid=(s.crs.to_epsg(), native.c, native.f, s.width*nominal, s.height*nominal)
            return a.filled(0).transpose(1,2,0),~np.ma.getmaskarray(a).any(axis=0),grid
def main(source,out,read_cog=cog):
    d=json.loads(source.read_bytes())
    bounds=d.get('bounds')
    if len(bounds)!=4 or any(not math.isfinite(k) or abs(k)>20037509 for k in bounds) or not bounds[0]<bounds[2] or not bounds[1]<bounds[3]:
        raise ValueError('invalid ground geometry')
    projection=from_bounds(*bounds,SIZE,SIZE)
    frames=d.get('scenes') or []
    if not 1<=len(frames)<=3 or any(not re.fullmatch(r'20\d\d-\d\d-\d\d',r.get('date','')) for r in frames) or len(set(r['date'][:4] for r in frames))!=len(frames):
        raise ValueError('distinct independent dates')
    evidence=[]
    weights=d.get('weights') or {}
    if not isinstance(weights,dict) or len(weights)>5:
        raise ValueError('invalid ground angle color preference')
    with rasterio.Env(GDAL_DISABLE_READDIR_ON_OPEN='EMPTY_DIR',CPL_VSIL_CURL_ALLOWED_EXTENSIONS='.tif',GDAL_HTTP_MAX_RETRY='0',
                       GDAL_HTTP_FOLLOW_REDIRECT='NO',GDAL_HTTP_CONNECTTIMEOUT='6',GDAL_HTTP_TIMEOUT='9',GDAL_CACHEMAX=48*1024*1024):
        for r in sorted(frames,key=lambda q:q['date']):
            try:
                rgb,rv,rgb_grid=read_cog(r['visualURL'],projection,False)
                scl,sv,scl_grid=read_cog(r['sclURL'],projection,True)
                if rgb_grid!=scl_grid:raise ValueError('Sentinel-2 RGB/SCL grid mismatch')
                classes=np.where(rv&sv,scl[...,0],0).astype('u1')
                # The native raster need not cover a majority of this tile.
                # No-data and cloud masks remain per pixel after reprojection.
                if np.count_nonzero(classes)>=64:
                    evidence.append({'rgb':rgb,'scl':classes,'year':int(r['date'][:4]),'date':r['date'],
                                     'source':r.get('id'),'viewWeight':weights.get(r.get('id'),1.)})
            except Exception as e:
                print('Ground observation discarded: '+str(e)[:110],file=sys.stderr)
    if not evidence:raise ValueError('no usable orthorectified observations')
    context=d.get('context') or {};
    eox=rgb_file(out/'eox.jpg',context['eox']) if 'eox' in context else None
    nasa=rgb_file(out/'nasa.jpg',context['nasa']) if 'nasa' in context else None
    base=evidence[-1]
    values,report=fuse_ground(base['rgb'],base['scl'],evidence[:-1],context={'rgb':eox,'valid':np.max(eox,axis=2)>6,'coarse':True,'source':'EOxCloudless','pixelRatio':4,'year':2024,'independent':True} if eox is not None else None,current_year=base['year'],coordinate_aligned=True)
    values=np.array(values,dtype='u1',copy=True)
    fill=np.asarray(report['fillMask'],dtype=bool)
    qualified=np.asarray(report['validMask'],dtype=bool)
    if fill.shape!=(SIZE,SIZE) or qualified.shape!=(SIZE,SIZE) or not qualified[fill].all():
        raise ValueError('fusion provenance mask')
    clean=qualified&~fill
    background=~qualified
    supported=set(report['sourceYears'])|{base['year']}
    used_dates=[r['date'] for r in evidence if r['year'] in supported]
    if np.count_nonzero(background)>.4*SIZE*SIZE and eox is None and nasa is None:
        raise ValueError('no usable coarse ground for unresolved coverage')
    eoxPixels=nasaPixels=0
    if eox is not None:
        f=background&(np.max(eox,axis=2)>6)
        eoxPixels=np.count_nonzero(f);values[f]=eox[f]
    else:f=np.zeros(fill.shape,dtype=bool)
    if nasa is not None:
        n=background&~f&(np.max(nasa,axis=2)>6)
        nasaPixels=np.count_nonzero(n);values[n]=nasa[n]
    Image.fromarray(values).save(out/'ground.jpg',quality=93,subsampling=0,optimize=True)
    print(json.dumps(dict(dates=used_dates,clear=int(clean.sum()),olderFilled=int(fill.sum()),background=int(background.sum()),
                          stable=int(report.get('stableClear',0)),olderResidualFilled=int(report.get('residualMaskFillPixels',0)),
                          coordinateFallback=int(report.get('coordinateFallbackPixels',0)),eoxMatched=int(report.get('coarseContextFillPixels',0)),
                          eoxPixels=int(eoxPixels),nasaPixels=int(nasaPixels)),separators=(',',':')))
if __name__=='__main__':
    main(Path(sys.argv[1]),Path(sys.argv[2]))
