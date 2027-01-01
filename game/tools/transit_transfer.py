"""One bounded, exact-stop, scheduled NPC transfer from an observed active service.
Does not infer paths between platforms; both boarding services must later have verified motion.
"""
import datetime as dt,hashlib,math
from zoneinfo import ZoneInfo

def identity(feed,trip,day):return hashlib.sha256((feed+'|'+trip+'|'+day).encode()).hexdigest()

def plan_transfer(doc,vehicles,feed,instant,active,distance,center):
    zone=ZoneInfo(doc['timezone']);checks=0
    for v in vehicles[:24]:
        samples=v.get('motion') or []
        if len(samples)<2 or not samples[0].get('pickup') or not samples[0].get('stop'):continue
        key=v['trip'];day=v['serviceDate'];d=dt.date.fromisoformat(day);base=(dt.datetime.combine(d,dt.time(12),tzinfo=zone).astimezone(dt.timezone.utc)-dt.timedelta(hours=12)).timestamp();now=instant.timestamp()-base
        first=doc['trips'][key];times=first['times'];rules=first.get('stopRules',{});origin=samples[0]['stop'];starts=[i for i,t in enumerate(times) if t[1]==origin and t[2]<=now<t[3] and rules.get(str(t[0]),[False,False])[0]]
        if not starts:continue
        candidates={t[1]:t[2] for t in times[starts[0]+1:] if now<t[2]<=now+600 and rules.get(str(t[0]),[False,False])[1] and distance(doc['stops'][t[1]]['position'],center)<1500}
        if not candidates:continue
        for other,t in doc['trips'].items():
            checks+=1
            if checks>10000:return None
            if other==key or doc['routes'][t['route']]['mode'] not in ('bus','rail') or not active(doc,t['service'],d):continue
            rr=t.get('stopRules',{})
            for i,stop in enumerate(t['times'][:-1]):
                arr=candidates.get(stop[1]);dep=stop[3]
                if arr is None or not arr+120<=dep<=arr+600 or not rr.get(str(stop[0]),[False,False])[0] or stop[3]<=stop[2]:continue
                target=next((x for x in t['times'][i+1:] if x[2]<=dep+600 and rr.get(str(x[0]),[False,False])[1] and x[3]>x[2] and distance(doc['stops'][x[1]]['position'],center)<1500),None)
                if target:return {'first':identity(feed,key,day),'second':identity(feed,other,day),'origin':origin,'transfer':stop[1],'destination':target[1],'expires':base+target[3]+60,'scheduledOnly':True}
    return None
