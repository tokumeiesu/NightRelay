"""Reduce Natural Earth v5.1.2 Admin-0 Map Units to game traffic lookup polygons.
Input: https://raw.githubusercontent.com/nvkelso/natural-earth-vector/v5.1.2/geojson/ne_10m_admin_0_map_units.geojson
Natural Earth is public domain: https://www.naturalearthdata.com/about/terms-of-use/
Usage: python traffic-jurisdictions.py INPUT.geojson OUTPUT.json (requires Shapely).
No multiplayer or runtime service requires the input or Shapely for traffic.
"""
import gzip, json, sys
from shapely.geometry import shape

# Explicit exceptions to right-hand traffic (ISO alpha-2). Map units distinguish
# overseas territories; the US Virgin Islands, for example, are not tagged US.
# RAC international guide: https://www.rac.co.uk/drive/travel/advice/driving-on-the-left-or-right-across-the-world/
LEFT = frozenset("""
AG AI AU BB BD BM BN BS BT BW CC CK CX CY DM FK FJ GB GD GG GY HK ID IE IM IN IO JE JM JP KE KI KN KY
LC LK LS MO MS MT MU MV MW MY MZ NA NF NP NR NU NZ PG PK PN SB SC SG SH SR SZ TC TH TL TK TO TT TV TZ
UG VC VG VI WS ZA ZM ZW
""".split())
# UK sovereign base areas and Northern Cyprus also use left-hand traffic.
LEFT_UNITS = frozenset(('ESB','WSB','CYN'))
# Unknown/de facto transition, no ordinary road network or conflicting classification.
UNKNOWN = frozenset(('AQ','XD','TF','HM','BV','GS'))

def compact(f):
    p=f['properties']; iso=p.get('ISO_A2_EH','-99'); unit=p.get('GU_A3','-99')
    if (iso in UNKNOWN or len(iso)!=2) and unit not in LEFT_UNITS:return []
    side='left' if iso in LEFT or unit in LEFT_UNITS else 'right'
    # Keep small islands and valid holes; 100–550m simplification is adequate
    # only for jurisdiction selection, never road alignment or geometry.
    g=shape(f['geometry'])
    polys=g.geoms if g.geom_type=='MultiPolygon' else [g]
    out=[]
    for poly in polys:
        if poly.is_empty or poly.geom_type!='Polygon':continue
        rings=[]
        tol=min(.012,max(.00005,poly.area**.5*.025))
        poly=poly.simplify(tol,preserve_topology=True)
        for ring in (poly.exterior,*poly.interiors):
            coords=[[round(x,5),round(y,5)] for x,y in ring.coords[:-1]]
            if len(set(map(tuple,coords)))>=3:rings.append(coords)
        if not rings:continue
        out.append([side,rings,iso if len(iso)==2 else None])
    return out

with open(sys.argv[1],encoding='utf-8') as f: source=json.load(f)
with open(sys.argv[2],"wb") as raw, gzip.GzipFile(filename="",mode="wb",fileobj=raw,mtime=0) as f:
    f.write(json.dumps([record for row in source['features'] for record in compact(row)],separators=(",",":")).encode("utf-8"))
    f.write(b"\n")
