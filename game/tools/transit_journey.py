"""Earliest-arrival scheduled journey, same-stop transfers only.
No invented walking links, air routes or live availability. Times are UTC seconds.
"""
import datetime as dt
from zoneinfo import ZoneInfo

def connections(doc,instant,active,horizon=14400,limit=250000):
    if instant.tzinfo is None or not 0<horizon<=86400:raise ValueError('journey time')
    start=instant.timestamp();end=start+horizon;zone=ZoneInfo(doc['timezone']);local=instant.astimezone(zone).date();out=[]
    # GTFS service-day origin matches transit-data.py, including after-midnight trips.
    for delta in range(-4,2):
        day=local+dt.timedelta(days=delta);base=(dt.datetime.combine(day,dt.time(12),tzinfo=zone).astimezone(dt.timezone.utc)-dt.timedelta(hours=12)).timestamp()
        for key,trip in doc['trips'].items():
            if not active(doc,trip['service'],day):continue
            route=doc['routes'][trip['route']];times=trip['times'];rules=trip.get('stopRules',{})
            if route['mode'] not in ('bus','rail','ferry','cable'):continue
            for i,(a,b) in enumerate(zip(times,times[1:])):
                dep,arr=base+a[3],base+b[2]
                if dep<start or arr>end or arr<=dep:continue
                out.append((dep,arr,(day.isoformat(),key),i,a[1],b[1],bool(rules.get(str(a[0]),[False,False])[0]),bool(rules.get(str(b[0]),[False,False])[1]),route['mode'],route['name']))
                if len(out)>limit:raise ValueError('journey connection budget')
    return sorted(out,key=lambda c:(c[0],c[1],c[2],c[3]))

def journey(doc,origin,destination,instant,active,min_transfer=120,horizon=14400):
    if origin not in doc['stops'] or destination not in doc['stops'] or not 0<=min_transfer<=1800:raise ValueError('journey stops/transfer')
    now=instant.timestamp();ready={origin:(now,[])};onboard={}
    for dep,arr,trip,i,a,b,pickup,dropoff,mode,name in connections(doc,instant,active,horizon):
        prev=onboard.get(trip);board=ready.get(a);path=None
        if prev and prev[0]==i-1:path=prev[1]
        elif pickup and board and board[0]+(min_transfer if board[1] else 0)<=dep:path=board[1]
        if path is None:continue
        step={'trip':list(trip),'from':a,'to':b,'departure':dep,'arrival':arr,'mode':mode,'route':name}
        if path and path[-1]['trip']==step['trip']:
            updated=dict(path[-1],to=b,arrival=arr);path=path[:-1]+[updated]
        else:path=path+[step]
        onboard[trip]=(i,path)
        if dropoff and (b not in ready or arr<ready[b][0]):ready[b]=(arr,path)
    result=ready.get(destination)
    return None if result is None else {'arrival':result[0],'legs':result[1],'scheduledOnly':True}
