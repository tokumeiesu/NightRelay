"""Read official Sentinel-2 L2A viewing incidence, not sun angles/camera RPCs."""
from dataclasses import dataclass
from datetime import datetime
import math
import re
from xml.etree import ElementTree as ET

_WGS84_UTM = re.compile(r"EPSG:(32[67](?:0[1-9]|[1-5][0-9]|60))")
_TILE_ID = re.compile(r"(S2[A-D])_OPER_MSI_L2A_TL_[A-Z0-9]{3,8}_\d{8}T\d{6}_A(\d{6})_T(\d{2}[C-HJ-NP-X][A-HJ-NP-Z]{2})_N\d{2}\.\d{2}")
_UTC = re.compile(r"\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(?:\.\d{1,6})?Z")
_BANDS = ("B01","B02","B03","B04","B05","B06","B07","B08","B8A","B09","B10","B11","B12")
_RES = (60,10,10,10,20,20,20,10,20,60,60,20,20)


@dataclass(frozen=True)
class Tile:
    tile_id: str
    sensing_time: str
    spacecraft: str
    absolute_orbit: int
    mgrs: str
    epsg: int
    ulx: float
    uly: float
    grids: dict
    mask_bands: frozenset


def _name(node):
    return node.tag.split("}", 1)[-1]


def _children(node, name):
    return [n for n in node if _name(n) == name]


def _one(node, name, **attrs):
    found = [n for n in _children(node, name) if all(n.get(k) == v for k,v in attrs.items())]
    if len(found) != 1:
        raise ValueError("missing or duplicate Sentinel-2 " + name)
    return found[0]


def _txt(node, name):
    return (_one(node,name).text or "").strip()


def _utc(value):
    if not isinstance(value,str) or not _UTC.fullmatch(value):
        raise ValueError("invalid Sentinel-2 sensing time")
    return datetime.fromisoformat(value.replace("Z","+00:00"))


def _angle_grid(node):
    for axis in ("COL_STEP","ROW_STEP"):
        step = _one(node,axis)
        if step.get("unit") != "m" or float(step.text or "0") != 5000:
            raise ValueError("unsupported Sentinel-2 view grid spacing")
    values = _children(_one(node,"Values_List"), "VALUES")
    if len(values) != 23:
        raise ValueError("unsupported Sentinel-2 row count")
    rows = []
    for line in values:
        tokens = (line.text or "").split()
        if len(tokens) != 23:
            raise ValueError("unsupported Sentinel-2 column count")
        rows.append(tuple(None if s == "NaN" else float(s) for s in tokens))
    return rows


def _enu(zenith, azimuth):
    z, a = math.radians(zenith), math.radians(azimuth)
    return (math.sin(z)*math.sin(a), math.sin(z)*math.cos(a), math.cos(z))


def parse_tile_metadata(xml, *, expected_tile_id=None, expected_datetime=None, expected_mgrs=None, expected_spacecraft=None):
    if (not isinstance(xml,bytes) or not 64 <= len(xml) <= 2_800_000
            or b"\x00" in xml or b"<!DOCTYPE" in xml.upper() or b"<!ENTITY" in xml.upper()):
        raise ValueError("invalid Sentinel-2 XML bytes")
    try:
        root = ET.fromstring(xml)
    except ET.ParseError as err:
        raise ValueError("invalid Sentinel-2 XML syntax") from err
    if not re.fullmatch(r"\{https?://(?:psd-\d+(?:\.\d+)?\.)?sentinel2\.eo\.esa\.int/PSD/S2_PDI_Level-2A_Tile_Metadata\.xsd\}Level-2A_Tile_ID", root.tag):
        raise ValueError("not official Sentinel-2 Level-2A tile metadata")
    info = _one(root,"General_Info")
    tile_id = _txt(info,"TILE_ID")
    m = _TILE_ID.fullmatch(tile_id)
    if not m:
        raise ValueError("invalid Sentinel-2 tile ID")
    spacecraft, absolute_orbit, mgrs = m.groups()
    if expected_spacecraft in ("sentinel-2a","sentinel-2b","sentinel-2c","sentinel-2d"):
        expected_spacecraft = "S2" + expected_spacecraft[-1].upper()
    dt = _txt(info,"SENSING_TIME")
    time = _utc(dt)
    if ((expected_tile_id is not None and tile_id != expected_tile_id)
            or (expected_mgrs is not None and mgrs != expected_mgrs)
            or (expected_spacecraft is not None and spacecraft != expected_spacecraft)
            or (expected_datetime is not None and abs((time-_utc(expected_datetime)).total_seconds()) >= 0.001)):
        raise ValueError("Sentinel-2 acquisition does not match catalogue")
    geometric = _one(root,"Geometric_Info")
    geo = _one(geometric,"Tile_Geocoding")
    p = _WGS84_UTM.fullmatch(_txt(geo,"HORIZONTAL_CS_CODE"))
    if not p:
        raise ValueError("unsupported Sentinel-2 projection")
    epsg = int(p.group(1))
    if epsg != (32600 if mgrs[2] >= "N" else 32700) + int(mgrs[:2]):
        raise ValueError("Sentinel-2 UTM and MGRS mismatch")
    g = _one(geo,"Geoposition",resolution="10")
    ulx,uly = float(_txt(g,"ULX")),float(_txt(g,"ULY"))
    s = _one(geo,"Size",resolution="10")
    if (int(_txt(s,"NROWS")) != 10980 or int(_txt(s,"NCOLS")) != 10980
            or float(_txt(g,"XDIM")) != 10 or float(_txt(g,"YDIM")) != -10
            or not 0 <= ulx < 900000 or not 0 <= uly <= 10_000_000):
        raise ValueError("unsupported Sentinel-2 tile grid")
    grids = {}
    for view in _children(_one(geometric,"Tile_Angles"),"Viewing_Incidence_Angles_Grids"):
        b,d = int(view.get("bandId","-1")),int(view.get("detectorId","-1"))
        if not (0 <= b <= 12 and 1 <= d <= 12) or (b,d) in grids:
            raise ValueError("invalid Sentinel-2 band/detector metadata")
        zen = _angle_grid(_one(view,"Zenith"))
        azi = _angle_grid(_one(view,"Azimuth"))
        vec = []
        for zr,ar in zip(zen,azi):
            row = []
            for z,a in zip(zr,ar):
                if z is None and a is None:
                    row.append(None)
                elif z is None or a is None or not (0 <= z <= 30 and 0 <= a <= 360):
                    raise ValueError("invalid Sentinel-2 viewing angle")
                else:
                    row.append(_enu(z,a))
            vec.append(tuple(row))
        grids[b,d] = tuple(vec)
    if not grids:
        raise ValueError("no Sentinel-2 viewing grids")
    masks = set()
    for q in _children(root,"Quality_Indicators_Info"):
        for pixel in _children(q,"Pixel_Level_QI"):
            for mask in _children(pixel,"MASK_FILENAME"):
                if mask.get("type") != "MSK_DETFOO":
                    continue
                band = int(mask.get("bandId","-1"))
                name = (mask.text or "").strip()
                if not 0 <= band <= 12 or band in masks:
                    raise ValueError("invalid Sentinel-2 detector footprint inventory")
                pattern = rf"GRANULE/L2A_T{mgrs}_A{absolute_orbit}_\d{{8}}T\d{{6}}/QI_DATA/MSK_DETFOO_{_BANDS[band]}\.jp2"
                if re.fullmatch(pattern,name):
                    masks.add(band)
    return Tile(tile_id,dt,spacecraft,int(absolute_orbit),mgrs,epsg,ulx,uly,grids,frozenset(masks))


def _interpolate(grid,x,y):
    """Require every positively weighted node of this one detector; never extrapolate."""
    c,r = math.floor(x),math.floor(y)
    dx,dy = x-c,y-r
    vec = [0.,0.,0.]
    for rr,cc,w in ((r,c,(1-dx)*(1-dy)),(r,c+1,dx*(1-dy)),(r+1,c,(1-dx)*dy),(r+1,c+1,dx*dy)):
        if w <= 1e-10:
            continue
        v = grid[rr][cc]
        if v is None:
            return None
        for i in range(3):
            vec[i] += w*v[i]
    norm = math.hypot(*vec)
    return [v/norm for v in vec] if norm > 0.99 else None


def sample_projected(tile,x,y,*,band_id=3,detector_id=None,require_detector=True):
    x,y = x-tile.ulx,tile.uly-y
    if not (0 <= x < 109800 and 0 <= y < 109800 and 0 <= band_id <= 12):
        return None
    if detector_id is not None and not 1 <= detector_id <= 12:
        return None
    if detector_id is None and require_detector:
        return None
    hits = []
    for (band,detector),grid in tile.grids.items():
        if band != band_id or (detector_id is not None and detector != detector_id):
            continue
        angle = _interpolate(grid,x/5000,y/5000)
        if angle:
            hits.append((detector,angle))
    if len(hits) != 1:
        return None
    d,v = hits[0]
    return {"band_id":band_id,"detector_id":d,"zenith_deg":math.degrees(math.atan2(math.hypot(*v[:2]),v[2])),
            "azimuth_deg":math.degrees(math.atan2(v[0],v[1]))%360 if math.hypot(*v[:2]) > 1e-10 else None,
            "enu":v,"confidence":"detector-mask" if detector_id is not None else "unique-grid"}


def sample_points(tile,points_lonlat,*,band_id=3,mask_path=None,require_detector=True):
    """Read at most 81 coordinates with a single local same-band JP2 open."""
    import numpy as np
    import rasterio
    from rasterio.warp import transform
    if not isinstance(band_id,int) or not 0 <= band_id <= 12:
        raise ValueError("invalid Sentinel-2 band")
    points = list(points_lonlat)
    if not 1 <= len(points) <= 81 or any(not (-180 <= a <= 180 and -80 <= o <= 84) for a,o in points):
        raise ValueError("invalid Sentinel-2 sample coordinates")
    xs,ys = transform("EPSG:4326",f"EPSG:{tile.epsg}",*zip(*points))
    if mask_path is None:
        return [sample_projected(tile,x,y,band_id=band_id,require_detector=require_detector) for x,y in zip(xs,ys)]
    if band_id not in tile.mask_bands:
        raise ValueError("no supported same-band Sentinel-2 detector footprint in tile")
    resolution = _RES[band_id]
    with rasterio.Env(GDAL_NUM_THREADS="1",GDAL_DISABLE_READDIR_ON_OPEN="EMPTY_DIR",OPJ_NUM_THREADS="1"):
        with rasterio.open(mask_path,driver="JP2OpenJPEG") as mask:
            if (mask.count!=1 or mask.dtypes[0]!="uint8" or not mask.crs or mask.crs.to_epsg()!=tile.epsg
                    or mask.width!=109800//resolution or mask.height!=109800//resolution
                    or tuple(mask.transform)[:6]!=(resolution,0,tile.ulx,0,-resolution,tile.uly)):
                raise ValueError("Sentinel-2 detector footprint raster does not align with tile")
            out = []
            for x,y,r in zip(xs,ys,mask.sample(zip(xs,ys),masked=True)):
                d = int(r[0]) if not np.ma.is_masked(r[0]) else 0
                out.append(sample_projected(tile,x,y,band_id=band_id,detector_id=d))
    return out

