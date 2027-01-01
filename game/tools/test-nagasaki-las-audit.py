"""Synthetic input exclusively; never claim the provider LAS was tested here."""
import pathlib,tempfile,zipfile
import laspy,numpy as np
from rasterio.crs import CRS
from laspy.vlrs.known import WktCoordinateSystemVlr
from rasterio.warp import transform
from nagasaki_las_audit import audit,read_digest
from nagasaki_lidar import tile_grid,uv
p={'z':17,'x':112808,'y':52864}
lon,lat,_=tile_grid(p)
E,N=transform('EPSG:4326','EPSG:6669',[sum(lon)/4],[sum(lat)/4])
with tempfile.TemporaryDirectory() as d:
    root=pathlib.Path(d)
    h=laspy.LasHeader(point_format=3,version='1.2')
    h.vlrs.append(WktCoordinateSystemVlr(CRS.from_epsg(6669).to_wkt()));f=laspy.LasData(h)
    q=np.arange(40)-20
    f.x=E[0]+q/5;f.y=N[0]+q/5;f.z=np.where(q<0,1.25,7.8)
    f.classification=np.where(q<0,2,6).astype(np.uint8)
    f.red=np.full(40,56200,dtype=np.uint16)
    s=root/'01ke5744_org.las';f.write(s)
    z=root/'01KE5744.zip'
    with zipfile.ZipFile(z,'w') as a:a.write(s,s.name)
    dem=np.full((256,256),1.0)
    ring=np.array([[.3,.3],[.7,.3],[.7,.7],[.3,.7]])
    for src in (s,z):
        r=audit(src,read_digest(src),'01KE5744',p,dem,rings=[ring])
        assert r['points']==40 and r['groundComparison']['medianM']==.25, r
        assert r['rgbValues']==40 and r['eligibleForRender'] is False,r
        assert r['classification']=={2:20,6:20} and r['buildingClassHeightSamples'][0]['heightP90M']==6.8,r
    fails=[(s,'0'*64,p),(s,read_digest(s),dict(p,x=p['x']+5))]
    with zipfile.ZipFile(z,'w') as a:a.write(s,'../'+s.name)
    fails.append((z,read_digest(z),p))
    for src,hsh,tile in fails:
        try:audit(src,hsh,'01KE5744',tile)
        except ValueError:continue
        raise AssertionError('unsafe source accepted')
print('PASS: original LAS / ZIP, hash, CRS / spatial scope, RGB, ground + marked building returns, path traversal')
