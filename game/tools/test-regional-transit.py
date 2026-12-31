import importlib.util,pathlib,tempfile,zipfile,io,json,datetime as dt
from transit_journey import journey
from transit_motion import Evidence,rail_formation
root=pathlib.Path(__file__).parent;spec=importlib.util.spec_from_file_location('regional',root/'regional-transit.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
assert [x['id'] for x in m.selected(60.17,24.94)]==['hsl'];assert [x['id'] for x in m.selected(32.75,129.88)]==['nagasaki-pref'];assert not m.selected(0,0)
assert not m.allowed('https://data.bodik.jp.evil.test/','data.bodik.jp');assert not m.allowed('http://data.bodik.jp/','data.bodik.jp')
buf=io.BytesIO()
with zipfile.ZipFile(buf,'w') as z:
 for k,v in {'agency.txt':'agency_timezone\nAsia/Tokyo\n','stops.txt':'stop_id,stop_name,stop_lat,stop_lon\na,A,33,130\nb,B,33,130.001\nc,C,33,130.002\n','routes.txt':'route_id,route_type,route_short_name\nbus,3,B\nrail,2,R\n','trips.txt':'trip_id,route_id,service_id,shape_id\nt,bus,s,shape\nr,rail,s,shape\n','stop_times.txt':'trip_id,stop_sequence,stop_id,arrival_time,departure_time,pickup_type,drop_off_type\nt,1,a,25:00:00,25:01:00,0,0\nt,2,b,25:05:00,25:05:00,0,0\nr,1,b,25:08:00,25:08:00,0,0\nr,2,c,25:12:00,25:12:00,0,0\n','calendar_dates.txt':'service_id,date,exception_type\ns,20261214,1\n','shapes.txt':'shape_id,shape_pt_sequence,shape_pt_lat,shape_pt_lon\nshape,1,33,130\nshape,2,33,130.001\nshape,3,33,130.002\n'}.items():z.writestr(k,v)
requests=[]
def get(url,host,limit):
 requests.append(url)
 if 'api/3/' in url:return json.dumps({'success':True,'result':{'license_id':'cc-by-40-intl','resources':[{'id':m.CATALOG[1]['resource'],'format':'GTFS','url':'https://data.bodik.jp/test.zip'}]}}).encode()
 return buf.getvalue()
with tempfile.TemporaryDirectory() as d:
 p=pathlib.Path(d);assert m.region(p,32.75,129.88,get,100000)=={'nagasaki-pref':'updated'};f=p/'feed-auto-nagasaki-pref.json';original=f.read_bytes();assert len(requests)==2
 assert m.region(p,32.75,129.88,get,100001)=={'nagasaki-pref':'cached'} and len(requests)==2
 def fail(*a):raise OSError('offline')
 assert m.region(p,32.75,129.88,fail,200000)=={'nagasaki-pref':'error'} and f.read_bytes()==original
 assert m.region(p,32.75,129.88,get,200001)=={'nagasaki-pref':'cooldown'}
 doc=json.loads(original);instant=dt.datetime.fromisoformat('2026-12-15T00:59:00+09:00');r=journey(doc,'a','c',instant,m.transit.active);assert len(r['legs'])==2 and r['legs'][0]['mode']=='bus' and r['legs'][1]['mode']=='rail';assert journey(doc,'a','c',instant,m.transit.active,min_transfer=181) is None
 doc['trips']['r']['stopRules']['1']=[False,True];assert journey(doc,'a','c',instant,m.transit.active) is None
 shape=doc['shapes']['shape'];lengths,_=m.transit.shape_stops(shape,[shape[0],shape[-1]]);e=Evidence(p,[130,33]);e.add('rail',shape[0],shape[-1]);form=rail_formation(shape,lengths,70,e,m.transit.at_offset);assert len(form)==2 and m.transit.distance(form[0]['center'],form[1]['center'])>18.9;assert not rail_formation(shape,lengths,10,e,m.transit.at_offset);assert not rail_formation(shape,lengths,70,Evidence(p,[130,33]),m.transit.at_offset)
print('PASS regional catalog / official metadata mock / cache preservation / cooldown / GTFS transfers / rail bogies and spacing')
