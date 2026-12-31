"""Local non-executable data adapters for the open atlas. No shell converters."""
from __future__ import annotations
import csv,gc,io,gzip,json,math,os,re,shutil,struct,time,uuid,zipfile,hashlib
from pathlib import Path
from urllib.parse import unquote,urlparse
from urllib.request import url2pathname
import numpy as np
from shapely import from_wkb,from_wkt,Polygon,LineString,Point
from shapely.geometry import shape
from open_models import gml,cityjson,glb,tileset,tag,surfaces,apply
from open_tile import SOURCES,clean,numeric,transformer,write
from open_relief import dem,pointcloud
from rasterio.warp import transform_bounds

def layer_role(text):
    text=text.lower()
    for keys,kind in [(('bldg','building','gebäud','gebaeud','batiment','pand','bauten','haus','bâtiment'),'buildings'),
            (('bridge','brid','brücke','pont'),'bridges'),(('tunnel','tun_'),'tunnels'),
            (('railway','rail','rwy','ferree','track','bahn'),'rail'),
            (('roads','road','route','tran','strasse','straße','street'),'roads'),
            (('trees','tree','bos','forest','vegetation','wood','veg_'),'vegetation'),
            (('frn','furniture','equipment'),'furniture'),(('rivers','lakes','surface_hydro','water','hydro'),'water'),
            (('coast','shoreline'),'coast'),(('boundary','boundaries','admin_'),'boundaries'),
            (('urban','grass','parks','landuse','landcover'),'land'),(('relief','terrain','dem_','tin_'),'terrain'),
            (('poi','place','towns','settlement'),'places')]:
        if any(x in text for x in keys):return kind

def iter_vectors(tile,path,opt):
    import pyogrio
    from pyogrio.raw import read
    layer_key=tile.cursor('vector-layer')
    cache=tile.cursor('vector-record')
    for index,(name,geom) in enumerate(pyogrio.list_layers(path)):
        if index<tile.resume(layer_key):continue
        if tile.expired():return
        if not geom or opt.get('layer') and opt['layer']!=name:continue
        info=pyogrio.read_info(path,layer=name)
        crs=opt.get('crs') or info.get('crs')
        if not crs:continue
        b=transform_bounds('EPSG:4326',crs,*tile.bounds,densify_pts=12)
        role=opt.get('role') or layer_role(name)
        start=tile.resume(cache)
        while not tile.expired():
            meta,ids,geometry,fields=read(path,layer=name,bbox=b,skip_features=start,max_features=1250,return_fids=True)
            if geometry is None or not len(geometry):break
            for j,raw in enumerate(geometry):
                if j%24==0 and tile.expired():
                    tile.advance(cache,start+j);return
                if not raw:continue
                try:
                    p={str(key):(f[j].item() if isinstance(f[j],np.generic) else f[j]) for key,f in zip(meta['fields'],fields)}
                    uid=f'{name}.{ids[j]}'
                    g=from_wkb(raw)
                    if g.has_z and role in ('buildings','bridges','furniture','roads','rail','tunnels','terrain') and g.geom_type in ('MultiPolygon','Polygon'):
                        polygons=g.geoms if hasattr(g,'geoms') else [g]
                        surfaces(tile,([tile.project(list(r.coords),crs,opt) for r in (q.exterior,*q.interiors)] for q in polygons),uid,p,role,tile.detail or 2)
                    else:tile.vector(g,p,uid,role,crs)
                except (ValueError,KeyError,TypeError):continue
            start+=len(geometry);tile.advance(cache,start)
            if len(geometry)<1250:break
            if start>=50000 and not tile.local_input:break
        if tile.expired():return
        tile.advance(cache,0);tile.advance(layer_key,index+1)
    tile.advance(layer_key,0)
def feature(tile,obj,uid,opt):
    if obj.get('type') in ('CityJSON','CityJSONFeature'):
        cityjson(tile,obj,opt);return
    g=obj.get('geometry')
    if not isinstance(g,dict):return
    p=obj.get('properties') or {}
    try:tile.vector(shape(g),p,obj.get('id',p.get('id',uid)),opt.get('role'),opt.get('crs','EPSG:4326'))
    except (TypeError,ValueError,KeyError):return
def sequence(tile,file,opt,ext):
    # Use an uncompressed byte offset for JSONL, including ZipExtFile and
    # GzipFile. Keep the CityJSONSeq transform when skipping earlier rows.
    key=tile.cursor('json-byte')
    head=None;offset=tile.resume(key)
    if offset:
        first=file.readline(30000001)
        if len(first)<=30000000:
            try:
                doc=json.loads(first)
                if doc.get('type')=='CityJSON':head=doc
            except (ValueError,AttributeError):pass
        file.seek(offset)
    pos=offset
    while not tile.expired():
        data=file.readline(30000001)
        if not data:tile.advance(key,0);return
        start=pos;pos+=len(data)
        if len(data)>30000000:
            while data and not data.endswith(b'\n'):
                data=file.readline(1048576);pos+=len(data)
            tile.advance(key,pos);continue
        if data.strip():
            try:
                item=json.loads(data)
                if item.get('type')=='CityJSON':
                    head=item
                    if item.get('CityObjects'):cityjson(tile,item,opt)
                elif item.get('type')=='CityJSONFeature':cityjson(tile,item,opt,head)
                else:feature(tile,item,start,opt)
            except (ValueError,KeyError,TypeError,AttributeError):pass
        if tile.expired() and tile.resume(tile.cursor('city-node')):return
        tile.advance(key,pos)
def csv_buildings(tile,file,opt):
    key=tile.cursor('footprints-csv')
    text=io.TextIOWrapper(file,encoding='utf-8-sig',newline='')
    try:
        rows=csv.DictReader(iter(text.readline,''))
        if not rows.fieldnames:return
        where=tile.resume(key)
        if where:text.seek(where)
        for i,f in enumerate(rows):
            x=numeric(f.get('longitude'));y=numeric(f.get('latitude'))
            if x is not None and y is not None and tile.west<=x<tile.east and tile.south<y<=tile.north:
                if numeric(f.get('confidence'),1.)>=float(opt.get('confidence',.68)) and f.get('geometry'):
                    geom=from_wkt(f['geometry'],on_invalid='ignore')
                    if geom is not None:tile.vector(geom,f,f.get('full_plus_code') or f'{x:.7f}.{y:.7f}','buildings')
            if i%512==0 and tile.expired():
                if key:tile.advance(key,text.tell())
                return
        tile.advance(key,0)
    finally:text.detach()
OSM_PBF_KEYS=('shop','place','amenity','natural','tourism','highway','traffic_sign','crossing','railway','barrier','waterway','boundary','building','landuse','landcover','leisure')
OSM_FLEX_MEM_LIMIT=640<<20

def sweep_stale_osmium_dirs(folder,max_age_s=3600):
    root=Path(folder)
    now=time.time()
    candidates=list(root.glob('tmp*'))
    osmium_tmp=root/'tmp-osmium'
    if osmium_tmp.is_dir():
        candidates.extend(osmium_tmp.iterdir())
    for item in candidates:
        if not item.is_dir() or item.name=='tmp-osmium':continue
        try:
            if now-item.stat().st_mtime<max_age_s:continue
            shutil.rmtree(item,ignore_errors=True)
        except OSError:
            pass

def pbf(tile,path,opt):
    # Filter untagged entities in C++ and avoid disk location indexes for
    # regional extracts <= 640 MiB (libosmium leaks sparse_file_array handles
    # on Windows, causing PermissionError [WinError 32] on temp cleanup).
    import osmium
    sweep_stale_osmium_dirs(tile.folder)
    path=Path(path)
    use_mem=path.stat().st_size<=OSM_FLEX_MEM_LIMIT
    tmp_dir=None
    if use_mem:
        storage='flex_mem'
    else:
        tmp_dir=tile.folder/'tmp-osmium'/uuid.uuid4().hex
        tmp_dir.mkdir(parents=True,exist_ok=True)
        storage='sparse_file_array,'+str(tmp_dir/'nodes.idx')
    key=tile.cursor('pbf-item')
    start=tile.resume(key)
    proc=it=item=factory=None
    index=0
    completed=False
    try:
        proc=(osmium.FileProcessor(str(path))
              .with_locations(storage)
              .with_areas()
              .with_filter(osmium.filter.KeyFilter(*OSM_PBF_KEYS)))
        factory=osmium.geom.WKBFactory()
        it=iter(proc)
        for item in it:
            if tile.expired():
                tile.incomplete=True
                if key:tile.advance(key,index)
                return
            if index<start:
                index+=1
                continue
            if not item.tags:
                index+=1
                continue
            p=dict(item.tags)
            try:
                if item.is_node():
                    a=item.location
                    if not tile.west<=a.lon<tile.east or not tile.south<=a.lat<tile.north:
                        index+=1
                        continue
                    if not any(k in p for k in ('shop','place','amenity','natural','tourism','highway','traffic_sign','crossing','railway','barrier')):
                        index+=1
                        continue
                    g=Point(a.lon,a.lat)
                elif item.is_way():
                    if not any(k in p for k in ('highway','railway','waterway','boundary')):
                        index+=1
                        continue
                    g=from_wkb(factory.create_linestring(item))
                elif item.is_area():
                    if not any(k in p for k in ('building','landuse','landcover','natural','waterway','leisure')):
                        index+=1
                        continue
                    g=from_wkb(factory.create_multipolygon(item))
                else:
                    index+=1
                    continue
                tile.vector(g,p,str(item.id))
            except (ValueError,RuntimeError,KeyError):
                pass
            index+=1
        completed=True
        if key:tile.advance(key,0)
    finally:
        if it is not None and hasattr(it,'close'):
            try:it.close()
            except Exception:pass
        item=it=proc=factory=None
        gc.collect()
        if tmp_dir is not None:
            for _ in range(3):
                try:
                    shutil.rmtree(tmp_dir)
                    break
                except OSError:
                    time.sleep(.05)
def model_file(tile,path,opt):
    ext=path.suffix.lower()
    crs=opt.get('crs')
    if not crs:raise ValueError('georeference required for authored model')
    kind=opt.get('role','buildings')
    if ext=='.fbx':
        import ufbx
        scene=ufbx.load_file(str(path),load_external_files=False)
        nodes=list(scene.nodes);meshes=list(scene.meshes)
        for index,m in enumerate(meshes):
            vi=np.asarray(m.vertex_indices);v=np.asarray(m.vertices,dtype='f8')
            for n in list(m.instances):
                w=np.asarray(n.geometry_to_world).T
                verts=tile.project(v@w[:,:3].T+w[:,3],crs,opt)
                surfaces(tile,([verts[vi[a:a+b]]] for a,b in np.asarray(m.faces) if b>=3),str(n.name or index),{},kind,tile.detail)
        return
    if ext=='.dxf':
        import ezdxf
        doc=ezdxf.readfile(path)
        for i,entity in enumerate(doc.modelspace().query('MESH POLYLINE 3DFACE')):
            if tile.expired():break
            from ezdxf.render import MeshBuilder
            if entity.dxftype()=='MESH':mesh=MeshBuilder.from_mesh(entity)
            elif entity.dxftype()=='POLYLINE' and entity.is_poly_face_mesh:mesh=MeshBuilder.from_polyface(entity)
            elif entity.dxftype()=='3DFACE':
                v=tile.project([tuple(p) for p in entity.wcs_vertices()],crs,opt)
                surfaces(tile,[[v]],i,{},kind,tile.detail);continue
            else:continue
            v=tile.project(np.asarray([tuple(p) for p in mesh.vertices]),crs,opt)
            surfaces(tile,([v[list(q)]] for q in mesh.faces),i,{},kind,tile.detail)
        return
    import trimesh
    from trimesh.resolvers import FilePathResolver
    class Local(FilePathResolver):
        def get(self,name):
            resolved=(path.parent/str(name)).resolve()
            if not resolved.is_relative_to(path.parent.resolve()) or resolved.stat().st_size>128*1024*1024:raise ValueError('external buffer')
            return resolved.read_bytes()
    scene=trimesh.load_scene(path,file_type=ext[1:],resolver=Local(str(path.parent)),allow_remote=False,process=False)
    for uid in scene.graph.nodes_geometry:
        mat,idx=scene.graph[uid];g=scene.geometry[idx]
        if not hasattr(g,'faces'):continue
        pos=tile.project(apply(g.vertices,mat),crs,opt)
        color=None
        if getattr(g.visual,'defined',False):
            try:color=np.asarray(g.visual.to_color().face_colors[:,:3])
            except Exception:pass
        tile.model(pos,g.faces,uid,{},kind,tile.detail or 2,color)
def stream(tile,file,ext,opt):
    if ext in ('.gml','.xml'):gml(tile,file,opt)
    elif ext in ('.jsonl','.geojsonl','.ndjson','.geojsonseq'):sequence(tile,file,opt,ext)
    elif ext=='.csv':csv_buildings(tile,file,opt)
    elif ext in ('.glb','.b3dm'):
        glb(tile,file.read(100*1024*1024),str(opt.get('id','glb')),opt.get('role','buildings'),tile.detail or 2,
            opts=opt,up=opt.get('up','Y'))
    elif ext in ('.json','.geojson','.cityjson'):
        data=file.read(120000000)
        obj=json.loads(data)
        if obj.get('type') in ('CityJSON','CityJSONFeature'):cityjson(tile,obj,opt)
        elif obj.get('type')=='FeatureCollection':
            k=tile.cursor('collection')
            for j in range(tile.resume(k),len(obj['features'])):
                if tile.expired():tile.advance(k,j);return
                feature(tile,obj['features'][j],j,opt)
            tile.advance(k,0)
        elif obj.get('type')=='Feature':feature(tile,obj,0,opt)
def one(tile,path,opt):
    path=Path(path)
    ext=path.suffix.lower()
    if ext=='.zip':
        with zipfile.ZipFile(path) as z:
            total=0
            k=tile.cursor('archive')
            start=tile.resume(k)
            for idx,entry in enumerate(z.infolist()):
                if idx<start:continue
                if not k and idx>=5000:break
                tile.advance(k,idx);tile.member_index=idx
                if tile.expired():return
                name=entry.filename;subext=Path(name).suffix.lower()
                if not entry.file_size or entry.file_size>512000000 or entry.compress_size*300<entry.file_size:continue
                if entry.is_dir() or '..' in name.split('/') or ':' in name or name.startswith('/'):continue
                if opt.get('member') and opt['member']!=name:continue
                if subext not in ('.gml','.xml','.json','.jsonl','.geojson','.geojsonl','.csv','.shp','.gpkg','.tif','.tiff','.hgt','.cityjson','.geojsonseq'):continue
                # PLATEAU 3rd-level mesh names use Japanese standard grid codes.
                if tile.source=='plateau':
                    q=re.search(r'(?:^|/)([0-9]{8})_',name)
                    if q:
                        s=q[1]
                        lat=int(s[:2])*2/3+int(s[4])/12+int(s[6])/120
                        lon=100+int(s[2:4])+int(s[5])/8+int(s[7])/80
                        if not tile.intersects([lon,lat,lon+1/80,lat+1/120]):continue
                total+=entry.file_size
                if total>850000000:
                    tile.incomplete=True;return
                if subext in ('.tif','.tiff','.hgt'):dem(tile,'/vsizip/'+path.as_posix()+'/'+name,opt)
                elif subext in ('.shp','.gpkg'):iter_vectors(tile,'/vsizip/'+path.as_posix()+'/'+name,opt)
                else:
                    with z.open(entry) as f:stream(tile,f,subext,opt)
                if tile.expired():return
                tile.advance(k,idx+1)
            tile.advance(k,0);tile.member_index=-1
    elif ext in ('.tif','.tiff','.hgt','.jp2','.asc'):dem(tile,str(path),opt)
    elif ext in ('.las','.laz'):pointcloud(tile,path,opt)
    elif ext in ('.shp','.fgb','.gpkg','.gdb','.parquet','.geoparquet'):
        if ext in ('.parquet','.geoparquet'):
            import pyarrow.parquet as pq
            with pq.ParquetFile(path) as data:
                metadata=data.schema_arrow.metadata or {}
                geo=json.loads(metadata.get(b'geo',b'{}'))
                column=geo.get('primary_column','geometry')
                definition=geo.get('columns',{}).get(column,{})
                crs=opt.get('crs') or definition.get('crs') or 'EPSG:4326'
                if isinstance(crs,dict):
                    from pyproj import CRS
                    crs=CRS.from_user_input(crs).to_string()
                west,south,east,north=transform_bounds('EPSG:4326',crs,*tile.bounds,densify_pts=12)
                cover=definition.get('covering',{}).get('bbox') or {}
                keys=['.'.join(cover.get(d,['bbox',d])) for d in ('xmin','ymin','xmax','ymax')]
                columns={data.schema.column(j).path:j for j in range(len(data.schema))}
                k=tile.cursor('parquet-group');b=tile.cursor('parquet-batch')
                def intersects(row):
                    if not all(name in columns for name in keys):return True
                    stats=[row.column(columns[name]).statistics for name in keys]
                    if not all(v and v.has_min_max for v in stats):return True
                    return stats[0].min<=east and stats[1].min<=north and stats[2].max>=west and stats[3].max>=south
                for group in range(tile.resume(k),data.num_row_groups):
                    if tile.expired():return
                    row=data.metadata.row_group(group)
                    if not intersects(row):
                        tile.advance(k,group+1);tile.advance(b,0);continue
                    restart=tile.resume(b)
                    for page,batch in enumerate(data.iter_batches(row_groups=[group],batch_size=256,use_threads=False)):
                        if page<restart:continue
                        if tile.expired():return
                        for i,record in enumerate(batch.to_pylist()):
                            bounds=record.get('bbox')
                            if isinstance(bounds,dict) and all(isinstance(bounds.get(name),(float,int)) for name in ('xmin','ymin','xmax','ymax')):
                                if bounds['xmax']<west or bounds['xmin']>east or bounds['ymax']<south or bounds['ymin']>north:continue
                            wkb=record.pop(column,None)
                            if wkb is None:continue
                            g=from_wkt(wkb,on_invalid='ignore') if isinstance(wkb,str) else from_wkb(wkb,on_invalid='ignore')
                            if g is None or g.is_empty:continue
                            p=record.get('properties') or record
                            if not isinstance(p,dict):p=record
                            kind=opt.get('role') or {'road':'roads','rail':'rail'}.get(p.get('subtype')) or layer_role(path.stem)
                            uid=p.get('id') or f'{group}-{page}-{i}'
                            if g.has_z and g.geom_type in ('MultiPolygon','Polygon') and kind in ('buildings','bridges','furniture','roads','rail','tunnels','terrain'):
                                polygons=g.geoms if hasattr(g,'geoms') else (g,)
                                surfaces(tile,([tile.project(list(r.coords),crs,opt) for r in (q.exterior,*q.interiors)] for q in polygons),uid,p,kind,tile.detail or 2)
                            else:tile.vector(g,p,uid,kind,crs)
                        tile.advance(b,page+1)
                    tile.advance(k,group+1);tile.advance(b,0)
                tile.advance(k,0)
        else:iter_vectors(tile,path,opt)
    elif ext=='.pbf':pbf(tile,path,opt)
    elif ext in ('.obj','.fbx','.gltf','.dxf','.ply'):model_file(tile,path,opt)
    elif ext=='.gz':
        with gzip.open(path,'rb') as f:
            # GlobalMLBuildingFootprints puts a GeoJSON feature on each line,
            # including releases whose compressed object ends in .csv.gz.
            kind=Path(path.stem).suffix.lower()
            if kind in ('','.csv','.json') and f.peek(256)[:256].lstrip().startswith(b'{') and tile.source=='ms-buildings':
                kind='.geojsonl'
            stream(tile,f,kind,opt)
    elif ext=='.3dtiles':
        import sqlite3,posixpath
        import contextlib
        uri=path.resolve().as_uri()+'?mode=ro&immutable=1'
        with contextlib.closing(sqlite3.connect(uri,uri=True,timeout=.3)) as db:
            db.execute('PRAGMA trusted_schema=OFF')
            db.execute('PRAGMA query_only=ON')
            db.setlimit(sqlite3.SQLITE_LIMIT_LENGTH,134217728)
            def get_db(ref,limit,meta):
                u=urlparse(ref)
                if u.scheme!='https' or u.netloc!='tiles.invalid' or not u.path.startswith('/data/'):raise ValueError('external archive reference')
                name=posixpath.normpath(unquote(u.path[6:]))
                if name.startswith(('/','..')) or '\\' in name:raise ValueError('archive path')
                row=db.execute('SELECT value FROM media WHERE key=? AND length(value)<=?',(name,limit)).fetchone()
                if not row:raise ValueError('missing tile or size limit')
                data=bytes(row[0])
                if data[:2]==b'\x1f\x8b':
                    with gzip.GzipFile(fileobj=io.BytesIO(data)) as z:data=z.read(limit+1)
                if len(data)>limit:raise ValueError('tile size limit')
                return data
            tileset(tile,'https://tiles.invalid/data/tileset.json',get_db,opt.get('role','buildings'),tile.detail or 2,80,opt)
    elif path.name.lower()=='tileset.json':
        base=path.parent.resolve()
        def get(ref,max_bytes,meta):
            uri=urlparse(ref)
            if uri.scheme!='file' or uri.netloc:raise ValueError('remote reference in local tileset')
            p=Path(url2pathname(uri.path)).resolve()
            if not p.is_relative_to(base) or p.stat().st_size>max_bytes:raise ValueError('tile path/size')
            return p.read_bytes()
        tileset(tile,path.resolve().as_uri(),get,opt.get('role','buildings'),tile.detail or 2,80,opt)
    else:
        with path.open('rb') as f:stream(tile,f,ext,opt)
def local_sources(tile):
    # Only the import root and explicit relative entries are considered.
    base=tile.folder/'imports'
    if not base.is_dir():return []
    out=[];sf={'.gml','.xml','.jsonl','.geojson','.json','.geojsonl','.laz','.las','.tif','.tiff','.hgt',
        '.gpkg','.shp','.gdb','.obj','.gltf','.fbx','.glb','.zip','.pbf','.parquet','.gz','.dxf','.ply','.csv','.fgb','.3dtiles','.cityjson','.geoparquet','.ndjson','.geojsonseq','.jp2','.asc'}
    for src in SOURCES.values():
        folder=base/src['id']
        if not folder.is_dir() or not folder.resolve().is_relative_to(base.resolve()):continue
        manifest=folder/'sources.json'
        if manifest.is_file():
            try:
                if manifest.stat().st_size>4000000:raise ValueError('oversize source index')
                entries=json.loads(manifest.read_text(encoding='utf-8-sig'))['files']
            except Exception as e:tile.note(e);continue
        else:entries=[dict(path=f.name) for f in folder.iterdir() if f.suffix.lower() in sf and not f.name.endswith('.meta.json')]
        for q in entries[:15000]:
            try:
                file=(folder/q['path']).resolve()
                if not file.is_relative_to(folder.resolve()) or not file.exists():continue
                if src['id'] in ('kr-open','sg-open') and (q.get('open') is not True or not q.get('license') or not q.get('attribution')):continue
                if q.get('open') is False:continue
                if not tile.intersects(q.get('bounds') or src.get('extent')):continue
                if q.get('role') and q['role'] not in src['roles']:continue
                if src['roles']==['buildings']:q.setdefault('role','buildings')
                if src['id'] in ('aw3d30','srtm'):q.setdefault('datum','EGM96')
                if src['id']=='3dbag':q.setdefault('crs','EPSG:28992')
                if src['id']=='nyc' and not q.get('crs') and file.suffix.lower() in ('.gml','.obj','.fbx','.zip'):
                    q.update(crs='EPSG:2263');q.setdefault('scaleZ',.3048006096)
                if src['id']=='plateau' and file.suffix.lower()=='.gml':q.setdefault('crs','EPSG:6697')
                out.append((src['id'],file,q))
            except Exception as e:tile.note(e)
    return sorted(out,key=lambda x:(SOURCES[x[0]]['tier'],-numeric(x[2].get('lod'),0),numeric(x[2].get('resolution'),999),str(x[1])))
