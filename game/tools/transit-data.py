"""Official GTFS schedule + OurAirports importer. No inferred flight paths or timetables.
Feed rights are explicitly supplied by operator; outputs are local derived data.
"""
import argparse,csv,datetime as dt,hashlib,io,json,math,os,pathlib,tempfile,urllib.request,zipfile
from zoneinfo import ZoneInfo
from transit_motion import Evidence, motion
from transit_journey import journey
MAX_BYTES=128*1024*1024
BASE='https://davidmegginson.github.io/ourairports-data/'
def rows(data):
    if len(data)>MAX_BYTES:raise ValueError('table size')
    return csv.DictReader(io.StringIO(data.decode('utf-8-sig'),newline=''))
def finite(value,lo,hi):
    x=float(value)
    if not math.isfinite(x) or not lo<=x<=hi:raise ValueError('coordinate/range')
    return x
def point(row,lat,lon):return [finite(row[lon],-180,180),finite(row[lat],-90,90)]
def mode(v):
    n=int(v)
    if n in (0,1,2,5,6,7,12) or 100<=n<200 or 300<=n<500 or 900<=n<1000:return 'rail' if n not in (5,6,7) else 'cable'
    if n in (3,11) or 200<=n<300 or 700<=n<800:return 'bus'
    if n==4 or 1000<=n<1100 or 1200<=n<1300:return 'ferry'
    if 1100<=n<1200:return 'air'
    return 'other'
def seconds(v):
    h,m,s=map(int,v.split(':'))
    if not 0<=h<=99 or not 0<=m<60 or not 0<=s<60:raise ValueError('time')
    return h*3600+m*60+s
def date(v):return dt.datetime.strptime(v,'%Y%m%d').date()
def distance(a,b):
    return math.hypot(((b[0]-a[0]+540)%360-180)*math.cos(math.radians((a[1]+b[1])/2)),b[1]-a[1])*111195

def gtfs(path,license,attribution):
    if not license.strip() or not attribution.strip():raise ValueError('feed license and attribution required')
    if pathlib.Path(path).stat().st_size>MAX_BYTES:raise ValueError('archive size')
    with zipfile.ZipFile(path) as z:
        entries=z.infolist();names=[i.filename for i in entries]
        if len(names)!=len(set(names)) or sum(i.file_size for i in entries)>512*1024*1024:raise ValueError('archive budget')
        def table(name,required=True):
            if name not in names:
                if required:raise ValueError('missing '+name)
                return []
            return rows(z.read(name))
        agencies=list(table('agency.txt'));zones={a.get('agency_timezone') for a in agencies}
        if len(zones)!=1:raise ValueError('single agency timezone required')
        zone=zones.pop();ZoneInfo(zone)
        stops={r['stop_id']:{'name':r.get('stop_name',''),'position':point(r,'stop_lat','stop_lon')} for r in table('stops.txt') if r.get('location_type','') in ('','0') and r.get('stop_lat') and r.get('stop_lon')}
        routes={r['route_id']:{'name':r.get('route_short_name') or r.get('route_long_name',''),'mode':mode(r['route_type']),'metro':int(r['route_type'])==1 or 400<=int(r['route_type'])<500,'tram':int(r['route_type'])==0 or 900<=int(r['route_type'])<1000} for r in table('routes.txt')}
        trips={r['trip_id']:{'route':r['route_id'],'service':r['service_id'],'shape':r.get('shape_id',''),'times':[],'stopRules':{}} for r in table('trips.txt') if r['route_id'] in routes}
        calendars={r['service_id']:{'start':date(r['start_date']).isoformat(),'end':date(r['end_date']).isoformat(),'days':[r[k]=='1' for k in ['monday','tuesday','wednesday','thursday','friday','saturday','sunday']]} for r in table('calendar.txt',False)}
        exceptions={}
        for r in table('calendar_dates.txt',False):
            k=r['service_id'];v=r['exception_type']
            if v not in ('1','2'):raise ValueError('calendar exception')
            exceptions.setdefault(k,{})[date(r['date']).isoformat()]=v=='1'
        if not calendars and not exceptions:raise ValueError('service calendar missing')
        freq={r['trip_id'] for r in table('frequencies.txt',False)}
        invalid=set(freq)
        for r in table('stop_times.txt'):
            t=trips.get(r['trip_id']); sid=r.get('stop_id')
            if t is None:continue
            try:
                if sid not in stops:raise ValueError('missing stop')
                a,b=seconds(r['arrival_time']),seconds(r['departure_time']);n=int(r['stop_sequence'])
                if b<a or n<0:raise ValueError('invalid stop time')
                t['times'].append([n,sid,a,b]);t['stopRules'][str(n)]=[r.get('pickup_type','0') in ('','0'),r.get('drop_off_type','0') in ('','0')]
            except (ValueError,KeyError):invalid.add(r['trip_id'])
        shapes={}
        for r in table('shapes.txt',False):shapes.setdefault(r['shape_id'],[]).append((int(r['shape_pt_sequence']),point(r,'shape_pt_lat','shape_pt_lon')))
        shapes={k:[p for _,p in sorted(v)] for k,v in shapes.items() if len(v)>=2 and len({i for i,_ in v})==len(v)}
        valid={}
        for k,t in trips.items():
            ts=sorted(t['times']);sid=t['service']
            if k in invalid or len(ts)<2 or (sid not in calendars and sid not in exceptions) or len({x[0] for x in ts})!=len(ts) or any(a[3]>b[2] for a,b in zip(ts,ts[1:])):continue
            t['times']=ts;valid[k]=t
        return {'schema':1,'kind':'gtfs-scheduled','source':attribution,'license':license,'timezone':zone,'routes':routes,'stops':stops,'trips':valid,'shapes':shapes,'calendars':calendars,'exceptions':exceptions,'skippedTrips':len(trips)-len(valid),'livePositions':False}

def active(doc,service,day):
    d=day.isoformat();ex=doc['exceptions'].get(service,{})
    if d in ex:return ex[d]
    c=doc['calendars'].get(service);return bool(c and c['start']<=d<=c['end'] and c['days'][day.weekday()])
def shape_stops(shape,points,max_error=60):
    # Match monotonically to projected segments; refuse mismatched geometry, not a straight shortcut.
    lengths=[0.]
    for a,b in zip(shape,shape[1:]):lengths.append(lengths[-1]+distance(a,b))
    offsets=[];prev=0.
    for p in points:
        best=None
        for i,(a,b) in enumerate(zip(shape,shape[1:])):
            length=lengths[i+1]-lengths[i]
            if length<=0 or lengths[i+1]<prev:continue
            cos=math.cos(math.radians(p[1]));dx=((b[0]-a[0]+540)%360-180)*cos;dy=b[1]-a[1];px=((p[0]-a[0]+540)%360-180)*cos;py=p[1]-a[1]
            den=dx*dx+dy*dy
            if den<1e-18:continue
            f=max(0.,(prev-lengths[i])/length,min(1.,(px*dx+py*dy)/den))
            if f>1:continue
            q=[((a[0]+f*((b[0]-a[0]+540)%360-180)+540)%360)-180,a[1]+f*dy];err=distance(p,q);off=lengths[i]+length*f
            if best is None or err<best[0]:best=(err,off)
        if best is None or best[0]>max_error:return None
        prev=best[1];offsets.append(prev)
    return lengths,offsets

def at_offset(shape,lengths,s):
    import bisect
    i=min(len(shape)-2,max(0,bisect.bisect_right(lengths,s)-1));a,b=shape[i:i+2];f=(s-lengths[i])/max(1e-9,lengths[i+1]-lengths[i]);return [((a[0]+f*((b[0]-a[0]+540)%360-180)+540)%360)-180,a[1]+f*(b[1]-a[1])]
def positions(doc,instant,limit=2048,center=None,evidence=None):
    if instant.tzinfo is None:raise ValueError('timezone-aware instant required')
    local=instant.astimezone(ZoneInfo(doc['timezone']));out=[];motion_budget=48
    for days in range(5):
        day=local.date()-dt.timedelta(days=days);base=dt.datetime.combine(day,dt.time(12),tzinfo=local.tzinfo).astimezone(dt.timezone.utc)-dt.timedelta(hours=12);s=(instant.astimezone(dt.timezone.utc)-base).total_seconds()
        for k,t in doc['trips'].items():
            ts=t['times'];r=doc['routes'][t['route']]
            if center and not any(distance(doc['stops'][x[1]]['position'],center)<50000 for x in ts):continue
            if s<ts[0][2] or s>ts[-1][3] or not active(doc,t['service'],day):continue
            pos=None;state='unlocated'
            # Airport schedules are informational only; no inferred air routes or altitude.
            for _,sid,a,b in ts:
                if a<=s<=b:pos=doc['stops'][sid]['position'];state='at_stop';break
            if pos is None and r['mode']!='air':
                shape=doc['shapes'].get(t['shape']);match=shape_stops(shape,[doc['stops'][x[1]]['position'] for x in ts]) if shape and len(shape)<=10000 and len(shape)*len(ts)<=1000000 else None
                if match:
                    lengths,offsets=match
                    for i,(a,b) in enumerate(zip(ts,ts[1:])):
                        if a[3]<s<b[2]:pos=at_offset(shape,lengths,offsets[i]+(offsets[i+1]-offsets[i])*(s-a[3])/(b[2]-a[3]));state='scheduled_estimate';break
            vehicle={'trip':k,'serviceDate':day.isoformat(),'mode':r['mode'],'route':r['name'],'position':pos,'state':state,'physicalSpawnAuthorized':False,'tram':r.get('tram',False),'metro':r.get('metro',False)}
            if motion_budget>0 and evidence is not None and center is not None and pos is not None and r['mode'] in ('rail','bus') and distance(pos,center)<1000:
                motion_budget-=1;vehicle['motion']=motion(doc,t,s,shape_stops,at_offset,evidence,r['mode'])
            out.append(vehicle)
            if len(out)>=limit:return out
    return out

def airports(airport_bytes,runway_bytes):
    ap={}
    for r in rows(airport_bytes):
        if r.get('type')=='closed' or not r.get('ident'):continue
        try:ap[r['ident']]={'id':r['ident'],'name':r.get('name',''),'position':point(r,'latitude_deg','longitude_deg'),'iata':r.get('iata_code',''),'scheduledService':r.get('scheduled_service')=='yes'}
        except (KeyError,ValueError):continue
    rw=[]
    for r in rows(runway_bytes):
        if r.get('airport_ident') not in ap or r.get('closed')=='1':continue
        try:a=point(r,'le_latitude_deg','le_longitude_deg');b=point(r,'he_latitude_deg','he_longitude_deg');length=finite(r['length_ft'],1,100000)*.3048
        except (KeyError,ValueError):continue
        
        try:width=finite(r.get('width_ft',''),1,10000)*.3048
        except (ValueError,TypeError):width=0
        rw.append({'airport':r['airport_ident'],'ends':[a,b],'lengthMeters':length,'widthMeters':width,'surface':r.get('surface','')})
    return {'schema':1,'kind':'airport-infrastructure','source':'OurAirports / public domain','airports':list(ap.values()),'runways':rw,'liveFlights':False}
def publish(path,doc):
    path=pathlib.Path(path);path.parent.mkdir(parents=True,exist_ok=True);fd,tmp=tempfile.mkstemp(dir=path.parent,prefix='.transit-')
    try:
        with os.fdopen(fd,'w',encoding='utf-8') as f:json.dump(doc,f,ensure_ascii=False,separators=(',',':'),allow_nan=False)
        os.replace(tmp,path)
    finally:
        if os.path.exists(tmp):os.unlink(tmp)
def download(name):
    with urllib.request.urlopen(BASE+name,timeout=30) as f:b=f.read(MAX_BYTES+1)
    if len(b)>MAX_BYTES:raise ValueError('download limit')
    return b

def upcoming_calls(doc,key,day,at):
    trip=doc['trips'][key]
    zone=ZoneInfo(doc['timezone'])
    base=(dt.datetime.combine(dt.date.fromisoformat(day),dt.time(12),tzinfo=zone).astimezone(dt.timezone.utc)-dt.timedelta(hours=12)).timestamp()
    result=[]
    for seq,sid,a,b in trip['times']:
        if base+b<at-18:continue
        flags=trip.get('stopRules',{}).get(str(seq),[False,False])
        if not any(flags):continue
        result.append({'stop':sid,'name':doc['stops'][sid]['name'][:64],
                       'arrival':base+a,'departure':base+b,'dropoff':bool(flags[1])})
        if len(result)>=12:break
    return result

def occupied_trip(doc,source,ident,epoch,evidence):
    # The local simulation may be late after a traffic queue or extra
    # boarding time. Continue its actual position on the timetable.
    clock=dt.datetime.fromtimestamp(int(epoch),dt.timezone.utc)
    zone=ZoneInfo(doc['timezone']);local=clock.astimezone(zone)
    for days in range(5):
        day=local.date()-dt.timedelta(days=days)
        base=dt.datetime.combine(day,dt.time(12),tzinfo=zone).astimezone(dt.timezone.utc)-dt.timedelta(hours=12)
        sec=(clock-base).total_seconds()
        for key,trip in doc['trips'].items():
            ts=trip['times']
            if not ts or sec<ts[0][2] or sec>ts[-1][3]:continue
            if hashlib.sha256((source+'|'+key+'|'+day.isoformat()).encode()).hexdigest()!=ident:continue
            if not active(doc,trip['service'],day):return None
            route=doc['routes'][trip['route']]
            samples=motion(doc,trip,sec,shape_stops,at_offset,evidence,route['mode'])
            if not samples:return None
            return {'id':ident,'start':clock.timestamp(),'calls':upcoming_calls(doc,key,day.isoformat(),clock.timestamp()),'mode':'tram' if route.get('tram') else route['mode'],
                    'metro':route.get('metro',False),'name':route['name'],'samples':samples}
    return None

def snapshot(root,center,instant,rider='',clock=0):
    instant=instant.replace(microsecond=0)
    occupied=None
    if len(rider)!=64 or not 0<clock<=instant.timestamp()+2:rider=''
    root=pathlib.Path(root);markers=[];credits=[];errors=[];vehicles=[];runways=[];npc_plans=[];evidence=Evidence(root.parent/'overture-vectors-v3',center)
    def nearby(p,r=30000):return distance(p,center)<=r
    for f in sorted(root.glob('feed-*.json'))[:24]:
        try:
            if f.stat().st_size>128*1024*1024:raise ValueError('feed JSON budget')
            doc=json.loads(f.read_text('utf-8'));credit=doc['source']+' | '+doc['license'];credits.append(credit)
            if rider and occupied is None:
                occupied=occupied_trip(doc,f.name,rider,clock,evidence)
            current=positions(doc,instant,512,center,evidence)
            from transit_transfer import plan_transfer
            if not npc_plans:
                plan=plan_transfer(doc,current,f.name,instant,active,distance,center)
                if plan:npc_plans.append(plan)
            for v in current:
                if v.get('motion'):
                    ident=hashlib.sha256((f.name+'|'+v['trip']+'|'+v['serviceDate']).encode()).hexdigest()
                    vehicles.append({'id':ident,'calls':upcoming_calls(doc,v['trip'],v['serviceDate'],instant.timestamp()),'mode':'tram' if v.get('tram') else v['mode'],'metro':v.get('metro',False),'name':v['route'],'samples':v['motion']})
                if v['position'] and nearby(v['position']):markers.append({'position':v['position'],'mode':v['mode'],'name':v['route'],'state':v['state']})
            stop_modes={}
            for t in doc['trips'].values():
                kind=doc['routes'][t['route']]['mode']
                for _,sid,_,_ in t['times']:stop_modes.setdefault(sid,set()).add(kind)
            for sid,stop in doc['stops'].items():
                if nearby(stop['position'],10000) and sid in stop_modes:markers.append({'position':stop['position'],'mode':'stop','name':stop['name'],'state':','.join(sorted(stop_modes[sid]))})
        except Exception as e:errors.append(f.name+': '+str(e)[:200])
    f=root/'airports.json'
    if f.is_file():
        try:
            if f.stat().st_size>128*1024*1024:raise ValueError('airport JSON budget')
            doc=json.loads(f.read_text('utf-8'));credits.append(doc['source'])
            runways=[r for r in doc.get('runways',[]) if any(nearby(p,15000) for p in r['ends'])][:128]
            for a in doc['airports']:
                if nearby(a['position'],150000):markers.append({'position':a['position'],'mode':'airport','name':a['name'],'state':'infrastructure'})
        except Exception as e:errors.append(f.name+': '+str(e)[:200])
    # Nearest first within each category, with airports protected from dense stop feeds.
    markers=sorted(markers,key=lambda x:distance(x['position'],center));caps={'stop':256,'airport':48};counts={};out=[]
    for x in markers:
        k=x['mode'];n=counts.get(k,0)
        if n>=caps.get(k,96):continue
        counts[k]=n+1;out.append(x)
    vehicles.sort(key=lambda v:(v['id']!=rider,distance(v['samples'][0]['position'],center),v['id']))
    if occupied:vehicles=[occupied]+[v for v in vehicles if v['id']!=rider]
    vehicles=vehicles[:24]
    return {'schema':1,'kind':'transit-snapshot','center':center,'time':instant.isoformat(),'markers':out,'vehicles':vehicles,'runways':runways,'npcPlans':npc_plans,'epoch':instant.timestamp(),'credits':list(dict.fromkeys(credits)),'errors':errors,'livePositions':False}

def main():
    p=argparse.ArgumentParser();sub=p.add_subparsers(dest='command',required=True)
    g=sub.add_parser('gtfs');g.add_argument('zip');g.add_argument('output');g.add_argument('--license',required=True);g.add_argument('--attribution',required=True)
    a=sub.add_parser('airports');a.add_argument('output');a.add_argument('--local',nargs=2)
    q=sub.add_parser('positions');q.add_argument('input');q.add_argument('instant');q.add_argument('output')
    l=sub.add_parser('snapshot');l.add_argument('root');l.add_argument('lat',type=float);l.add_argument('lon',type=float);l.add_argument('output')
    l.add_argument('--rider',default='');l.add_argument('--clock',type=int,default=0)
    j=sub.add_parser('journey');j.add_argument('input');j.add_argument('origin');j.add_argument('destination');j.add_argument('instant');j.add_argument('output')
    a=p.parse_args()
    if a.command=='gtfs':doc=gtfs(a.zip,a.license,a.attribution)
    elif a.command=='airports':doc=airports(*([pathlib.Path(v).read_bytes() for v in a.local] if a.local else [download('airports.csv'),download('runways.csv')]))
    elif a.command=='snapshot':doc=snapshot(a.root,[finite(a.lon,-180,180),finite(a.lat,-90,90)],dt.datetime.now(dt.timezone.utc),a.rider,a.clock)
    elif a.command=='journey':doc={'kind':'scheduled-journey','journey':journey(json.loads(pathlib.Path(a.input).read_text('utf-8')),a.origin,a.destination,dt.datetime.fromisoformat(a.instant),active)}
    else:doc={'kind':'scheduled-estimates','vehicles':positions(json.loads(pathlib.Path(a.input).read_text('utf-8')),dt.datetime.fromisoformat(a.instant))}
    publish(a.output,doc);print(json.dumps({'kind':doc['kind'],'output':a.output},ensure_ascii=False))
if __name__=='__main__':main()
