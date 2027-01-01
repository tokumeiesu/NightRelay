import tempfile, json, math, zipfile
from pathlib import Path
import numpy as np
import rasterio
from rasterio.transform import from_bounds
import fiona
from importlib.util import spec_from_file_location,module_from_spec
spec=spec_from_file_location('nc',Path(__file__).with_name('nc-source.py'));nc=module_from_spec(spec);spec.loader.exec_module(nc)
with tempfile.TemporaryDirectory() as d:
    root=Path(d);x,y=8193,8193
    # 0.02 deg E, -0.02 deg S; synthetic single-band tile, actual GDAL read.
    p=root/'S01E000_FABDEM_V1-2.tif'
    with rasterio.open(p,'w',driver='GTiff',width=128,height=128,count=1,dtype='float32',crs='EPSG:4326',transform=from_bounds(0,-1,1,0,128,128),nodata=-9999) as ds:ds.write(np.full((128,128),45.25,dtype='float32'),1)
    result=nc.fabdem(root,x,y);assert result['datum']=='EGM2008' and len(result['heights'])==4225 and set(result['heights'])=={45.25}
    z=root/'S10E000-N00E010_FABDEM_V1-2.zip'
    with zipfile.ZipFile(z,'w',zipfile.ZIP_DEFLATED) as a:a.write(p,'nested/'+p.name)
    p.unlink();assert nc.fabdem(root,x,y)==result
    try:nc.fabdem(root,8189,8189);assert False
    except FileNotFoundError:pass
    # GBA source fixture with declared EPSG:3857, one height and one unmatched footprint.
    src=root/'part.geojson';schema={'geometry':'Polygon','properties':{'source':'str','id':'str','region':'str'}}
    with fiona.open(src,'w',driver='GeoJSON',crs='EPSG:3857',schema=schema) as out:
        for i in [1,2]:
            a=3000+i*40;b=-3000
            out.write({'geometry':{'type':'Polygon','coordinates':[[(a,b),(a+20,b),(a+20,b+20),(a,b+20),(a,b)]]},'properties':{'source':'NC','id':str(i),'region':'fixture'}})
    height=root/'part.json';height.write_text(json.dumps({'NC1fixture':{'height':12.5,'var':1.2},'NC2fixture':{'height':None}}))
    db=root/'index.sqlite';nc.prepare_gba(src,height,db)
    g=nc.gba(root,x,y);assert len(g['features'])==1 and g['features'][0]['properties']['height']==12.5
    assert nc.gba(root,x+1,y)['features']==[]
    print('PASS actual Rasterio GeoTIFF/ZIP member, no missing coverage fabrication, Fiona EPSG3857 / supplied height join / SQLite tile query')
