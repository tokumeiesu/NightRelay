"""Distant land and water underlay, shared by every region of the globe."""
from __future__ import annotations
from pathlib import Path
import hashlib,math,os,json
import numpy as np
from rasterio.features import rasterize
from rasterio.transform import from_bounds
from rasterio.io import MemoryFile
from open_tile import write,dumps

SIZE=(1024,2048)
LAYERS={'land':1,'urban_areas':2,'admin_0_boundary_lines_land':3,'rivers_lake_centerlines':4,'lakes':5}
# Ocean, land, built-up areas, boundaries, rivers, open inland water.
COLORS=np.array([[73,132,164],[187,207,174],[221,207,184],[143,163,151],[114,163,189],[83,144,178]],dtype='u1')
def mask(tile,key,data,source):
    if key not in LAYERS:return
    dest=tile.folder/'overview'
    stamp=dest/(key+'.json')
    identity=[source.name,source.stat().st_size,source.stat().st_mtime_ns]
    try:
        meta=json.loads(stamp.read_bytes())
        if meta['revision']==identity and (dest/(key+'.mask')).stat().st_size==262144:return
    except (OSError,KeyError,ValueError):pass
    features=[f['geometry'] for f in data.get('features',[]) if f.get('geometry')]
    if not features:return
    grid=rasterize(features,out_shape=SIZE,fill=0,default_value=1,
        transform=from_bounds(-180,-90,180,90,SIZE[1],SIZE[0]),dtype='uint8')
    write(dest/(key+'.mask'),np.packbits(grid).tobytes())
    write(stamp,dumps(dict(revision=identity)))

def globe(tile):
    dest=tile.folder/'overview'
    out=tile.root/'map-atlas'/'earth-natural.jpg'
    have=[]
    for key in LAYERS:
        path=dest/(key+'.mask')
        if path.is_file() and path.stat().st_size==262144:have.append((key,path))
    if not have or have[0][0]!='land':return
    if out.is_file() and out.stat().st_mtime_ns>=max(p.stat().st_mtime_ns for _,p in have):return
    ids=np.zeros(SIZE,'u1')
    for key,path in have:
        hit=np.unpackbits(np.fromfile(path,dtype='u1')).reshape(SIZE)!=0
        ids[hit]=LAYERS[key]
    rgb=COLORS[ids]
    # A subtle meridional change separates open water from the shore.
    bands=np.linspace(-1.,1.,SIZE[0],dtype='f4')[:,None]
    rgb=(rgb*(1.-.14*np.cos(bands*np.pi/2.)**2*(ids==0))[:,:,None]).astype('u1')
    with MemoryFile() as mem:
        with mem.open(driver='JPEG',width=SIZE[1],height=SIZE[0],count=3,dtype='uint8',quality=95) as dst:
            dst.write(rgb.transpose(2,0,1))
        mem.seek(0)
        write(out,mem.read())
    tile.mark()
