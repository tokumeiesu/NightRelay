"""Compose heightfields at their usable pitch, retaining nodata and source IDs."""
from __future__ import annotations
import math,struct,zlib,json,os
from pathlib import Path
import numpy as np
from open_tile import SOURCES,transformer,write,dumps,numeric
from rasterio import Affine
import rasterio
from rasterio.warp import transform_bounds,reproject,Resampling
from rasterio.windows import from_bounds,Window
from rasterio.io import MemoryFile
from pyproj import CRS
from shapely import Point

def pitch(size,wanted):
    # Keep roughly one lattice sample per native measurement. Small surveys
    # do not pay for the next power-of-two sized national raster.
    return min(4096,max(64,32*math.ceil(size/(32*max(.25,wanted)))))+1
def store(tile,d,metres,datum,lidar=False):
    a=np.asarray(d,dtype='f4')
    a[(a<-8000)|(a>9200)]=np.nan
    if np.isfinite(a).sum()<4:return
    # Pieces of one survey form one surface, without one array per LAZ tile.
    key=(tile.source,str(datum),round(float(metres),3),a.shape)
    for k,old in tile.relief:
        if k==key:
            tile.mark()
            new=np.isfinite(a);old[new]=a[new]
            return
    if len(tile.relief)>=14 or sum(g.nbytes for _,g in tile.relief)+a.nbytes>232*1024*1024:
        tile.incomplete=True
        return
    tile.relief.append((key,a));tile.mark()
def axes(tile,n):
    s=tile.size/(n-1);c=math.cos(math.radians(tile.lat))
    z=np.linspace(-tile.half,tile.half,n)
    lon=np.array([tile.to_geo(x,0.)[0] for x in z]);lat=np.array([tile.to_geo(0.,y)[1] for y in z])
    bounds=(lon[0],lat[-1],lon[-1],lat[0])
    return lon,lat,bounds
def dem(tile,path,opt):
    with rasterio.Env(GDAL_DISABLE_READDIR_ON_OPEN='EMPTY_DIR',GDAL_NUM_THREADS='1',GDAL_CACHEMAX=32000000,
                      PROJ_NETWORK='OFF',GDAL_VRT_ENABLE_PYTHON='NO',CPL_VSIL_CURL_USE_HEAD='NO'):
        with rasterio.open(path,sharing=False) as src:
            if src.driver not in ('GTiff','SRTMHGT','AAIGrid','JP2OpenJPEG','PNG','COG'):return
            ref=opt.get('crs') or src.crs
            if not ref:return
            b=transform_bounds('EPSG:4326',ref,*tile.bounds,densify_pts=9)
            if b[2]<src.bounds.left or b[0]>src.bounds.right or b[1]>src.bounds.top or b[3]<src.bounds.bottom:return
            pr=src.res
            mpp=max(abs(pr[0])*tile.size/max(1.e-9,b[2]-b[0]),abs(pr[1])*tile.size/max(1.e-9,b[3]-b[1]))
            mpp=numeric(opt.get('resolution'),mpp)
            n=pitch(tile.size,mpp)
            c=math.cos(math.radians(tile.lat))
            e0=(tile.x/16384.-.5)*40075016.68557849
            n0=(.5-tile.y/16384.)*40075016.68557849
            s=tile.size/(n-1)/c
            tx=Affine(s,0,e0-s*.5,0,-s,n0+s*.5)
            # A source may be national. Read only the requested window plus
            # the interpolation halo, even when the dataset has no overviews.
            win=from_bounds(*b,transform=src.transform)
            x,y=math.floor(win.col_off)-3,math.floor(win.row_off)-3
            w,h=math.ceil(win.width)+6,math.ceil(win.height)+6
            win=Window(x,y,w,h).intersection(Window(0,0,src.width,src.height))
            nx,ny=min(4096,int(win.width)),min(4096,int(win.height))
            if nx<1 or ny<1:return
            data=src.read(int(opt.get('band',1)),window=win,out_shape=(ny,nx),out_dtype='float32',masked=True).filled(np.nan)
            if 'nodata' in opt:data[data==float(opt['nodata'])]=np.nan
            data*=float(opt.get('scaleZ',src.scales[0] or 1.))
            data+=float(opt.get('offsetZ',src.offsets[0] or 0.))
            tr=src.window_transform(win)*Affine.scale(win.width/nx,win.height/ny)
            dst=np.full((n,n),np.nan,dtype=np.float32)
            reproject(data,dst,src_transform=tr,src_crs=ref,src_nodata=np.nan,dst_transform=tx,
                      dst_crs='EPSG:3857',dst_nodata=np.nan,resampling=Resampling.bilinear,num_threads=1)
            store(tile,dst,mpp,opt.get('datum',str(ref)))
def triangle_grid(tile,pts,tri,n):
    data=np.full((n,n),np.nan,dtype='f4')
    xy=(pts[:,:2]/tile.size+.5)*(n-1)
    for i,j,k in tri:
        a,b,c=xy[i],xy[j],xy[k]
        ax,ay=np.maximum(0,np.ceil(np.minimum(a,np.minimum(b,c)))).astype(int)
        bx,by=np.minimum(n-1,np.floor(np.maximum(a,np.maximum(b,c)))).astype(int)
        if bx<ax or by<ay:continue
        ab=b-a;ac=c-a
        det=ab[0]*ac[1]-ac[0]*ab[1]
        if abs(det)<.0001:continue
        y,x=np.ogrid[ay:by+1,ax:bx+1]
        u=((x-a[0])*ac[1]-(y-a[1])*ac[0])/det
        v=(ab[0]*(y-a[1])-ab[1]*(x-a[0]))/det
        ok=(u>=-1.e-6)&(v>=-1.e-6)&(u+v<1.000001)
        data[ay:by+1,ax:bx+1][ok]=(pts[i,2]+u*(pts[j,2]-pts[i,2])+v*(pts[k,2]-pts[i,2]))[ok]
    return data
def triangles(tile,pts,tri):
    if len(tri)>150000:return
    side=pitch(tile.size,1.5)
    store(tile,triangle_grid(tile,pts,tri,side),tile.size/(side-1),'city:'+tile.source)
def pointcloud(tile,path,opt):
    import laspy
    with laspy.open(path) as stream:
        crs=opt.get('crs') or stream.header.parse_crs()
        if not crs:return
        lo=stream.header.mins;hi=stream.header.maxs
        b=transform_bounds('EPSG:4326',crs,*tile.bounds,densify_pts=9)
        if b[0]>hi[0] or b[1]>hi[1] or b[2]<lo[0] or b[3]<lo[1]:return
        res=numeric(opt.get('resolution'),1.)
        n=pitch(tile.size,res)
        grid=np.full((n,n),np.inf,'f4')
        canopy=np.full_like(grid,-np.inf);roofs=np.full_like(grid,-np.inf)
        for batch in stream.chunk_iterator(250000):
            if tile.expired():break
            valid=(batch.x>=b[0])&(batch.x<=b[2])&(batch.y>=b[1])&(batch.y<=b[3])
            if not valid.any():continue
            a=tile.project(batch.xyz[valid],crs)
            cls=np.asarray(batch.classification)[valid]
            q=np.rint((a[:,:2]/tile.size+.5)*(n-1)).astype(int)
            ix=(q>=0).all(1)&(q<n).all(1)
            for layer,k,op in [(grid,cls==2,np.minimum),(canopy,(cls>=3)&(cls<=5),np.maximum),(roofs,cls==6,np.maximum)]:
                k&=ix
                op.at(layer,(q[k,1],q[k,0]),a[k,2]*float(opt.get('scaleZ',1.)))
        grid[~np.isfinite(grid)]=np.nan
        from rasterio.fill import fillnodata
        ground=fillnodata(np.nan_to_num(grid),mask=np.isfinite(grid).astype('u1'),max_search_distance=max(2,8/res),smoothing_iterations=0)
        from rasterio.features import sieve,shapes
        from shapely.geometry import shape
        from rasterio.enums import Resampling
        reach=max(1,min(8,math.ceil(6/res)))
        # Fill only small voids; preserve gaps outside the surveyed swath.
        valid=np.isfinite(grid)
        for _ in range(reach):
            v=np.pad(valid,1)
            valid=v[1:-1,1:-1]|v[:-2,1:-1]|v[2:,1:-1]|v[1:-1,:-2]|v[1:-1,2:]
        ground[~valid]=np.nan
        store(tile,ground,res,opt.get('datum','lidar:'+tile.source),True)
        scale=tile.size/(n-1)
        tr=Affine(scale,0,-tile.half-scale*.5,0,scale,-tile.half-scale*.5)
        for upper,veg in [(canopy,True),(roofs,False)]:
            good=np.isfinite(upper)&valid&(upper-ground>(.45 if veg else 2.))
            if not good.any():continue
            mask=sieve(good.astype('uint8'),size=max(5,int((5 if veg else 12)/scale**2)))
            for i,(p,val) in enumerate(shapes(mask,mask=mask,transform=tr)):
                if i>4000 or tile.expired():break
                geom=shape(p).simplify(max(.08,scale*.7))
                if geom.is_empty or not geom.is_valid:continue
                point=geom.representative_point();x,y=np.clip(np.rint((np.array([point.x,point.y])/tile.size+.5)*(n-1)).astype(int),0,n-1)
                height=float(upper[y,x]-ground[y,x])
                if not math.isfinite(height):continue
                if veg:tile.feature(geom,dict(natural='wood' if height>=3.5 else 'scrub'))
                elif geom.area>=9.:tile.building(geom,f'las-{x}-{y}',{},height,1)
def compose(tile):
    from open_coverage import preference
    previous=getattr(tile,'prior_relief',None)
    if not tile.relief:return previous[2] if previous else None
    from rasterio.warp import reproject,Resampling
    order={'copernicus':0,'aw3d30':1,'srtm':2}
    def rank(e):
        (src,datum,res,sz),_=e
        return preference(tile,'terrain',src),res,SOURCES[src]['tier'],order.get(src,0)
    entries=list(tile.relief)
    if previous:
        saved,mask,desc=previous
        for i,layer in enumerate(desc['sources']):
            if layer['source'] in SOURCES:
                entries.append(((layer['source'],layer['datum'],layer['resolution'],saved.shape),i))
    n=max(k[3][0] for k,_ in entries)
    grid=np.full((n,n),np.nan,'f4')
    owners=np.zeros((n,n),'u1')
    layers=[]
    # Highest available detail wins per sample. Align an overlapping lower
    # datum once, without averaging surfaces representing different datums.
    for (src,datum,res,sz),a in sorted(entries,key=rank):
        prior_offset=0.
        if isinstance(a,int):
            index=a
            prior_offset=float(desc['sources'][index].get('offset',0))
            a=saved if mask is None else np.where(mask==index+1,saved,np.float32(np.nan))
            if prior_offset:a=a-np.float32(prior_offset)
        if len(a)==n:other=a
        else:
            other=np.full_like(grid,np.nan)
            def ref(m):
                step=1./(m-1)
                return Affine(step,0,4-step*.5,0,-step,5+step*.5)
            reproject(a,other,src_transform=ref(len(a)),dst_transform=ref(n),src_crs='EPSG:3857',dst_crs='EPSG:3857',
                      src_nodata=np.nan,dst_nodata=np.nan,resampling=Resampling.bilinear,num_threads=1)
        have=np.isfinite(other);occupied=np.isfinite(grid)
        fill=have&~occupied
        if not fill.any():continue
        offset=0.
        if layers and datum!=layers[0]['datum']:
            overlap=have&occupied
            if overlap.sum()<18:
                # A cached secondary layer can have zero common samples:
                # its owner mask contains only gaps of the primary layer.
                if not previous or layers[0]['datum']!=desc['datum']:continue
                aligned=next((s for s in desc['sources'] if s['source']==src and s['datum']==datum),None)
                if aligned is None:continue
                offset=aligned.get('offset',0.)
            else:
                stride=max(1,n//512)
                ix=overlap[::stride,::stride]
                if ix.sum()<18:stride=1;ix=overlap
                residual=grid[::stride,::stride][ix]-other[::stride,::stride][ix]
                offset=float(np.median(residual))
                if abs(offset)>180 or np.median(np.abs(residual-offset))>19:continue
        count=int(fill.sum())
        index=next((i for i,v in enumerate(layers) if v['source']==src and v['resolution']==res and
                v['datum']==datum and abs(v['offset']-offset)<.001),None)
        if index is None:
            if len(layers)>=64:continue
            index=len(layers)
            layers.append(dict(source=src,resolution=res,datum=datum,offset=round(offset,3),samples=0))
        layers[index]['samples']+=count
        np.add(other,np.float32(offset),out=grid,where=fill)
        owners[fill]=index+1
        if np.all(owners):break
    if not layers:return
    # Preserve the full-resolution field separately from the regional graph.
    # Native streaming uses this immutable object; the JSON working set stays small.
    header=struct.pack('<4sIII',b'NRH1',n,tile.x,tile.y)
    import hashlib,base64
    heights=memoryview(grid.astype('<f4',copy=False)).cast('B')
    ownership=memoryview(owners).cast('B')
    hasher=hashlib.sha256(header);hasher.update(heights);hasher.update(ownership);hasher.update(dumps(layers))
    token=hasher.hexdigest()
    dest=tile.folder/'relief'/(token+'.nrh')
    if not dest.with_suffix('.nri').is_file():write(dest.with_suffix('.nri'),ownership)
    if not dest.is_file():
        dest.parent.mkdir(parents=True,exist_ok=True)
        temp=dest.with_name(dest.name+'.'+os.urandom(8).hex()+'.part')
        with temp.open('xb') as stream:stream.write(header);stream.write(heights)
        os.replace(temp,dest)
    sample=np.linspace(0,n-1,97)
    u=np.floor(sample).astype(int);b=np.minimum(u+1,n-1)
    x=sample-u
    def axis(p,q,f):
        return np.where(f<1.e-6,p,np.where(f>.999999,q,(1.-f)*p+f*q))
    rows=axis(grid[:,u],grid[:,b],x[None,:])
    coarse=axis(rows[u,:],rows[b,:],x[:,None])
    chosen=owners[np.ix_(np.rint(sample).astype(int),np.rint(sample).astype(int))]
    return dict(token=token,side=n,sources=layers,n=97,datum=layers[0]['datum'],
        owner=base64.b64encode(chosen.tobytes()).decode(),
        heights=[round(float(x),3) if np.isfinite(x) else None for x in coarse.ravel()])
