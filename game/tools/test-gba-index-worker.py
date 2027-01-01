import tempfile, json, subprocess, sys, sqlite3
from pathlib import Path
import fiona
with tempfile.TemporaryDirectory() as d:
 root=Path(d);p=root/'part.geojson';h=root/'part.json';db=root/'result.sqlite';schema={'geometry':'Polygon','properties':{'source':'str','id':'str','region':'str'}}
 with fiona.open(p,'w',driver='GeoJSON',crs='EPSG:3857',schema=schema) as out:
  out.write({'geometry':{'type':'Polygon','coordinates':[[(3000,-3000),(3020,-3000),(3020,-2980),(3000,-2980),(3000,-3000)]]},'properties':{'source':'NC','id':'1','region':'fixture'}})
 h.write_text(json.dumps({'NC1fixture':{'height':12.5}}));args=[sys.executable,'-B',str(Path(__file__).with_name('gba-index-worker.py')),str(p),str(h),str(db)]
 a=subprocess.Popen(args);b=subprocess.Popen(args);assert a.wait(timeout=30)==0 and b.wait(timeout=30)==0
 assert db.exists();withdb=sqlite3.connect(db);assert withdb.execute('SELECT count(*) FROM buildings').fetchone()[0]==1;withdb.close();stamp=db.stat().st_mtime_ns
 subprocess.run(args,check=True,timeout=30);assert db.stat().st_mtime_ns==stamp
 print('PASS independent GBA worker, concurrent lock, atomic complete SQLite, repeated call no rebuild')
