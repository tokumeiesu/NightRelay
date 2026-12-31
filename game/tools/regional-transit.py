"""Location-scoped, licensed scheduled feeds. Never invent service or send location to provider.
Only a fixed catalog of public endpoints; bounded downloads, per-feed process locks,
atomic publish, old cache on error, and persisted retry cooldown.
"""
import argparse, importlib.util, json, os, pathlib, tempfile, time, urllib.request, urllib.parse
from contextlib import contextmanager
spec=importlib.util.spec_from_file_location('nr_transit',pathlib.Path(__file__).with_name('transit-data.py'))
transit=importlib.util.module_from_spec(spec);spec.loader.exec_module(transit)
CATALOG=(
 {'id':'hsl','bounds':[24.1,59.8,25.8,60.8],'url':'https://infopalvelut.storage.hsldev.com/gtfs/hsl.zip','host':'infopalvelut.storage.hsldev.com','credit':'Helsinki Region Transport (HSL), converted GTFS','license':'CC BY 4.0','terms':'https://www.hsl.fi/en/hsl/open-data'},
 {'id':'nagasaki-pref','bounds':[129.4,32.5,130.5,33.15],'metadata':'https://data.bodik.jp/api/3/action/package_show?id=420000_nagasakikeneibus','resource':'97f91f64-2124-4bf1-b3e3-422de17fc080','host':'data.bodik.jp','credit':'長崎県交通局 / 長崎県営バスGTFS（変換）','license':'CC BY 4.0','terms':'https://data.bodik.jp/dataset/420000_nagasakikeneibus'},
 {'id':'auckland','bounds':[174.35,-37.35,175.35,-36.15],'url':'https://gtfs.at.govt.nz/gtfs.zip','host':'gtfs.at.govt.nz','credit':'Auckland Transport (converted GTFS)','license':'CC BY 4.0','terms':'https://at.govt.nz/about-us/at-data-sources/general-transit-feed-specification'},
 {'id':'vbb','bounds':[11.25,51.25,14.9,53.65],'url':'https://unternehmen.vbb.de/gtfs','host':'unternehmen.vbb.de','credit':'Verkehrsverbund Berlin-Brandenburg GmbH (VBB), converted GTFS','license':'CC BY 4.0','terms':'https://unternehmen.vbb.de/digitale-services/datensaetze'},
)
MAX=128*1024*1024

def selected(lat,lon):
    transit.finite(lat,-90,90);transit.finite(lon,-180,180)
    return [f for f in CATALOG if f['bounds'][0]<=lon<=f['bounds'][2] and f['bounds'][1]<=lat<=f['bounds'][3]]

def allowed(url,host):
    u=urllib.parse.urlsplit(url);return u.scheme=='https' and u.hostname==host and not u.username and not u.password and u.port in (None,443)

def fetch(url,host,limit):
    if not allowed(url,host):raise ValueError('unapproved provider URL')
    class NoRedirect(urllib.request.HTTPRedirectHandler):
        def redirect_request(self,req,fp,code,msg,headers,newurl):
            if not allowed(newurl,host):raise ValueError('unapproved redirect')
            return super().redirect_request(req,fp,code,msg,headers,newurl)
    opener=urllib.request.build_opener(NoRedirect());deadline=time.monotonic()+180
    with opener.open(urllib.request.Request(url,headers={'User-Agent':'NightRelay/0.3.27 (scheduled transit cache)'}),timeout=20) as res:
        if not allowed(res.geturl(),host):raise ValueError('provider redirect')
        declared=res.headers.get('Content-Length');data=bytearray()
        if declared and int(declared)>limit:raise ValueError('download budget')
        while True:
            if time.monotonic()>deadline:raise TimeoutError('download deadline')
            chunk=res.read(min(1024*1024,limit+1-len(data)))
            if not chunk:break
            data.extend(chunk)
            if len(data)>limit:raise ValueError('download budget')
        if not data or declared and len(data)!=int(declared):raise ValueError('empty or truncated download')
        return bytes(data)

@contextmanager
def lock(root,key):
    with open(root/(key+'.lock'),'a+b') as f:
        f.seek(0,2)
        if not f.tell():f.write(b'0');f.flush()
        f.seek(0)
        try:
            if os.name=='nt':
                import msvcrt;msvcrt.locking(f.fileno(),msvcrt.LK_NBLCK,1)
            else:
                import fcntl;fcntl.flock(f,fcntl.LOCK_EX|fcntl.LOCK_NB)
        except OSError:yield False;return
        yield True

def refresh(root,key,output,producer,now=None,ttl=86400):
    root=pathlib.Path(root);root.mkdir(parents=True,exist_ok=True);now=time.time() if now is None else now
    state=root/(key+'.status.json');output=root/output
    with lock(root,key) as acquired:
        if not acquired:return 'busy'
        try:previous=json.loads(state.read_text('utf-8'))
        except (OSError,ValueError):previous={}
        if output.is_file() and 0<=now-previous.get('success',-1)<ttl:return 'cached'
        if 0<=now-previous.get('attempt',-1)<900:return 'cooldown'
        transit.publish(state,{'attempt':now,'success':previous.get('success',-1),'state':'fetching'})
        try:
            doc=producer();transit.publish(output,doc)
            transit.publish(state,{'attempt':now,'success':now,'state':'ready'});return 'updated'
        except Exception as e:
            transit.publish(state,{'attempt':now,'success':previous.get('success',-1),'state':'error','error':str(e)[:400]});return 'error'

def source_url(source,get):
    if 'url' in source:return source['url']
    meta=json.loads(get(source['metadata'],source['host'],2*1024*1024))
    doc=meta['result']
    if not meta.get('success') or doc.get('license_id')!='cc-by-40-intl':raise ValueError('provider license changed')
    item=next((r for r in doc['resources'] if r['id']==source['resource'] and r.get('format','').upper()=='GTFS'),None)
    if not item or not allowed(item['url'],source['host']):raise ValueError('provider resource changed')
    return item['url']

def feed(source,get=fetch):
    data=get(source_url(source,get),source['host'],MAX)
    with tempfile.TemporaryDirectory() as temp:
        p=pathlib.Path(temp)/'feed.zip';p.write_bytes(data);doc=transit.gtfs(p,source['license'],source['credit'])
    if not doc['trips']:raise ValueError('empty schedule')
    doc['terms']=source['terms'];return doc

def region(root,lat,lon,get=fetch,now=None):
    return {s['id']:refresh(root,s['id'],'feed-auto-'+s['id']+'.json',lambda s=s:feed(s,get),now) for s in selected(lat,lon)}

def main():
    p=argparse.ArgumentParser();p.add_argument('root');p.add_argument('--airports',action='store_true');p.add_argument('--region',nargs=2,type=float);a=p.parse_args()
    if a.airports:print(json.dumps({'airports':refresh(a.root,'airports-auto-v2','airports.json',lambda:transit.airports(transit.download('airports.csv'),transit.download('runways.csv')),ttl=7*86400)}))
    elif a.region:print(json.dumps(region(a.root,*a.region)))
    else:p.error('select airports or region')
if __name__=='__main__':main()
