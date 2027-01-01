import tempfile, json, importlib.util
from pathlib import Path
spec=importlib.util.spec_from_file_location('nc',Path(__file__).with_name('nc-source.py'));nc=importlib.util.module_from_spec(spec);spec.loader.exec_module(nc)
with tempfile.TemporaryDirectory() as td:
    p=Path(td); geo=p/'one.geojson'; h=p/'one.json'; db=p/'one.sqlite'
    doc={'type':'FeatureCollection','crs':{'type':'name','properties':{'name':'urn:ogc:def:crs:EPSG::3857'}},'features':[{'type':'Feature','properties':{'source':'NC','id':'1','region':'test'},'geometry':{'type':'Polygon','coordinates':[[[3000,-3000],[3020,-3000],[3020,-2980],[3000,-2980],[3000,-3000]]]}}]}
    geo.write_text(json.dumps(doc));h.write_text(json.dumps({'NC1test':{'height':12.5}}));nc.prepare_gba(geo,h,db)
    assert len(nc.gba(p,8193,8193)['features'])==1
    doc.pop('crs');geo.write_text(json.dumps(doc))
    try:nc.prepare_gba(geo,h,db);raise AssertionError('missing CRS accepted')
    except ValueError:pass
    assert len(nc.gba(p,8193,8193)['features'])==1
print('PASS Fiona-free GeoJSON, height join and atomic CRS rejection')
