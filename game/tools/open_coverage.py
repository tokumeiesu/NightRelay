"""Regional discovery, never a claim that a specific asset exists."""
# Same island envelopes as jp-photo-region.mjs. Test the tile extent so that
# coastal footprints on an edge are eligible in either tile.
JAPAN=(
 (139.08,41.1,146.1,45.7),
 (138.05,38.05,142.3,41.68),
 (136.35,36.2,141.6,38.6),
 (132.05,35.21,141.32,36.66),
 (130.7,34,140.99,35.3),
 (129.44,33.28,136.46,34.14),
 (128.37,30,132.45,33.86),
 (128.94,33.95,129.53,34.8),
 (128.24,27,130.38,30.18),
 (126.45,26,129.02,27.18),
 (127.2,25.7,128.4,26.05),
 (122.83,23.91,125.75,25.12),
 (131.05,25.72,131.49,26.18),
 (139,30,140.12,34.9),
 (140.7,24.1,142.42,28.08),
 (136,20.3,136.2,20.53),
 (153.85,24.18,154.15,24.4)
)
def eligible(tile,source):
    if not tile.intersects(source.get('extent')):return False
    if source.get('driver')=='plateau':
        return any(tile.intersects(box) for box in JAPAN)
    return True
# The optional preferences are a sequence of registered IDs per feature
# class. They change tie-breaking only where both sources provide coverage.
ROLES=('buildings','interiors','roads','bridges','tunnels','rail','terrain','water','land','vegetation','furniture','places')
def read_priorities(folder,sources,bounds):
    import json
    file=folder/'selection.json'
    if not file.is_file() or file.stat().st_size>131072:return {}
    try:
        obj=json.loads(file.read_text(encoding='utf-8-sig'))
        if not isinstance(obj,dict) or obj.get('schema')!=1:return {}
        out={}
        def merge(policy):
            if not isinstance(policy,dict):return
            for role,ids in policy.items():
                if role not in ROLES or not isinstance(ids,list):continue
                out[role]=list(dict.fromkeys(k for k in ids[:32] if isinstance(k,str) and k in sources))
        merge(obj.get('prefer'))
        for area in (obj.get('areas') or [])[:128]:
            if not isinstance(area,dict):continue
            box=area.get('bbox')
            if not isinstance(box,list) or len(box)!=4 or not all(isinstance(v,(int,float)) for v in box):continue
            w,s,e,n=box
            if -180<=w<e<=180 and -90<=s<n<=90 and bounds[2]>=w and bounds[0]<=e and bounds[3]>=s and bounds[1]<=n:
                merge(area.get('prefer'))
        return out
    except (ValueError,TypeError,OSError):return {}

def feature_role(channel,obj):
    if channel=='indoor':return 'interiors'
    if channel=='roads':
        return 'bridges' if obj.get('bridge') else 'tunnels' if obj.get('tunnel') else 'roads'
    if channel in ('assets','structures'):return obj.get('kind') or 'furniture'
    if channel!='features':return channel
    p=obj.get('properties') or {}
    if p.get('railway'):return 'rail'
    if p.get('waterway') or p.get('natural') in ('water','coastline','bay','wetland'):return 'water'
    if p.get('natural') in ('wood','scrub','tree','tree_row','grassland') or p.get('landuse')=='forest':return 'vegetation'
    if p.get('landuse') or p.get('landcover') or p.get('natural') or p.get('leisure'):return 'land'
    return 'roads' if p.get('highway') and obj.get('geometry',{}).get('type')!='Point' else 'furniture'

def preference(tile,role,source):
    ids=getattr(tile,'priorities',{}).get(role,())
    return ids.index(source) if source in ids else len(ids)

def score(tile,role,obj):
    group=feature_role(role,obj)
    chosen=preference(tile,group,obj.get('openSource'))
    # Rank a usable model before a projection or footprint at a higher
    # nominal LOD, which may be a 2D representation of the same building.
    quality=0
    if group=='buildings':
        quality=0 if obj.get('openShape') else 1 if obj.get('observedHeight') else 2
    return chosen,quality,obj.get('openTier',9),-obj.get('openLOD',0),int(obj.get('openAncestor',False)),obj.get('openError',0.),-obj.get('openYear',0)

def summarize(data):
    summary={}
    def get(role,src):
        return summary.setdefault(role,{}).setdefault(src,{'count':0,'models':0,'lod':{}})
    for channel in ('buildings','roads','features','assets','places','indoor'):
        for obj in data.get(channel,()):
            src=obj.get('openSource')
            if not src:continue
            row=get(feature_role(channel,obj),src);row['count']+=1
            if obj.get('openShape'):row['models']+=1
            level=str(float(obj.get('openLOD') or 0)).removesuffix('.0')
            row['lod'][level]=row['lod'].get(level,0)+1
    for layer in (data.get('terrain') or {}).get('sources',()):
        get('terrain',layer['source'])['resolution']=layer.get('resolution')
    return summary
