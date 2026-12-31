# Convert classified LAS 1.2 returns to half-metre local bins. Preserve roof
# elevations separately from intermediate-height returns along vertical edges.
import json,os,struct,sys,zipfile,tempfile
from pathlib import Path
import numpy as np
from rasterio.warp import transform_bounds

def convert(file,epsg,credit,folder):
    with zipfile.ZipFile(file) as archive:
        info=next(q for q in archive.infolist() if q.filename.lower().endswith('.las'))
        if info.file_size>512*1024**2:raise ValueError('LAS size')
        buf=archive.read(info)
    if buf[:4]!=b'LASF' or buf[104]!=3:raise ValueError('Expected LAS format 3')
    offset=struct.unpack_from('<I',buf,96)[0]
    stride,count=struct.unpack_from('<HI',buf,105)
    if stride<34 or offset+count*stride>len(buf):raise ValueError('LAS length')
    scale=np.array(struct.unpack_from('<3d',buf,131))
    shift=np.array(struct.unpack_from('<3d',buf,155))
    hi,lo,north,south,_,_=struct.unpack_from('<6d',buf,179)
    west,south=np.floor([lo,south])
    w,h=np.ceil([(hi-west)*2,(north-south)*2]).astype(int)+1
    if w*h>8000000 or min(w,h)<2:raise ValueError('LAS extent')
    xyz=np.ndarray((count,3),'<i4',buf,offset,(stride,4))
    rgb=np.ndarray((count,3),'<u2',buf,offset+28,(stride,2))
    cls=np.ndarray(count,'u1',buf,offset+15,(stride,))
    x=((xyz[:,0]*scale[0]+shift[0]-west)*2).astype('i4')
    y=((xyz[:,1]*scale[1]+shift[1]-south)*2).astype('i4')
    z=(xyz[:,2]*scale[2]+shift[2]).astype('f4')
    ok=(x>=0)&(x<w)&(y>=0)&(y<h)&((cls&31)!=7)&((cls&128)==0)
    idx=y*w+x
    grid=np.full((h*w,6),np.nan,dtype='f4')
    np.fmax.at(grid[:,0],idx[ok],z[ok])
    np.fmin.at(grid[:,1],idx[ok],z[ok])
    # Use real intermediate samples only, never paint a roof RGB onto a wall.
    valid=np.flatnonzero(ok&(cls!=2))
    k=idx[valid]
    m=valid[(z[valid]<grid[k,0]-.6)&(z[valid]>grid[k,1]+.6)]
    grid[idx[m],2]=z[m]
    grid[idx[m],3:]=rgb[m]/(257 if rgb.max()>255 else 1)
    folder.mkdir(exist_ok=True,parents=True)
    key=file.name.split('.')[0]
    base=folder/key
    meta=dict(credit=credit,epsg=epsg,west=west,south=south,bounds=transform_bounds(epsg,4326,west,south,hi,north))
    with tempfile.NamedTemporaryFile(dir=folder,delete=False) as tmp:np.save(tmp,grid.reshape(h,w,6))
    os.replace(tmp.name,base.with_suffix('.npy'))
    base.with_suffix('.json').write_text(json.dumps(meta),'utf8')
    print(key,len(m),meta['bounds'])

if __name__=='__main__':
    folder=Path(sys.argv[1])
    for f in sys.argv[4:]:
        convert(Path(f),int(sys.argv[2]),sys.argv[3],folder)
