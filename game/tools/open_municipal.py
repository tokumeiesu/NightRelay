"""Windowed access to municipal building records. Reads are limited to
the current tile, with resumable pages and the common network allow-list."""
from __future__ import annotations
from urllib.parse import urlencode
import re
from shapely.geometry import shape
from open_tile import numeric,clean

def footprint(tile):
    w,s,e,n=tile.bounds
    return 'POLYGON(('+','.join(f'{x:.9f} {y:.9f}' for x,y in ((w,s),(e,s),(e,n),(w,n),(w,s)))+'))'

def feature(tile,row,index):
    if not isinstance(row,dict):return
    geometry=row.get('geometry') or {}
    if geometry.get('type') not in ('Polygon','MultiPolygon'):return
    p={str(k).lower():v for k,v in (row.get('properties') or {}).items() if v is not None}
    if tile.source=='paris-bati':
        # Upper-floor projections and skybridges do not create street walls.
        if str(p.get('b_rdc','')).strip().lower() in ('non','f','false','0','n'):return
        floors=numeric(p.get('nb_pl'),0) or numeric(p.get('h_et_max'),0)
        if 1<=floors<=150:p['floors']=round(floors)
        p.pop('height',None)
    if tile.source=='nyc-outline':
        h=numeric(p.get('height_roof'),0)*.3048
        if 1<=h<=750:p['height']=h
    uid=p.get('doitt_id') or p.get('objectid') or p.get('id') or row.get('id') or index
    tile.vector(shape(geometry),p,clean(uid,88),'buildings')

def ingest(tile,records,start,token):
    for i,row in enumerate(records):
        if tile.expired():
            tile.incomplete=True;return False
        try:feature(tile,row,start+i)
        except (ValueError,TypeError,KeyError,IndexError):continue
    tile.progress[token]=True
    return True

def nyc_records(tile,net):
    # Independent of the much larger CityGML archive: usable on first visit
    # and still supplies gaps in later geometry releases.
    link='https://data.cityofnewyork.us/resource/5zhs-2jue.geojson'
    tile.detail=1
    for offset in range(0,20000,2000):
        if tile.expired():tile.incomplete=True;return
        url=link+'?'+urlencode({'$where':"intersects(the_geom, '"+footprint(tile)+"')",
            '$limit':2000,'$offset':offset,'$order':':id'})
        token=tile.checkpoint('records',url)
        if tile.progress.get(token):continue
        tile.catalog.append([tile.source,url,1,'buildings'])
        data=net.json(url,limit=12<<20)
        rows=data.get('features')
        if not isinstance(rows,list) or len(rows)>2000:raise ValueError('Invalid footprint page')
        if not ingest(tile,rows,offset,token):return
        if len(rows)<2000:break

def city_export(tile,net):
    host,collection,year={
        'paris-bati':('opendata.paris.fr','volumesbatisparis',0),
        'ca-vancouver':('opendata.vancouver.ca','building-footprints-2015',2015)
    }[tile.source]
    dataset='https://'+host+'/api/explore/v2.1/catalog/datasets/'+collection
    meta=net.json(dataset,limit=2<<20)
    field=next((f['name'] for f in meta.get('fields',[]) if f.get('type')=='geo_shape'
              and re.fullmatch('[a-zA-Z_][a-zA-Z0-9_]{0,62}',f.get('name',''))),None)
    if not field:raise ValueError('No geometry column in municipal catalogue')
    tile.epoch=year;tile.detail=0
    # Export four small, focus-first quadrants. Coincident records crossing
    # a cut are resolved by the same footprint ownership rule as other data.
    w,s,e,n=tile.bounds;u,v=(w+e)*.5,(s+n)*.5
    cells=sorted([(a,b,c,d) for a,c in ((w,u),(u,e)) for b,d in ((s,v),(v,n))],
        key=lambda box:sum((p-f)**2 for p,f in zip(tile.to_local((box[0]+box[2])*.5,(box[1]+box[3])*.5),tile.focus)))
    for cell in cells:
        if tile.expired():tile.incomplete=True;return
        l,b,r,t=cell
        ring=','.join(f'{x:.9f} {y:.9f}' for x,y in ((l,b),(r,b),(r,t),(l,t),(l,b)))
        url=dataset+'/exports/geojson?'+urlencode({'where':f"intersects({field},geom'POLYGON(({ring}))')"})
        token=tile.checkpoint('geojson',url)
        if tile.progress.get(token):continue
        tile.catalog.append([tile.source,url,0,'buildings'])
        data=net.json(url,limit=16<<20)
        rows=data.get('features')
        if not isinstance(rows,list) or len(rows)>32000:raise ValueError('Invalid municipal export')
        if not ingest(tile,rows,0,token):return
