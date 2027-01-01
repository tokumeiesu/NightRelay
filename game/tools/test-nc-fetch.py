import importlib.util, io, time, zipfile, tempfile
from pathlib import Path
import numpy as np, rasterio
from rasterio.transform import from_bounds
s=importlib.util.spec_from_file_location('fetch',Path(__file__).with_name('nc-fetch.py'));m=importlib.util.module_from_spec(s);s.loader.exec_module(m)
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'N00E000_FABDEM_V1-2.tif'
 with rasterio.open(p,'w',driver='GTiff',width=16,height=16,count=1,dtype='float32',crs='EPSG:4326',transform=from_bounds(0,0,1,1,16,16)) as ds:ds.write(np.full((16,16),5,dtype='float32'),1)
 z=io.BytesIO()
 with zipfile.ZipFile(z,'w',zipfile.ZIP_STORED) as a:a.writestr('other.bin',b'x'*(6*m.MIB));a.write(p,'nested/'+p.name)
 raw=z.getvalue();p.unlink()
 class R(io.BytesIO):pass
 def req(url,headers):
  a,b=map(int,headers['Range'][6:].split('-'));r=R(raw[a:b+1]);r.status=206;r.headers={'Content-Range':f'bytes {a}-{b}/{len(raw)}','ETag':'"fixture"'};return r
 with m.RangeZip('https://example.test/zip',time.monotonic()+10,req) as r:m.extract_member(r,p.name,p);assert r.used<len(raw)
 assert p.exists()
 def bad(url,headers):
  r=R(raw);r.status=200;r.headers={};return r
 try:m.RangeZip('https://example.test/zip',time.monotonic()+10,bad);assert False
 except ValueError:pass
 index={'features':[{'properties':{'tile':'europe/e005_n50_e010_n45'},'geometry':{'type':'Polygon','coordinates':[[[5,45],[10,45],[10,50],[5,50],[5,45]]]}}]}
 assert m.select_gba(index,6,48)==['europe/e005_n50_e010_n45'];assert not m.select_gba(index,10,48)
 print('PASS partial ZIP read / actual GeoTIFF extraction / non-range refusal / official index tile selection')
with tempfile.TemporaryDirectory() as d:
 data=b'0123456789'*100;path=Path(d)/'test.bin';etag='"fixture-v1"';requests=[]
 def ranges(url,headers):
  a,b=map(int,headers['Range'][6:].split('-'));requests.append((a,b));r=io.BytesIO(data[a:b+1]);r.status=206;r.headers={'ETag':etag,'Content-Range':f'bytes {a}-{b}/{len(data)}'};return r
 assert m.resume_file('https://example.test/gba',path,len(data),etag,time.monotonic()+10,300,ranges)==(False,300)
 assert not path.exists() and path.with_name('test.bin.part').stat().st_size==300
 assert m.resume_file('https://example.test/gba',path,len(data),etag,time.monotonic()+10,1000,ranges)==(True,700)
 assert path.read_bytes()==data and requests==[(0,299),(300,999)]
 assert m.resume_file('https://example.test/gba',path,len(data),etag,time.monotonic()+10,1000,ranges)==(True,0)
 print('PASS GBA ETag-bound partial resume, no redundant transfer')
