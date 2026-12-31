import importlib.util,pathlib,tempfile,zipfile,datetime as dt
p=pathlib.Path(__file__).with_name('transit-data.py');s=importlib.util.spec_from_file_location('transit',p);m=importlib.util.module_from_spec(s);s.loader.exec_module(m)
with tempfile.TemporaryDirectory() as temp:
 z=pathlib.Path(temp)/'feed.zip'
 with zipfile.ZipFile(z,'w') as f:
  for k,v in {'agency.txt':'agency_timezone\nAsia/Tokyo\n','stops.txt':'stop_id,stop_name,stop_lat,stop_lon\na,A,33,130\nb,B,33,130.002\n','routes.txt':'route_id,route_type,route_short_name\nbus,3,B\nrail,2,R\nair,1100,F\n','trips.txt':'trip_id,route_id,service_id,shape_id\nt,bus,s,shape\nr,rail,s,shape\nf,air,s,shape\n','stop_times.txt':'trip_id,stop_sequence,stop_id,arrival_time,departure_time\n'+''.join(f'{x},1,a,25:00:00,25:01:00\n{x},2,b,25:11:00,25:12:00\n' for x in ['t','r','f']),'calendar_dates.txt':'service_id,date,exception_type\ns,20261214,1\n','shapes.txt':'shape_id,shape_pt_sequence,shape_pt_lat,shape_pt_lon\nshape,1,33,130\nshape,2,33.0001,130.001\nshape,3,33,130.002\n'}.items():f.writestr(k,v)
 d=m.gtfs(z,'fixture license','fixture');p=m.positions(d,dt.datetime.fromisoformat('2026-12-15T01:06:00+09:00'));assert len(p)==3
 assert {v['mode'] for v in p}=={'bus','rail','air'};assert next(v for v in p if v['mode']=='air')['position'] is None
 assert all(v['position'][1]>33 for v in p if v['mode']!='air');assert not m.positions(d,dt.datetime.fromisoformat('2026-12-16T01:06:00+09:00'))
 assert m.mode('200')=='bus';assert m.mode('1200')=='ferry'
 m.publish(pathlib.Path(temp)/'feed-fixture.json',d);snap=m.snapshot(temp,[130,33],dt.datetime.fromisoformat('2026-12-15T01:06:00+09:00'));assert any(x['mode']=='rail' for x in snap['markers']) and any(x['mode']=='stop' for x in snap['markers']) and not snap['livePositions']
 ap=m.airports(b'ident,name,type,latitude_deg,longitude_deg,scheduled_service\nABC,Airport,large_airport,33,130,yes\n',b'airport_ident,closed,le_latitude_deg,le_longitude_deg,he_latitude_deg,he_longitude_deg,length_ft,surface\nABC,0,33,130,33,130.02,5000,ASP\nABC,1,33,130,33,130.02,5000,ASP\n');assert len(ap['runways'])==1 and not ap['liveFlights'];m.publish(pathlib.Path(temp)/'output.json',ap)
print('PASS GTFS bus/rail/air, midnight service date, curved shape, no invented flight, runway/closed filter')
