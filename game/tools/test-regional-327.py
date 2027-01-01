import importlib.util,pathlib,tempfile,datetime as dt
p=pathlib.Path(__file__).with_name('regional-transit.py');s=importlib.util.spec_from_file_location('regional',p);m=importlib.util.module_from_spec(s);s.loader.exec_module(m)
assert [x['id'] for x in m.selected(-36.85,174.76)]==['auckland']
assert [x['id'] for x in m.selected(52.52,13.405)]==['vbb']
assert not m.selected(0,0)
for f in m.CATALOG:
 assert m.allowed(f.get('url',f.get('metadata')),f['host'])
a=m.transit.airports(b'ident,name,type,latitude_deg,longitude_deg,scheduled_service\nABC,Airport,large_airport,33,130,yes\n',b'airport_ident,closed,le_latitude_deg,le_longitude_deg,he_latitude_deg,he_longitude_deg,length_ft,width_ft,surface\nABC,0,33,130,33,130.02,5000,100,ASP\nABC,1,33,130,33,130.02,5000,100,ASP\n');assert len(a['runways'])==1 and a['runways'][0]['widthMeters']==30.48
with tempfile.TemporaryDirectory() as d:
 m.transit.publish(pathlib.Path(d)/'airports.json',a)
 now=dt.datetime.now(dt.timezone.utc);assert len(m.transit.snapshot(d,[130,33],now)['runways'])==1
 assert not m.transit.snapshot(d,[0,0],now)['runways']
print('PASS region selection / runway width / local runway snapshot')
