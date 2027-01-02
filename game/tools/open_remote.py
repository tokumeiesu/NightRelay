"""Bounded, anonymous public catalog access. No API keys, shell commands, or
user-provided network routes. Only the local importer reads local file paths."""
from __future__ import annotations
import os,json,time,math,io,re,struct,html,hashlib,csv,gzip,ssl,socket
from pathlib import Path
from urllib.request import Request,build_opener,HTTPRedirectHandler,HTTPSHandler
from urllib.parse import urlparse,urljoin,urlencode,quote,unquote
from urllib.error import HTTPError
import open_cache
from open_tile import SOURCES,dumps,write,transformer,clean
from open_models import tileset,cityjson
from open_import import one,feature,sequence,csv_buildings
from rasterio.warp import transform_bounds

def ssl_context():
    try:
        import certifi
        return ssl.create_default_context(cafile=certifi.where())
    except Exception:
        return ssl.create_default_context()

HOSTS={
 'de-region':('data.geobasis-bb.de',),'sg-open':('api-open.data.gov.sg',),
 'aw3d30':('data.earth.jaxa.jp','s3.ap-northeast-1.wasabisys.com'),
 'osm':('download.geofabrik.de',),
 'paris-bati':('opendata.paris.fr',),'ca-vancouver':('opendata.vancouver.ca',),
 'nyc-outline':('data.cityofnewyork.us',),
 'plateau':('api.plateauview.mlit.go.jp','assets.cms.plateau.reearth.io','assets.cms.plateauview.mlit.go.jp','tile.plateauview.mlit.go.jp','assets.plateauview.mlit.go.jp','www.geospatial.jp'),
 '3dbag':('api.3dbag.nl','archive.3dbag.nl'),'swissbuildings3d':('3d.geo.admin.ch','data.geo.admin.ch'),
 'swissalti3d':('data.geo.admin.ch',),'ign-topo':('data.geopf.fr',),'ign-lidar':('data.geopf.fr','storage.sbg.cloud.ovh.net'),
 'de-nrw':('www.opengeodata.nrw.de','opengeodata.nrw.de'),'de-by':('geodaten.bayern.de','download1.bayernwolke.de','download2.bayernwolke.de'),
 'de-be':('daten.berlin.de','gdi.berlin.de','fbinter.stadt-berlin.de','data.geobasis-bb.de','datenregister.berlin.de','bbo.berlin.de'),
 'de-muc':('opendata.muenchen.de','geoportal.muenchen.de','geoservices.muenchen.de'),
 'de-hh':('suche.transparenz.hamburg.de','daten.transparenz.hamburg.de','geodienste.hamburg.de','daten-hamburg.de'),
 'nyc':('maps.nyc.gov','www.nyc.gov','www1.nyc.gov','s-media.nyc.gov','data.cityofnewyork.us','data-api.planning.nyc.gov'),
 'helsinki':('hri.fi','kartta.hel.fi','3d.hel.fi','www.hel.fi','avoindata.hel.fi'),
 'usgs-3dep':('tnmaccess.nationalmap.gov','prd-tnm.s3.amazonaws.com','prd-tnm.s3.us-west-2.amazonaws.com','usgs-lidar-public.s3.amazonaws.com'),
 'zoomstack':('api.os.uk','osdatahub.os.uk','downloads.os.uk'),
 'ea-lidar':('environment.data.gov.uk','data.gov.uk'),
 'elvis':('elevation.fsdf.org.au','elevation-coverage.fsdf.org.au','services.ga.gov.au','ecat.ga.gov.au','pid.geoscience.gov.au','data.gov.au','s3-ap-southeast-2.amazonaws.com'),
 'linz':('nz-elevation.s3.ap-southeast-2.amazonaws.com','nz-elevation.s3.amazonaws.com','data.linz.govt.nz','nz-elevation.s3-ap-southeast-2.amazonaws.com'),
 'ms-buildings':('bfppub.z5.web.core.windows.net','raw.githubusercontent.com','bfppub.blob.core.windows.net','minedbuildings.blob.core.windows.net'),
 'open-buildings':('storage.googleapis.com',),'natural-earth':('raw.githubusercontent.com','naturalearth.s3.amazonaws.com'),
 'copernicus':('copernicus-dem-30m.s3.amazonaws.com','copernicus-dem-30m.s3.eu-central-1.amazonaws.com'),
 'srtm':('e4ftl01.cr.usgs.gov','step.esa.int','srtm.csi.cgiar.org','s3.amazonaws.com','elevation-tiles-prod.s3.amazonaws.com')}
def allowed(tile,url):
    u=urlparse(url)
    if (u.scheme!='https' or u.hostname not in HOSTS.get(tile.source,()) or u.username or u.password or
        u.port not in (None,443) or len(url)>3800 or '\\' in url or re.search('(?:token|signature|key|credential|password|authorization)=',u.query,re.I)):
        raise ValueError('not an anonymous catalog resource')
    if u.hostname=='s3.ap-northeast-1.wasabisys.com' and not u.path.startswith('/je-pds/cog/v1/JAXA.EORC_ALOS.PRISM_AW3D30.'):raise ValueError('JAXA elevation only')
    if u.hostname=='storage.googleapis.com' and not u.path.startswith('/open-buildings-data/'):raise ValueError('not an Open Buildings file')
    if u.hostname=='s3.amazonaws.com' and not u.path.startswith('/elevation-tiles-prod/'):raise ValueError('not terrain tiles')
    if u.hostname=='bfppub.z5.web.core.windows.net' and not re.fullmatch(r'/\d{4}-\d\d-\d\d/global-buildings\.geojsonl/[^?]+',unquote(u.path)):raise ValueError('building parts only')
    if u.hostname=='s-media.nyc.gov' and u.path!='/agencies/oti/DA_WISE_GML.zip':raise ValueError('NYC CityGML archive only')
    if u.hostname=='raw.githubusercontent.com' and not u.path.startswith(('/microsoft/GlobalMLBuildingFootprints/','/nvkelso/natural-earth-vector/')):raise ValueError('repository')
    return url
class Redirect(HTTPRedirectHandler):
    max_redirections=3
    def __init__(self,tile):self.tile=tile
    def redirect_request(self,req,fp,code,msg,headers,newurl):
        return super().redirect_request(req,fp,code,msg,headers,allowed(self.tile,newurl))
class OversizedArchiveError(ValueError):
    """Remote archive exceeds the bounded per-tile automatic intake limit."""

class Anonymous:
    SOURCE_HIT_LIMIT=65
    GLOBAL_HIT_LIMIT=360
    def __init__(self,tile,ceiling):
        self.tile=tile;self.ceiling=ceiling;self.remaining=ceiling
        self._hits=0;self.source_hits={}
        self.opener=build_opener(Redirect(tile),HTTPSHandler(context=ssl_context()))
        self.files=tile.folder/'downloads'
    @property
    def hits(self):
        return self._hits
    @hits.setter
    def hits(self,value):
        delta=value-self._hits
        self._hits=value
        if delta>0 and self.tile is not None:
            src=self.tile.source or ''
            self.source_hits[src]=self.source_hits.get(src,0)+delta
    def source_exhausted(self):
        src=(self.tile.source or '') if self.tile is not None else ''
        return self.source_hits.get(src,0)>=self.SOURCE_HIT_LIMIT or self._hits>=self.GLOBAL_HIT_LIMIT
    def getfile(self,url,limit=60<<20,meta=False,ext=None):
        tile=self.tile
        allowed(tile,url)
        ext=ext or Path(urlparse(url).path).suffix.lower()
        if not re.fullmatch(r'\.[a-z0-9]{1,12}',ext):ext='.bin'
        token=hashlib.sha256(url.encode()).hexdigest()
        path=self.files/tile.source/(token+ext)
        usable,fresh=open_cache.known(path,limit,meta)
        busy=tile.offline or tile.expired() or self.remaining<=0 or self.source_exhausted()
        if usable and (fresh or busy):return path
        if busy:raise TimeoutError('deferred by data budget')
        missing=path.with_name(path.name+'.absent')
        if not usable and missing.exists() and time.time()-missing.stat().st_mtime<7*86400:
            raise FileNotFoundError('not available for this coverage')
        # One writer per cache shard across processes. OS locks are released
        # after a forced worker exit as well; no stale PID file to delete.
        path.parent.mkdir(parents=True,exist_ok=True)
        gates=self.files/'.gates';gates.mkdir(parents=True,exist_ok=True)
        with (gates/token[:2]).open('a+b') as lock:
            try:
                lock.seek(0)
                if os.name=='nt':
                    import msvcrt
                    msvcrt.locking(lock.fileno(),msvcrt.LK_NBLCK,1)
                else:
                    import fcntl
                    fcntl.flock(lock.fileno(),fcntl.LOCK_EX|fcntl.LOCK_NB)
            except OSError:
                raise TimeoutError('another terrain worker is writing this cache shard')
            with open_cache.exclusive(path):
                usable,fresh=open_cache.known(path,limit,meta)
                if usable and (fresh or open_cache.current(self,url,path,meta)):return path
                try:return self._transfer(url,path,limit,meta,token)
                except (OSError,ValueError) as exc:
                    if usable:
                        tile.incomplete=True;return path
                    if isinstance(exc,HTTPError) and exc.code in (404,410):
                        write(missing,b'absent');raise FileNotFoundError('outside source coverage') from exc
                    raise
    def _transfer(self,url,path,limit,meta,token):
        self.hits+=1
        tile=self.tile
        left=min(tile.end,tile.deadline)-time.monotonic()
        headers={'User-Agent':'NightRelay local geodata reader/0.3','Accept-Encoding':'identity'}
        part=path.with_name(path.name+'.pending')
        state=path.with_name(path.name+'.resume')
        prefix=0;record={}
        if not meta and part.is_file() and state.is_file() and state.stat().st_size<2048:
            try:
                record=json.loads(state.read_bytes())
                stamp=record.get('validator')
                length=part.stat().st_size;total=record.get('total')
                if (record.get('url')==token and isinstance(stamp,str) and 0<len(stamp)<=512 and
                    stamp.isascii() and not re.search(r'[\x00-\x1f\x7f]',stamp) and
                    isinstance(total,int) and 0<length<total<=limit and time.time()-state.stat().st_mtime<86400*7):
                    prefix=length
                    headers['Range']=f'bytes={prefix}-'
                    headers['If-Range']=stamp
            except (OSError,ValueError,AttributeError):record={}
        try:
            response=self.opener.open(Request(url,headers=headers),timeout=max(.3,min(left,8.)))
        except HTTPError as exc:
            if prefix and exc.code in (400,412,416):state.unlink(missing_ok=True)
            raise
        with response:
            length=int(response.headers.get('Content-Length') or 0)
            etag=response.headers.get('ETag') or ''
            stamp=etag if etag.startswith('"') and etag.endswith('"') else response.headers.get('Last-Modified')
            if response.status==206:
                content=re.fullmatch(r'bytes (\d+)-(\d+)/(\d+)',response.headers.get('Content-Range',''))
                if (not prefix or not content or int(content[1])!=prefix or int(content[3])!=record['total'] or
                    int(content[2])>=record['total'] or (length and int(content[2])+1-prefix!=length) or
                    stamp and stamp!=record['validator']):
                    state.unlink(missing_ok=True)
                    raise ValueError('changed source while resuming')
                total=record['total'];stamp=record['validator']
            elif response.status==200:
                prefix=0;total=length
            else:raise ValueError('geographic response status')
            if total>limit:raise OversizedArchiveError('large archive: local intake available')
            can_resume=bool(stamp and not meta and total>=1024*1024 and len(stamp)<=512 and
                            response.headers.get('Content-Encoding','identity').lower()=='identity')
            if total-prefix>self.remaining and (not can_resume or not prefix and 'bytes' not in response.headers.get('Accept-Ranges','').lower()):
                raise TimeoutError('remaining allowance too small for this response')
            if not prefix:state.unlink(missing_ok=True)
            received=prefix
            try:
                with part.open('ab' if prefix else 'wb') as sink:
                    if can_resume:write(state,dumps(dict(url=token,validator=stamp,total=total)))
                    while not total or received<total:
                        if tile.expired() or self.remaining<=0:raise TimeoutError('source paused at byte '+str(received))
                        request=min(256*1024,self.remaining,limit-received+1)
                        b=response.read(request)
                        if not b:break
                        self.remaining-=len(b)
                        if not received and b[:96].lower().strip().startswith((b'<!doctype html',b'<html')) and path.suffix not in ('.html','.htm'):
                            can_resume=False;raise ValueError('HTML in place of data')
                        received+=len(b)
                        if received>limit or total and received>total:
                            can_resume=False;raise ValueError('response exceeds tile allowance')
                        sink.write(b)
                if received==0 or (total and total!=received):raise ValueError('incomplete geographic resource')
                os.replace(part,path)
                open_cache.store(path,response.headers)
                state.unlink(missing_ok=True)
                if can_resume:tile.progress.pop('bytes-'+token[:16],None)
                return path
            finally:
                if can_resume and part.exists() and 0<part.stat().st_size<total:
                    tile.progress['bytes-'+token[:16]]=part.stat().st_size
                else:
                    part.unlink(missing_ok=True);state.unlink(missing_ok=True)
    def __call__(self,url,limit=12<<20,meta=False):
        return self.getfile(url,limit,meta).read_bytes()
    def json(self,url,params=None,limit=16777216):
        if params:url+=('?' if '?' not in url else '&')+urlencode(params)
        return json.loads(self(url,limit,True))
    def take(self,url,opt,limit=60<<20,ext=None):
        self.tile.catalog.append([self.tile.source,url[:1024],opt.get('lod'),opt.get('role')])
        path=self.getfile(url,limit,False,ext)
        self.consume(path,lambda:one(self.tile,path,opt),opt)
    def consume(self,path,fn,opt=None):
        # Cached archives use their own cursor, even when a municipality
        # returns several meshes for the same role and year.
        t=self.tile
        prev=(t.reader_id,t.member_index)
        meta=path.stat()
        t.reader_id=t.checkpoint(path.name,meta.st_size,meta.st_mtime_ns,opt or {})
        t.member_index=-1
        try:return fn()
        finally:t.reader_id,t.member_index=prev
def attempt(tile,fn):
    try:return fn()
    except Exception as exc:tile.note(exc)
def plateau(tile,net):
    from open_plateau import acquire
    acquire(tile,net,attempt)
def bag(tile,net):
    b=transform_bounds(4326,28992,*tile.bounds,densify_pts=9)
    query='https://api.3dbag.nl/collections/pand/items?'+urlencode(dict(bbox=','.join(f'{v:.3f}' for v in b),limit=100))
    cursor=tile.checkpoint('3dbag',query)
    if isinstance(tile.progress.get(cursor),str):query=tile.progress[cursor]
    seen=set()
    while query and query not in seen and len(seen)<110 and not tile.expired():
        seen.add(query);d=net.json(query)
        for obj in d.get('features',[]):
            if obj.get('type')=='CityJSONFeature':cityjson(tile,obj,{'crs':'EPSG:28992'},d.get('metadata') or d)
            elif obj.get('CityObjects'):cityjson(tile,obj,{'crs':'EPSG:28992'},d)
        href=next((x['href'] for x in d.get('links',[]) if x.get('rel')=='next' and x.get('href')),None)
        if tile.expired():break
        query=urljoin(query,href) if href else None
        if query:tile.progress[cursor]=allowed(tile,query)
    if query:tile.incomplete=True
    else:tile.progress.pop(cursor,None)
def swiss3d(tile,net):
    url='https://3d.geo.admin.ch/ch.swisstopo.swissbuildings3d.3d/v1/tileset.json'
    tileset(tile,url,net,'buildings',2,29)
def _parse_georss_bounds(entry):
    for node in entry:
        tag=node.tag.split('}')[-1].lower()
        if not node.text:continue
        nums=re.findall(r'-?\d+(?:\.\d+)?',node.text)
        if tag=='polygon' and len(nums)>=6:
            pts=[float(v) for v in nums]
            lats=pts[0::2];lons=pts[1::2]
            return [min(lons),min(lats),max(lons),max(lats)]
        if tag=='box' and len(nums)>=4:
            s,w,n,e=map(float,nums[:4])
            return [w,s,e,n]
    return None

def _atom_feed(tile,net,url,crs=None,depth=0,visited=None):
    from defusedxml.ElementTree import fromstring
    if depth>2 or tile.expired():return 0
    if visited is None:visited=set()
    if url in visited:return 0
    visited.add(url)
    raw=net(url,16<<20,True)
    root=fromstring(raw)
    found_crs=crs
    if not found_crs:
        for cat in root.iter():
            if cat.tag.split('}')[-1]=='category':
                term=cat.attrib.get('term','')+' '+cat.attrib.get('label','')
                m=re.search(r'EPSG[:/]+0?/?(\d{4,6})',term,re.I)
                if m:found_crs='EPSG:'+m[1];break
    sub_feeds=[];grid_jobs=[];extra=[]
    grid_re=re.compile(r'(?:lod[12][_-])?(?:3[23]_?)?(\d{3})[_-](\d{4})(?:[_\.-]|$)',re.I)
    grid_box=None
    if found_crs and re.fullmatch(r'EPSG:\d{4,6}',found_crs):
        try:grid_box=transform_bounds('EPSG:4326',found_crs,*tile.bounds,densify_pts=9)
        except Exception:grid_box=None
    for entry in (n for n in root if n.tag.split('}')[-1]=='entry'):
        eb=_parse_georss_bounds(entry)
        if eb and not tile.intersects(eb):continue
        ecrs=found_crs
        for cat in entry:
            if cat.tag.split('}')[-1]=='category':
                term=cat.attrib.get('term','')+' '+cat.attrib.get('label','')
                m=re.search(r'EPSG[:/]+0?/?(\d{4,6})',term,re.I)
                if m:ecrs='EPSG:'+m[1];break
        title=' '.join((n.text or '') for n in entry if n.tag.split('}')[-1]=='title')
        lod_m=re.search(r'lod[ _-]?([1-4])',title+' '+url,re.I)
        lod=int(lod_m[1]) if lod_m else 2
        for link in (n for n in entry if n.tag.split('}')[-1]=='link'):
            href=urljoin(url,link.attrib.get('href',''))
            rel=link.attrib.get('rel','').lower()
            typ=link.attrib.get('type','').lower()
            ltitle=link.attrib.get('title','')
            if not href.startswith('https://'):continue
            if rel in ('self','up','describedby'):continue
            if typ=='application/atom+xml' or re.search(r'\.atom(\?|$)|/atom/?$',href,re.I):
                if href not in visited:sub_feeds.append((href,ecrs))
                continue
            if rel not in ('section','enclosure','alternate') and 'zip' not in typ and 'gml' not in typ:continue
            name=Path(unquote(urlparse(href).path)).name
            if not re.search(r'\.(zip|gml|gml\.gz|gz|city\.?json|obj|fbx|3dtiles|tiff?|laz|las|gpkg|geojson|parquet|geoparquet)$',name,re.I):continue
            gm=grid_re.search(name)
            if gm and grid_box:
                e,n=int(gm[1])*1000,int(gm[2])*1000
                if e>grid_box[2] or n>grid_box[3] or e+1000<grid_box[0] or n+1000<grid_box[1]:continue
                dist=math.hypot(e+500-(grid_box[0]+grid_box[2])/2,n+500-(grid_box[1]+grid_box[3])/2)
                grid_jobs.append((dist,href,ecrs,lod))
            else:
                extra.append({'url':href,'title':title+' '+ltitle,'format':typ})
    taken=0
    for href,ecrs in sub_feeds:
        if tile.expired():break
        taken+=attempt(tile,lambda h=href,c=ecrs:_atom_feed(tile,net,h,c,depth+1,visited)) or 0
    if grid_jobs:
        tile.detail=2
        pending_grid=[(d,h,c,l) for d,h,c,l in sorted(grid_jobs) if not tile.progress.get(tile.checkpoint('atom',h))]
        for _,href,ecrs,lod in pending_grid[:48]:
            if tile.expired():tile.incomplete=True;break
            ck=tile.checkpoint('atom',href)
            opt=dict(role='buildings',lod=lod)
            if ecrs:opt['crs']=ecrs
            issues=len(tile.report)
            attempt(tile,lambda h=href,o=opt:net.take(h,o,96<<20))
            if not tile.expired() and len(tile.report)==issues:
                tile.progress[ck]=True;taken+=1
        if len(pending_grid)>48:tile.incomplete=True
    if extra:
        resources(tile,net,extra,found_crs)
        taken+=len(extra)
    return taken

def resources(tile,net,items,crs=None):
    seen=set()
    def finest(item):
        text=' '.join(str(item.get(key,'')) for key in ('title','name','url','href'))
        matches=re.findall(r'lod[ _-]?([1-4](?:\.\d+)?)',text,re.I)
        return -max([float(v) for v in matches] or [0])
    for row in sorted(items,key=finest):
        url=row.get('url') or row.get('href') or ''
        desc=' '.join(str(row.get(k,'')) for k in ('name','title','format'))+' '+url
        if not url.startswith('https://') or url in seen or not re.search('citygml|lod[ _-]?[1234]|3d.?tile|buildings|gebäude|geb.{0,3}ude|terrain|lidar|elevation|dtm|dem[^a-z]',desc,re.I):continue
        if tile.expired():return
        seen.add(url);level=re.search(r'lod[ _-]?([1-4])',desc,re.I)
        lod=int(level[1]) if level else 2
        tile.detail=lod
        typ='terrain' if re.search(r'dem|lidar|terrain|dtm',desc,re.I) else 'buildings'
        opt=dict(role=typ,lod=lod)
        if crs:opt.update(crs=crs)
        if re.search(r'tileset\.json',url,re.I):
            attempt(tile,lambda u=url,t=typ,l=lod:tileset(tile,u,net,t,l))
        elif re.search(r'application/atom\+xml|/atom/?$|\.atom(\?|$)',desc,re.I):
            attempt(tile,lambda u=url,c=crs:_atom_feed(tile,net,u,c))
        elif re.search(r'\.(zip|gml|gml\.gz|gz|tiff?|laz|las|gpkg|geojson|city\.?json|obj|fbx|3dtiles|parquet|geoparquet)(\?|$)',url,re.I):
            attempt(tile,lambda u=url,o=opt:net.take(u,o))
def ckan(tile,net,base,**params):
    data=net.json(base+'/api/3/action/'+('package_show' if 'id' in params else 'package_search'),params).get('result',{})
    sets=[data] if 'id' in params else data.get('results',[])
    assets=[]
    for d in sets[:16]:
        if d.get('isopen') is False:continue
        for res in d.get('resources',[]):
            assets.append({**res,'title':d.get('title','')})
    resources(tile,net,sorted(assets,key=lambda v:-int('lod2' in str(v).lower())))
def helsinki(tile,net):ckan(tile,net,'https://hri.fi/data',id='helsingin-3d-kaupunkimalli')
def berlin(tile,net):
    found=attempt(tile,lambda:_atom_feed(tile,net,'https://gdi.berlin.de/data/a_lod2/atom/',crs='EPSG:25833')) or 0
    if not found and not tile.expired():
        ckan(tile,net,'https://datenregister.berlin.de',q='3D-Gebäudemodelle LoD 2')
def munich(tile,net):
    # Bavaria (de-by) 09.meta4 already provides full LoD2 CityGML over Munich;
    # keep CKAN lookup quiet when municipal packages carry no direct 3D assets.
    try:ckan(tile,net,'https://opendata.muenchen.de',q='3D Stadtmodell')
    except FileNotFoundError:pass
def hamburg(tile,net):ckan(tile,net,'https://suche.transparenz.hamburg.de',q='3D Stadtmodell LoD2')
def german(tile,net,by):
    from defusedxml.ElementTree import fromstring
    ref=25832
    b=transform_bounds('EPSG:4326',f'EPSG:{ref}',*tile.bounds,densify_pts=9)
    if by:
        catalog='https://geodaten.bayern.de/odd/a/lod2/citygml/meta/metalink/09.meta4'
        index=fromstring(net(catalog,48<<20,True))
        links=[];seen_files=set()
        for fnode in index.iter():
            if not fnode.tag.endswith('}file'):continue
            fname=fnode.attrib.get('name','')
            if fname in seen_files:continue
            u=next((c.text for c in fnode if c.tag.endswith('}url') and c.text),None)
            if u:
                seen_files.add(fname);links.append(u)
        span=2000;file_limit=192<<20
    else:
        base='https://www.opengeodata.nrw.de/produkte/geobasis/3dg/lod2_gml/lod2_gml/'
        htmltext=net.getfile(base,32<<20,True,'.html').read_text(encoding='utf8',errors='ignore')
        links=[urljoin(base,html.unescape(q)) for q in re.findall(r'href="([^"]+)"',htmltext)]
        span=1000;file_limit=128<<20
    jobs=[]
    for u in links:
        m=re.search(r'(?:32_?)?(\d{3})[_-](\d{4})(?:[_\.-]|$)',Path(unquote(u)).name)
        if not m:continue
        e,n=int(m[1])*1000,int(m[2])*1000
        if e>b[2] or n>b[3] or e+span<b[0] or n+span<b[1]:continue
        jobs.append((math.hypot(e+span*0.5-(b[0]+b[2])/2,n+span*0.5-(b[1]+b[3])/2),u))
    tile.detail=2
    pending_jobs=[(d,u) for d,u in sorted(jobs) if not tile.progress.get(tile.checkpoint('german',u))]
    for d,u in pending_jobs[:48]:
        if tile.expired():tile.incomplete=True;break
        ck=tile.checkpoint('german',u)
        issues=len(tile.report)
        attempt(tile,lambda u=u:net.take(u,{'role':'buildings','lod':2},file_limit))
        if not tile.expired() and len(tile.report)==issues:
            tile.progress[ck]=True
    if len(pending_jobs)>48:tile.incomplete=True
def nrw(tile,net):german(tile,net,False)
def bavaria(tile,net):german(tile,net,True)
NYC_GML_ZIP='https://s-media.nyc.gov/agencies/oti/DA_WISE_GML.zip'

def _range_get(net,url,start,end,validator=None,expected_total=None):
    tile=net.tile
    allowed(tile,url)
    if tile.offline or tile.expired() or net.remaining<=0 or net.source_exhausted():
        raise TimeoutError('deferred by data budget')
    net.hits+=1
    left=min(tile.end,tile.deadline)-time.monotonic()
    headers={'User-Agent':'NightRelay local geodata reader/0.3','Accept-Encoding':'identity',
             'Range':f'bytes={start}-{end}'}
    if validator:headers['If-Range']=validator
    with net.opener.open(Request(url,headers=headers),timeout=max(.3,min(left,10.))) as r:
        if r.status!=206:raise ValueError('range not supported by server')
        cr=re.fullmatch(r'bytes (\d+)-(\d+)/(\d+)',r.headers.get('Content-Range',''))
        if not cr or int(cr[1])!=start:raise ValueError('unexpected content-range')
        total=int(cr[3])
        if expected_total is not None and total!=expected_total:raise ValueError('remote archive changed size')
        etag=r.headers.get('ETag') or ''
        stamp=etag if etag.startswith('"') and etag.endswith('"') else r.headers.get('Last-Modified')
        if validator and stamp and stamp!=validator:raise ValueError('remote archive validator changed')
        want=end-start+1
        buf=bytearray()
        while len(buf)<want:
            if tile.expired() or net.remaining<=0:raise TimeoutError('range read paused')
            chunk=r.read(min(256*1024,want-len(buf),net.remaining))
            if not chunk:break
            net.remaining-=len(chunk)
            buf.extend(chunk)
        if len(buf)!=want:raise ValueError('short range read')
        return bytes(buf),total,stamp

def _range_zip_index(net,url):
    tile=net.tile
    allowed(tile,url)
    token=hashlib.sha256(url.encode()).hexdigest()
    meta_path=net.files/tile.source/(token+'.zipindex.json')
    if meta_path.is_file() and time.time()-meta_path.stat().st_mtime<7*86400:
        try:
            cached=json.loads(meta_path.read_bytes())
            if isinstance(cached.get('total'),int) and isinstance(cached.get('entries'),dict):
                return cached
        except (OSError,ValueError):pass
    if tile.offline or tile.expired() or net.remaining<=0 or net.source_exhausted():
        raise TimeoutError('deferred by data budget')
    net.hits+=1
    left=min(tile.end,tile.deadline)-time.monotonic()
    with net.opener.open(Request(url,method='HEAD',headers={'User-Agent':'NightRelay local geodata reader/0.3'}),
                         timeout=max(.3,min(left,8.))) as r:
        total=int(r.headers.get('Content-Length') or 0)
        if total<22 or 'bytes' not in (r.headers.get('Accept-Ranges') or '').lower():
            raise ValueError('remote zip lacks range metadata')
        etag=r.headers.get('ETag') or ''
        stamp=etag if etag.startswith('"') and etag.endswith('"') else r.headers.get('Last-Modified')
    tail_len=min(65536,total)
    tail,total,stamp=_range_get(net,url,total-tail_len,total-1,stamp,total)
    eocd=tail.rfind(b'PK\x05\x06')
    if eocd<0 or eocd+22>len(tail):raise ValueError('missing zip EOCD')
    cd_size,cd_off=struct.unpack_from('<II',tail,eocd+12)
    if cd_off==0xffffffff or cd_size==0xffffffff or cd_size>8<<20 or cd_off+cd_size>total:
        raise ValueError('unsupported zip64 or oversized central directory')
    cd,total,stamp=_range_get(net,url,cd_off,cd_off+cd_size-1,stamp,total)
    pos=0;entries={}
    while pos+46<=len(cd) and cd[pos:pos+4]==b'PK\x01\x02':
        method,crc,csize,usize,fnlen,exlen,cmlen,lhoff=struct.unpack_from('<H4xIIIHHH8xI',cd,pos+10)
        end=pos+46+fnlen+exlen+cmlen
        if end>len(cd):break
        name=cd[pos+46:pos+46+fnlen].decode('utf-8','replace')
        entries[name]=dict(method=method,crc=crc,csize=csize,usize=usize,lhoff=lhoff)
        pos=end
    info=dict(url=url,total=total,validator=stamp,entries=entries)
    meta_path.parent.mkdir(parents=True,exist_ok=True)
    write(meta_path,dumps(info))
    return info

def _range_zip_member(net,url,name,entry,total,validator,limit=128<<20,as_gzip=False):
    tile=net.tile
    allowed(tile,url)
    method=entry['method'];csize=entry['csize'];usize=entry['usize'];crc=entry['crc'];lhoff=entry['lhoff']
    if method not in (0,8) or csize<=0 or csize>limit:
        raise OversizedArchiveError('zip member exceeds bounded range intake')
    suffix=Path(name).suffix.lower() or '.bin'
    ext=suffix+'.gz' if (as_gzip and method==8) else suffix
    token=hashlib.sha256((url+'#'+name).encode()).hexdigest()
    path=net.files/tile.source/(token+ext)
    usable,fresh=open_cache.known(path,limit+4096,False)
    busy=tile.offline or tile.expired() or net.remaining<=0 or net.source_exhausted()
    if usable and (fresh or busy):return path
    if busy:raise TimeoutError('deferred by data budget')
    path.parent.mkdir(parents=True,exist_ok=True)
    with open_cache.exclusive(path):
        usable,fresh=open_cache.known(path,limit+4096,False)
        if usable:return path
        lh,_,_=_range_get(net,url,lhoff,lhoff+29,validator,total)
        if lh[:4]!=b'PK\x03\x04':raise ValueError('invalid local zip header')
        lfn,lex=struct.unpack_from('<HH',lh,26)
        data_start=lhoff+30+lfn+lex
        part=path.with_name(path.name+'.pending')
        state=path.with_name(path.name+'.resume')
        prefix=0
        if part.is_file() and state.is_file() and state.stat().st_size<2048:
            try:
                rec=json.loads(state.read_bytes())
                plen=part.stat().st_size
                hdr_len=10 if (as_gzip and method==8) else 0
                raw_done=plen-hdr_len
                if (rec.get('url')==token and rec.get('validator')==validator and
                    rec.get('csize')==csize and 0<raw_done<csize):
                    prefix=raw_done
            except (OSError,ValueError):prefix=0
        if validator and csize-prefix>net.remaining and net.remaining<=0:
            raise TimeoutError('remaining allowance too small')
        received=prefix
        try:
            with part.open('ab' if prefix else 'wb') as sink:
                if not prefix:
                    state.unlink(missing_ok=True)
                    if as_gzip and method==8:
                        sink.write(b'\x1f\x8b\x08\x00\x00\x00\x00\x00\x00\x03')
                if validator:write(state,dumps(dict(url=token,validator=validator,csize=csize)))
                while received<csize:
                    if tile.expired() or net.remaining<=0 or net.source_exhausted():
                        raise TimeoutError('range member paused at byte '+str(received))
                    step=min(512*1024,csize-received,net.remaining)
                    chunk,_,_=_range_get(net,url,data_start+received,data_start+received+step-1,validator,total)
                    sink.write(chunk)
                    received+=len(chunk)
                if as_gzip and method==8:
                    sink.write(struct.pack('<II',crc&0xffffffff,usize&0xffffffff))
            if received!=csize:raise ValueError('incomplete zip member')
            if method==8 and not as_gzip:
                import zlib
                raw_data=zlib.decompress(part.read_bytes(),-zlib.MAX_WBITS)
                if (usize and len(raw_data)!=usize) or (crc and (zlib.crc32(raw_data)&0xffffffff)!=(crc&0xffffffff)):
                    raise ValueError('zip member checksum mismatch')
                part.write_bytes(raw_data)
            os.replace(part,path)
            hdrs={}
            if validator:
                if validator.startswith('"') and validator.endswith('"'):hdrs['ETag']=validator
                else:hdrs['Last-Modified']=validator
            open_cache.store(path,hdrs)
            state.unlink(missing_ok=True)
            tile.progress.pop('bytes-'+token[:16],None)
            return path
        finally:
            if validator and part.exists() and 0<received<csize:
                tile.progress['bytes-'+token[:16]]=received
            else:
                part.unlink(missing_ok=True);state.unlink(missing_ok=True)

def _parse_delivery_areas(shp_bytes,dbf_bytes):
    if len(shp_bytes)<100 or len(dbf_bytes)<32:return []
    nrec,hlen,rlen=struct.unpack_from('<IHH',dbf_bytes,4)
    fields=[];p=32
    while p<len(dbf_bytes) and dbf_bytes[p]!=0x0D:
        fname=dbf_bytes[p:p+11].split(b'\x00')[0].decode('ascii','ignore')
        flen=dbf_bytes[p+16]
        fields.append((fname,flen));p+=32
    attrs=[]
    for i in range(nrec):
        off=hlen+i*rlen+1
        if off+rlen-1>len(dbf_bytes):break
        rec=dbf_bytes[off:off+rlen-1];o=0;row={}
        for fn,fl in fields:
            row[fn]=rec[o:o+fl].decode('ascii','ignore').strip();o+=fl
        attrs.append(row)
    pos=100;out=[];idx=0
    while pos+8<=len(shp_bytes) and idx<len(attrs):
        _,clen_words=struct.unpack_from('>II',shp_bytes,pos)
        pos+=8;clen=clen_words*2
        if pos+clen>len(shp_bytes):break
        if clen>=36:
            stype=struct.unpack_from('<I',shp_bytes,pos)[0]
            if stype in (5,15,25):
                xmin,ymin,xmax,ymax=struct.unpack_from('<4d',shp_bytes,pos+4)
                da=attrs[idx].get('DELIVERY_A','')
                if da.isdigit():out.append((int(da),(xmin,ymin,xmax,ymax)))
        pos+=clen;idx+=1
    return out

def nyc(tile,net):
    # OTI DA_WISE_GML.zip hosts CityGML 2.0 in EPSG:2263 (US survey feet) split
    # into 20 delivery areas with DeliveryArea.{shp,dbf} inside (~20 KB index).
    # Use HTTP Range requests so only matching compressed DA*.gml members download.
    idx=_range_zip_index(net,NYC_GML_ZIP)
    entries=idx['entries'];total=idx['total'];validator=idx.get('validator')
    if 'DeliveryArea.shp' not in entries or 'DeliveryArea.dbf' not in entries:
        raise ValueError('NYC DeliveryArea index missing from archive')
    shp_p=_range_zip_member(net,NYC_GML_ZIP,'DeliveryArea.shp',entries['DeliveryArea.shp'],total,validator,1<<20,False)
    dbf_p=_range_zip_member(net,NYC_GML_ZIP,'DeliveryArea.dbf',entries['DeliveryArea.dbf'],total,validator,1<<20,False)
    areas=_parse_delivery_areas(shp_p.read_bytes(),dbf_p.read_bytes())
    b=transform_bounds('EPSG:4326','EPSG:2263',*tile.bounds,densify_pts=9)
    cx=(b[0]+b[2])*0.5;cy=(b[1]+b[3])*0.5
    hits=[]
    for da,ab in areas:
        if ab[0]>b[2] or ab[2]<b[0] or ab[1]>b[3] or ab[3]<b[1]:continue
        member=f'DA_WISE_GMLs/DA{da}_3D_Buildings_Merged.gml'
        if member in entries:
            dist=math.hypot((ab[0]+ab[2])*0.5-cx,(ab[1]+ab[3])*0.5-cy)
            hits.append((dist,entries[member]['csize'],member))
    tile.detail=2
    for _,_,member in sorted(hits):
        if tile.expired():break
        tile.catalog.append([tile.source,NYC_GML_ZIP+'#'+member,2,'buildings'])
        try:
            gz=_range_zip_member(net,NYC_GML_ZIP,member,entries[member],total,validator,128<<20,True)
            net.consume(gz,lambda g=gz:one(tile,g,dict(role='buildings',lod=2,crs='EPSG:2263',scaleZ=.3048006096)))
        except TimeoutError as exc:
            tile.incomplete=True;tile.note(exc)
        except Exception as exc:tile.note(exc)
def wfs(tile,net,typename):
    bbox=','.join(str(v) for v in tile.bounds)+',urn:ogc:def:crs:OGC:1.3:CRS84'
    cursor=tile.checkpoint('wfs',typename)
    start=tile.progress.get(cursor,0)
    if not isinstance(start,int) or start<0:start=0
    done=False
    for i in range(start,15000,1500):
        if tile.expired() or net.source_exhausted():
            tile.progress[cursor]=i;tile.incomplete=True;return
        r=net.json('https://data.geopf.fr/wfs/ows',dict(SERVICE='WFS',VERSION='2.0.0',REQUEST='GetFeature',
              TYPENAMES=typename,BBOX=bbox,SRSNAME='urn:ogc:def:crs:OGC:1.3:CRS84',outputFormat='application/json',count=1500,startIndex=i))
        feats=r.get('features',[])
        yield from feats
        if len(feats)<1500:
            done=True;break
        tile.progress[cursor]=i+len(feats)
    if done:tile.progress.pop(cursor,None)
    else:tile.incomplete=True
def ign(tile,net):
    for typ,role in [('batiment','buildings'),('troncon_de_route','roads'),('troncon_de_voie_ferree','rail'),('construction_lineaire','structures'),('zone_de_vegetation','vegetation'),('surface_hydrographique','water')]:
        if tile.expired():return
        try:
            for k,item in enumerate(wfs(tile,net,'BDTOPO_V3:'+typ)):
                if role=='structures':
                    nat=str((item.get('properties') or {}).get('nature') or '').strip()
                    if nat=='Pont':frole='bridges'
                    elif nat=='Tunnel':frole='tunnels'
                    else:continue
                else:frole=role
                feature(tile,item,k,{'role':frole})
        except TimeoutError as exc:
            tile.incomplete=True;tile.note(exc)
        except Exception as exc:tile.note(exc)
def ign_lidar(tile,net):
    for q in wfs(tile,net,'IGNF_LIDAR-HD_TA:nuage-dalle'):
        if tile.expired():return
        for val in q.get('properties',{}).values():
            if isinstance(val,str) and val.startswith('https://') and val.lower().endswith('.laz'):
                attempt(tile,lambda:net.take(val,dict(crs='EPSG:2154',datum='IGN69',resolution=1.),100<<20))
def swiss_dem(tile,net):
    url='https://data.geo.admin.ch/api/stac/v1/collections/ch.swisstopo.swissalti3d/items'
    d=net.json(url,{'bbox':','.join(str(v) for v in tile.bounds),'limit':100})
    candidates=[]
    for q in d.get('features',[]):
        if not tile.intersects(q.get('bbox')):continue
        for name,a in q.get('assets',{}).items():
            if not a.get('href','').lower().endswith(('.tif','.tiff')):continue
            r=float(a.get('gsd') or (.5 if ('_0.5_' in name or '_0.5-' in name) else 2.))
            candidates.append((r,a['href']))
    for r,url in sorted(candidates):
        if tile.expired():return
        attempt(tile,lambda:net.take(url,dict(resolution=r,datum='LN02')))
def usgs(tile,net):
    for title in ('Digital Elevation Model (DEM) 1 meter','Lidar Point Cloud (LPC)','National Elevation Dataset (NED) 1/3 arc-second'):
        if tile.expired():return
        try:
            d=net.json('https://tnmaccess.nationalmap.gov/api/v1/products',dict(datasets=title,bbox=','.join(map(str,tile.bounds)),outputFormat='JSON',max=32))
            for item in d.get('items',[]):
                url=item.get('downloadURL','')
                if not url.lower().endswith(('.tif','.tiff','.laz','.las','.zip')):continue
                attempt(tile,lambda:net.take(url,dict(datum='NAVD88',resolution=10 if '1/3' in title else 1.),100<<20))
                if tile.expired():return
            if any(k[0]=='usgs-3dep' and k[2]<=1 and (a==a).mean()>.995 for k,a in tile.relief):return
        except TimeoutError as exc:
            tile.incomplete=True;tile.note(exc)
        except Exception as exc:tile.note(exc)

def zoomstack(tile,net):
    data=net.json('https://api.os.uk/downloads/v1/products/OpenZoomstack/downloads')
    rows=data if isinstance(data,list) else data.get('downloads',[])
    candidates=[row for row in rows if re.search(r'gpkg|geopackage|mbtiles',str(row),re.I)]
    limit=85<<20
    viable=[]
    for row in candidates:
        url=row.get('url') or row.get('href')
        size=int(row.get('size') or 0)
        if url and (not size or size<=limit):
            viable.append((row,url))
    if candidates and not viable:
        # OS Open Zoomstack distributes GB-scale national archives only (2.8-4.3 GB);
        # avoid wasteful retries so Overture, OSM, and EA LiDAR 1m serve UK tiles.
        raise OversizedArchiveError('OS Open Zoomstack national archive exceeds tile cap; delegated to Overture, OSM, and EA LiDAR')
    for row,url in viable:
        attempt(tile,lambda u=url,r=row:net.take(u,{},limit,'.zip' if 'zip' in str(r).lower() else '.gpkg'))
def ea(tile,net):
    from defusedxml.ElementTree import fromstring
    endpoint='https://environment.data.gov.uk/spatialdata/lidar-composite-digital-terrain-model-dtm-1m-2022/wcs?'
    xml=fromstring(net(endpoint+'SERVICE=WCS&REQUEST=GetCapabilities&VERSION=1.0.0',4<<20,True))
    names=[node.text for node in xml.iter() if node.tag.endswith('}CoverageOfferingBrief') for node in node if node.tag.endswith('}name')]
    bounds=transform_bounds('EPSG:4326','EPSG:27700',*tile.bounds,densify_pts=7)
    for name in names[:2]:
        url=endpoint+urlencode(dict(SERVICE='WCS',VERSION='1.0.0',REQUEST='GetCoverage',COVERAGE=name,
            BBOX=','.join(f'{v:.2f}' for v in bounds),CRS='EPSG:27700',RESPONSE_CRS='EPSG:27700',RESX=1,RESY=1,FORMAT='GeoTIFF'))
        attempt(tile,lambda:net.take(url,dict(datum='ODN',resolution=1),48<<20,'.tif'))
def elvis(tile,net):
    w,s,e,n=tile.bounds
    ckan(tile,net,'https://data.gov.au/data',q='digital elevation model lidar 1 metre',
        ext_bbox=f'{w},{s},{e},{n}',rows=18)
def geofabrik(tile,net):
    # Existing OSM vectors supply first paint. The small, containing public
    # extract adds attributes missing from a display-oriented vector tile.
    from shapely import Point
    from shapely.geometry import shape,box
    index=net.json('https://download.geofabrik.de/index-v1.json',limit=28<<20)
    area=box(*tile.bounds);focus=Point(*tile.to_geo(*tile.focus));regions=[]
    for f in index.get('features',[]):
        if tile.expired():return
        p=f.get('properties',{});link=(p.get('urls') or {}).get('pbf','')
        if not link.endswith('.osm.pbf') or not link.startswith('https://download.geofabrik.de/'):continue
        geom=f.get('geometry')
        if not geom or f.get('bbox') and not tile.intersects(f['bbox']):continue
        boundary=shape(geom)
        if not boundary.intersects(area):continue
        regions.append((not boundary.covers(focus),boundary.area,link,boundary))
    remaining=area
    for _,_,link,boundary in sorted(regions,key=lambda row:row[:3])[:6]:
        if remaining.is_empty or tile.expired():break
        if not boundary.intersects(remaining):continue
        # Resume the smallest regional extract over multiple visits, sharing it across tiles.
        tile.catalog.append([tile.source,link,1,'OSM PBF'])
        try:
            path=net.getfile(link,2048<<20,False,'.pbf')
            net.consume(path,lambda:one(tile,path,{}))
        except Exception as exc:
            tile.note(exc)
        remaining=remaining.difference(boundary)
def microsoft(tile,net):
    index='https://raw.githubusercontent.com/microsoft/GlobalMLBuildingFootprints/main/README.md'
    doc=attempt(tile,lambda:net(index,3<<20,True).decode('utf8')) or ''
    links=re.findall(r'https://bfppub\.blob\.core\.windows\.net/(?:%24|\$)web/\d{4}-\d\d-\d\d/dataset-links\.csv',doc)
    links=sorted(set(links),key=lambda x:x.split('/')[-2],reverse=True)
    links+=['https://bfppub.blob.core.windows.net/%24web/2026-07-24/dataset-links.csv','https://minedbuildings.blob.core.windows.net/global-buildings/dataset-links.csv']
    qkey=''.join(str(((tile.x>>i)&1)+2*((tile.y>>i)&1)) for i in reversed(range(14)))
    for url in dict.fromkeys(links):
        path=attempt(tile,lambda:net.getfile(url,20<<20,True))
        if not path:continue
        with path.open(encoding='utf-8-sig',newline='') as fp:
            for row in csv.DictReader(fp):
                if tile.expired():return
                key=row.get('QuadKey','').strip()
                if len(key)<4 or not qkey.startswith(key):continue
                part=row.get('Url') or row.get('URL')
                if not part:continue
                def gather():
                    allowed(tile,part)
                    tile.catalog.append([tile.source,part[:1024],1,'buildings'])
                    f=net.getfile(part,512<<20)
                    with gzip.open(f,'rb') as data:net.consume(f,lambda:sequence(tile,data,{'role':'buildings'},'.geojsonl'))
                attempt(tile,gather)
        break
def open_buildings(tile,net):
    from s2sphere import CellId,LatLng
    def token(lon,lat):return CellId.from_lat_lng(LatLng.from_degrees(lat,lon)).parent(4).to_token()
    tokens=[token(tile.lon,tile.lat)]+[token(x,y) for x in (tile.west,tile.east) for y in (tile.south,tile.north)]
    for label in dict.fromkeys(tokens):
        url=f'https://storage.googleapis.com/open-buildings-data/v3/polygons_s2_level_4_gzip/{label}_buildings.csv.gz'
        def get():
            tile.catalog.append([tile.source,url,1,'buildings'])
            f=net.getfile(url,1536<<20)
            with gzip.open(f,'rb') as file:net.consume(f,lambda:csv_buildings(tile,file,{}))
        attempt(tile,get)
def sheets(tile):
    cells=[(x,y) for x in range(math.floor(tile.west),math.ceil(tile.east)) for y in range(math.floor(tile.south),math.ceil(tile.north))]
    for x,y in sorted(cells,key=lambda q:math.dist(q,(tile.lon-.5,tile.lat-.5))):
        yield ('N' if y>=0 else 'S')+f'{abs(y):02d}',('E' if x>=0 else 'W')+f'{abs(x):03d}'
def copernicus(tile,net):
    for lat,lon in sheets(tile):
        part=f'Copernicus_DSM_COG_10_{lat}_00_{lon}_00_DEM'
        url=f'https://copernicus-dem-30m.s3.amazonaws.com/{part}/{part}.tif'
        attempt(tile,lambda:net.take(url,dict(datum='EGM2008',resolution=30),82<<20))
def srtm(tile,net):
    for lat,lon in sheets(tile):
        url=f'https://step.esa.int/auxdata/dem/SRTMGL1/{lat}{lon}.SRTMGL1.hgt.zip'
        attempt(tile,lambda:net.take(url,dict(datum='EGM96',resolution=30),36<<20))
def natural_earth(tile,net):
    from open_worldmap import mask
    files=(('land','land'),('lakes','water'),('rivers_lake_centerlines','water'),('coastline','coast'),
        ('admin_0_boundary_lines_land','boundaries'),('urban_areas','land'),('populated_places_simple','places'))
    for key,role in files:
        if tile.expired():break
        src='https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/ne_50m_'+key+'.geojson'
        def gather():
            path=net.getfile(src,15<<20,False)
            if key=='land' and (tile.folder/'overview'/'land.mask').is_file() and (tile.folder/'overview'/'land.mask').stat().st_mtime_ns>=path.stat().st_mtime_ns:return
            d=json.loads(path.read_bytes())
            attempt(tile,lambda:mask(tile,key,d,path))
            if key=='land':return
            for i,row in enumerate(d.get('features',[])):
                if i%200==0 and tile.expired():return
                if row.get('bbox') and not tile.intersects(row['bbox']):continue
                props=row.get('properties',{})
                if key=='urban_areas':props['landuse']='residential'
                if key=='rivers_lake_centerlines':props['waterway']='river'
                feature(tile,row,'ne-'+key+str(i),dict(role=role))
        attempt(tile,gather)
    # Keep Natural Earth for geographic masks. The interactive atlas uses imagery at every scale.

def linz(tile,net):
    origin='https://nz-elevation.s3-ap-southeast-2.amazonaws.com/catalog.json'
    root=net.json(origin)
    # LINZ publishes hundreds of regional STAC collections. Prefer the
    # nationwide 1 m mosaic, then the corresponding regional survey.
    regions={'northland':(-36.5,-34.),'auckland':(-37.4,-35.9),'waikato':(-39.4,-36.3),
        'bay-of-plenty':(-39.,-37.),'taranaki':(-40.,-38.5),'wellington':(-41.7,-40.6),
        'nelson':(-42,-40.5),'tasman':(-42.6,-40.4),'gisborne':(-39.,-37.4),
        'hawkes-bay':(-40.7,-37.8),'manawatu-whanganui':(-40.9,-38.3),
        'marlborough':(-42.7,-40.5),'canterbury':(-45.,-41.5),'otago':(-46.7,-43.4),
        'southland':(-48.,-44.),'west-coast':(-44.5,-40.9)}
    refs=[]
    for q in root.get('links',[]):
        name=q.get('href','')
        if q.get('rel')!='child' or 'dem_' not in name or 'hillshade' in name or not tile.intersects(q.get('bbox')):continue
        r=name.strip('./').split('/')[0]
        if r in regions and not regions[r][0]<=tile.lat<=regions[r][1]:continue
        m=re.search(r'dem_(\d+(?:\.\d+)?)m',name)
        refs.append((float(m[1]) if m else 1.,0 if r in ('national','new-zealand','nz') else 1,urljoin(origin,name)))
    rect=transform_bounds(4326,2193,*tile.bounds,densify_pts=9)
    focus=((rect[0]+rect[2])/2,(rect[1]+rect[3])/2)
    code=re.compile(r'([A-Z]{2})([0-9]{2})_(\d+)_(\d{4,6})\.json$',re.I)
    def index(u):
        match=code.search(u)
        if not match:return
        alphabet='ABCDEFGHJKLMNPQRSTUVWXYZ'
        row=sum(alphabet.index(a)*24**i for i,a in enumerate(reversed(match[1].upper())))
        col=int(match[2]);sub=match[4];k=len(sub)//2
        pitch=int(match[3])/50000
        return np.array([(col+pitch*(int(sub[k:])-1))*24000,-(row+pitch*(int(sub[:k])-1))*36000])
    import numpy as np
    visited=set()
    for res,prio,url in sorted(refs):
        if tile.expired():return
        group=attempt(tile,lambda:net.json(url,limit=42<<20))
        if not group:continue
        boxes=group.get('extent',{}).get('spatial',{}).get('bbox',[])
        if boxes and not any(tile.intersects(b) for b in boxes):continue
        links=[urljoin(url,r.get('href','')) for r in group.get('links',[]) if r.get('rel')=='item' and tile.intersects(r.get('bbox'))]
        if not links:continue
        anchor=attempt(tile,lambda:index(links[0]))
        if anchor is not None:
            item=attempt(tile,lambda:net.json(links[0]))
            if item and 'bbox' in item:
                bounds=item.get('properties',{}).get('proj:bbox') or transform_bounds(4326,2193,*item['bbox'])
                off=np.array([(bounds[0]+bounds[2])*.5,(bounds[1]+bounds[3])*.5])-anchor
                def score(link):
                    try:return math.dist(index(link)+off,focus)
                    except Exception:return 1e10
                links.sort(key=score)
        for u in links[:12]:
            if tile.expired():return
            if u in visited:continue
            visited.add(u)
            item=attempt(tile,lambda:net.json(u))
            if not item or not tile.intersects(item.get('bbox')):continue
            for k,asset in item.get('assets',{}).items():
                path=urljoin(u,asset.get('href',''))
                if not path.lower().endswith(('.tif','.tiff')) or 'thumbnail' in asset.get('roles',[]):continue
                attempt(tile,lambda:net.take(path,dict(datum='NZVD2016',resolution=asset.get('gsd',res)),92<<20))
        if any(k[0]==tile.source and (a==a).mean()>.999 for k,a in tile.relief):return

DRIVERS={fn.__name__:fn for fn in (plateau,bag,swiss3d,helsinki,berlin,munich,hamburg,nrw,bavaria,nyc,ign,
    ign_lidar,swiss_dem,usgs,ea,elvis,linz,microsoft,open_buildings,copernicus,srtm,natural_earth)}
DRIVERS['os']=zoomstack
DRIVERS['geofabrik']=geofabrik
from open_municipal import city_export,nyc_records
DRIVERS.update(city_export=city_export,nyc_records=nyc_records)
from open_extended import aw3d30,brandenburg,singapore
DRIVERS.update(aw3d30=aw3d30,brandenburg=brandenburg,singapore=singapore)
