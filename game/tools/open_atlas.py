"""Resolve one slippy-map tile into a local immutable shape/terrain cache.
Invoked by open-earth.mjs, or directly for offline ingestion."""
from __future__ import annotations
import sys,os,math,time,json,argparse,hashlib,struct
from pathlib import Path
HERE=Path(__file__).resolve().parent
if str(HERE) not in sys.path:sys.path.insert(0,str(HERE))
for directory in [Path(sys.executable).resolve().parents[2]/'OpenEarth479'/'python',
                  HERE.parent/'python-libs',
                  HERE.parents[1]/'python-libs' if len(HERE.parents)>1 else HERE/'python-libs',
                  Path(os.getenv('NIGHTRELAY_OPEN_LIBS') or HERE/'vendor'/'open')]:
    if directory.is_dir():sys.path.insert(0,str(directory.resolve()))
os.environ.update(PROJ_NETWORK='OFF',GDAL_NUM_THREADS='1',PYTHONDONTWRITEBYTECODE='1',OPENBLAS_NUM_THREADS='1',
                  OMP_NUM_THREADS='1',GDAL_VRT_ENABLE_PYTHON='NO',GDAL_PAM_ENABLED='NO')
from open_tile import Tile,SOURCES,dumps,write,clean,numeric
from open_coverage import eligible, read_priorities, score, summarize
from open_relief import compose
from open_import import one,local_sources,sweep_stale_osmium_dirs
from open_remote import DRIVERS,Anonymous,attempt
import numpy as np

def read(file):
    try:
        if file.stat().st_size>46000000:return {}
        return json.loads(file.read_bytes())
    except Exception:return {}
def shape_key(obj,role):
    # Preserve separate versions until per-footprint adjudication; tile-local
    # feature IDs in third-party assets are not necessarily globally unique.
    if role=='buildings':pos=obj['ring']
    elif role=='indoor':pos=(obj['xy'],obj['floors'])
    elif role=='features':pos=obj['geometry']
    elif role=='roads':pos=(obj['a'],obj['b'])
    elif role=='places':pos=(obj['geo'],obj['name'])
    elif role=='structures':pos=(obj.get('kind'),obj.get('id'),obj['geo'],obj.get('openAltitude'))
    else:pos=(obj.get('kind'),obj['geo'])
    return (obj.get('openSource'),hashlib.sha1(dumps(pos)).digest())
def order(tile,role,old):
    vals={}
    for item in getattr(tile,role)+old.get(role,[]):
        k=shape_key(item,role)
        if k not in vals or score(tile,role,item)<score(tile,role,vals[k]):vals[k]=item
    def dist(q):
        if role=='buildings':p=q['ring'][0]
        elif role=='indoor':p=q['xy']
        elif role=='roads':p=q['a']
        elif 'geo' in q:p=tile.to_local(*q['geo'])
        else:return 0
        return math.dist(p,tile.focus)
    return sorted(vals.values(),key=lambda item:(*score(tile,role,item),dist(item)))
def retain_relief(tile,old):
    q=old.get('terrain') or {}
    if not q or not q.get('sources'):return
    s=q['sources'][0];n=q.get('side',0)
    if s.get('source') not in SOURCES or not 65<=n<=4097 or not isinstance(q.get('token'),str):return
    if len(q['token'])!=64 or not all(k in 'abcdef0123456789' for k in q['token']):return
    path=tile.folder/'relief'/(q['token']+'.nrh')
    if not path.is_file() or path.stat().st_size!=16+n*n*4:return
    # Read provenance masks if available. Old filled-in coarse cells must
    # never be promoted to the highest resolution on a subsequent visit.
    grid=np.memmap(path,dtype='<f4',mode='r',offset=16,shape=(n,n))
    if len(q['sources'])>1:
        owner=path.with_suffix('.nri')
        if not owner.is_file() or owner.stat().st_size!=n*n:return
        owners=np.memmap(owner,dtype='u1',mode='r',shape=(n,n))
    else:owners=None
    # Keep the previous composite mapped once. Reconstruct each contributor
    # only when needed during the final merge, with no duplicate full grids.
    tile.prior_relief=(grid,owners,q)
def join_floors(data):
    # Neither indoor-only tiles nor individual rooms may win the exterior
    # footprint election. Join surveyed horizontal levels in a separate pass.
    if not data.get('indoor') or not data.get('buildings'):return
    from shapely import Polygon,Point,STRtree
    points=[Point(*p['xy']) for p in data['indoor']]
    index=STRtree(points)
    for row in data['buildings']:
        height=row.get('observedHeight')
        if not height or height<4.6:continue
        ring=Polygon(row['ring'])
        ids=index.query(ring,predicate='contains')
        if not len(ids):continue
        candidates=sorted(z for i in ids for z in data['indoor'][i]['floors'] if math.isfinite(z))
        if not candidates:continue
        levels=[]
        for z in candidates:
            if not levels or z-levels[-1]>=2.25:levels.append(z)
        samples=[round(z-levels[0],2) for z in levels if z-levels[0]<height-2.22]
        if len(samples)<2 or len(samples)>150:continue
        if any(b-a>8.8 for a,b in zip(samples,samples[1:])) or height-samples[-1]>10.:continue
        if row.get('floors') and row['floors']!=len(samples):continue
        row['floors']=len(samples);row['openStoreys']=samples

def publish(tile,old,complete,receipt,patch_rules=None):
    for key,blob in tile.meshes.items():
        target=tile.folder/'models'/key[:2]/(key+'.nrb')
        if not target.is_file():write(target,blob)
    for tkey,tblob in getattr(tile,'textures',{}).items():
        target=tile.folder/'models'/'tex'/tkey[:2]/(tkey+'.jpg')
        if not target.is_file():write(target,tblob)
    data=dict(schema=1,tile=dict(z=14,x=tile.x,y=tile.y),size=round(tile.size,4),
        bounds=tile.bounds,updated=int(time.time()),complete=bool(complete),receipts=receipt,
        quality=os.getenv('NIGHTRELAY_QUALITY','medium').strip().lower(),
        credits={**old.get('credits',{}),**tile.credits})
    # A scene can be visually complete while an upstream archive is still advancing.
    data['queueVersion']=3
    data['priorities']=getattr(tile,'priorities',{})
    data['nextFetch']=getattr(tile,'next_fetch',int(time.time())+1800)
    data['notices']=list(getattr(tile,'notices',{}).values())[:96]
    # A JSON scene contains references, never binary meshes or raw survey
    # arrays. Each channel has an independent space reservation.
    for role,cap,limit in (('buildings',16000,11<<20),('roads',24000,6<<20),('features',10000,6<<20),
                           ('assets',2500,1<<20),('places',3200,1<<20),('indoor',6500,1<<20)):
        dest=[]
        for item in order(tile,role,old):
            b=len(dumps(item))
            if b>limit:continue
            dest.append(item);limit-=b
            if len(dest)>=cap or limit<=125:break
        data[role]=dest
    attempt(tile,lambda:join_floors(data))
    patch_stats={}
    try:
        import open_patch
        patch_stats=open_patch.apply_rules(tile,data,patch_rules)
    except Exception:
        pass
    data['terrain']=attempt(tile,lambda:compose(tile)) or old.get('terrain')
    data['coverage']=summarize(data)
    data['cityRevision']=hashlib.sha256(dumps([data['buildings'],data['priorities'].get('buildings')])).hexdigest()[:24]
    data['roadRevision']=hashlib.sha256(dumps([data['roads'],[data['priorities'].get(r) for r in ('roads','rail','bridges','tunnels')]])).hexdigest()[:24]
    data['revision']=hashlib.sha256(dumps([data[k] for k in ('buildings','roads','features','assets','places','terrain','credits','notices','patchRevision','priorities')])).hexdigest()[:24]
    folder=tile.path
    write(folder/'sources.json',dumps(dict(bounds=tile.bounds,read=tile.by_source,credit=data['credits'],notices=data['notices'],
        coverage=data['coverage'],priorities=data['priorities'],catalog=tile.catalog[:400],fallback=tile.report,attempts=receipt,patchRevision=data.get('patchRevision'),patchStats=patch_stats,quality=data['quality'])))
    if tile.structures:
        archive=read(folder/'structures.json')
        if archive.get('tile')!=data['tile']:archive={}
        saved=order(tile,'structures',archive)[:16000]
        write(folder/'structures.json',dumps(dict(schema=1,tile=data['tile'],structures=saved)))
    write(folder/'atlas.json',dumps(data))
    return dict(tag=tile.tag,revision=data['revision'],complete=complete,read=tile.by_source,
                layers=[s['source'] for s in (data['terrain'] or {}).get('sources',[])])
def assemble(args):
    tile=Tile(args.world,args.x,args.y,args.lat,args.lon,args.seconds,args.offline)
    tile.folder.mkdir(parents=True,exist_ok=True)
    tile.priorities=read_priorities(tile.folder,SOURCES,tile.bounds)
    attempt(tile,lambda:sweep_stale_osmium_dirs(tile.folder))
    old=read(tile.path/'atlas.json') if not args.replace else {}
    if old.get('schema')!=1 or old.get('tile')!=dict(z=14,x=tile.x,y=tile.y):old={}
    attempt(tile,lambda:retain_relief(tile,old))
    net=Anonymous(tile,args.megabytes<<20)
    receipts=old.get('receipts',{})
    if old.get('queueVersion')!=3:
        # Revisit PLATEAU and newly enabled adapters immediately. Keep
        # working offline meshes and all unrelated import checkpoints.
        for key in ('plateau','kr-open'):
            receipts.pop(key,None)
    if old.get('priorities',{})!=tile.priorities:
        for role,items in tile.priorities.items():
            if old.get('priorities',{}).get(role)!=items:
                for source in items:receipts.pop(source,None)
    tile.notices={n.get('key'):n for n in old.get('notices',[]) if isinstance(n,dict)}
    try:
        import open_patch
        patch_rules=open_patch.load_rules(tile.folder)
    except Exception:
        patch_rules=None
    disabled_sources=set((patch_rules or {}).get('disableSources') or ())
    selected=set(args.sources.split(',')) if args.sources else set(SOURCES)
    selected-=disabled_sources
    now=int(time.time())
    # File changes invalidate just the corresponding local receipt. One
    # failed import leaves all previously published surveys available.
    entries=local_sources(tile)
    pending=[]
    local_ids=set()
    for src,path,opt in entries:
        if src not in selected:continue
        sig='file:'+hashlib.sha256(dumps([src,opt,path.stat().st_size,path.stat().st_mtime_ns])).hexdigest()[:28]
        local_ids.add(sig)
        if not args.force and (receipts.get(sig,{}).get('done') or (not args.manual and receipts.get(sig,{}).get('next',0)>now)):continue
        pending.append((src,path,opt,sig))
    todo=[]
    for src,source in SOURCES.items():
        if src not in selected or source['driver'] not in DRIVERS or not eligible(tile,source):continue
        if args.local:continue
        record=receipts.get(src,{})
        if not args.force and record.get('next',0)>now and not (args.manual and record.get('partial')):continue
        todo.append(src)
    def priority(src):
        # Elevation and small-area city assets are loaded before worldwide
        # footprint backfills; timeouts rotate to the next unvisited layer.
        prior={'aw3d30':3.6,'copernicus':2.6,'osm':3.7,'natural-earth':3.9,'srtm':4.2}
        preference=min((v.index(src) for v in tile.priorities.values() if src in v),default=64)
        return (int(bool(receipts.get(src,{}).get('partial'))),preference,
                prior.get(src,SOURCES[src]['tier']),receipts.get(src,{}).get('last',0))
    todo.sort(key=priority)
    # Give new inputs a turn before resuming a slow, previously visited file.
    # A multi-gigabyte archive must not monopolise every live scene request.
    pending.sort(key=lambda r:receipts.get(r[3],{}).get('last',0))
    work=[(src,path,opt,sig) for src,path,opt,sig in pending]+[(src,None,{},src) for src in todo]
    complete=True;deferred=False
    for index,(src,path,opt,key) in enumerate(work):
        if time.monotonic()+.35>=tile.end:complete=False;deferred=True;break
        tile.incomplete=False
        tile.begin(src,opt.get('lod',0),opt.get('year',0),opt.get('attribution'))
        previous_task=receipts.get(key,{})
        tile.progress={} if args.force or not previous_task.get('partial') else dict(previous_task.get('progress',{}))
        t=time.monotonic()
        left=tile.end-t;many=len(work)-index
        if many<=1:budget=left
        elif path:budget=min(left,max(left/many,min(45.,left*.55)))
        else:budget=max(left/many,min(16 if SOURCES[src]['tier']==1 else 6,left*.46))
        tile.local_input=path is not None;tile.member_index=-1
        tile.deadline=min(tile.end,t+budget)
        previous=getattr(tile,'prior_relief',None)
        if src in ('srtm','aw3d30') and not path and (any(np.isfinite(a).all() for _,a in tile.relief) or previous and np.isfinite(previous[0]).all()):
            receipts[key]=dict(source=src,done=True,partial=False,covered=True,last=now,next=now+7*86400)
            continue
        before=tile.by_source.get(src,0);issues=len(tile.report);used=net.remaining
        if path:attempt(tile,lambda:one(tile,path,opt))
        else:attempt(tile,lambda:DRIVERS[SOURCES[src]['driver']](tile,net))
        expired=tile.expired();good=tile.by_source.get(src,0)-before
        if good and path and (opt.get('attribution') or opt.get('license')):
            label=clean(opt.get('attribution') or SOURCES[src]['credit'],230)
            rights=clean(opt.get('license'),260)
            key_id=tile.checkpoint(src,label,rights)
            tile.notices[key_id]=dict(key=key_id,id=src,credit=label,license=rights)
        failures=[x for x in tile.report[issues:] if x[1] not in ('FileNotFoundError','OversizedArchiveError')]
        oversized=any(x[1]=='OversizedArchiveError' for x in tile.report[issues:])
        partial=expired or tile.incomplete or bool(failures)
        if partial:complete=False
        advancing=tile.progress!=previous_task.get('progress',{})
        stalls=(int(previous_task.get('stalls',0))+1 if partial and not advancing else 0)
        if partial:
            ttl=25 if advancing else min(6*3600,120*2**min(stalls,7))
        elif oversized and not good:
            ttl=7*86400
        else:
            ttl=14*86400 if good else 86400
        if args.offline:ttl=min(ttl,1800)
        if not path and partial and not advancing and net.remaining<=0:ttl=40
        receipts[key]=dict(source=src,stalls=stalls,done=not partial,partial=partial,oversized=oversized,objects=good,bytes=used-net.remaining,
            seconds=round(time.monotonic()-t,3),last=now,next=now+ttl,
            progress=dict(list(tile.progress.items())[-1024:]) if partial else {})
    tile.deadline=tile.end
    # Keep resumable offsets even if the import folder has hundreds of files.
    queued=sorted(receipts.items(),key=lambda r:(bool(r[1].get('partial')),r[1].get('last',0)))
    active={k for k,v in SOURCES.items() if k in selected and v['driver'] in DRIVERS and eligible(tile,v) and not args.local}
    active.update(k for k in local_ids if not receipts.get(k,{}).get('done'))
    due=[receipts.get(k,{}).get('next',0) for k in active]
    tile.next_fetch=now+20 if deferred else max(now+20,min(due,default=now+3600))
    if args.offline:tile.next_fetch=now+1800
    if not args.local:
        try:
            from open_lru import prune_downloads
            prune_downloads(tile.folder)
        except Exception:
            pass
    return publish(tile,old,complete and not any(receipts.get(k,{}).get('partial') for k in active),dict(queued[-500:]),patch_rules)
def main():
    p=argparse.ArgumentParser()
    p.add_argument('world',type=Path)
    p.add_argument('x',type=int);p.add_argument('y',type=int)
    p.add_argument('--lat',type=float);p.add_argument('--lon',type=float)
    p.add_argument('--seconds',type=float,default=38);p.add_argument('--megabytes',type=int,default=120)
    p.add_argument('--offline',action='store_true',help='Local files and previously downloaded responses only')
    p.add_argument('--local',action='store_true',help='Only ingest the import index')
    p.add_argument('--sources',default='');p.add_argument('--force',action='store_true')
    p.add_argument('--manual',action='store_true',help='Resume unfinished sources immediately, preserving cursors')
    p.add_argument('--replace',action='store_true',help='Recompose without old local layers')
    p.add_argument('--quality',choices=('lite','medium','high'),default='')
    a=p.parse_args()
    if a.quality:os.environ['NIGHTRELAY_QUALITY']=a.quality
    if not (0<=a.x<16384 and 0<=a.y<16384 and 1<=a.seconds<=21600 and 1<=a.megabytes<=4000):p.error('range')
    if a.sources and not set(a.sources.split(','))<=set(SOURCES):p.error('unknown provider')
    print(json.dumps(assemble(a),ensure_ascii=True))
if __name__=='__main__':main()
