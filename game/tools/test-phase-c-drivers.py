"""Regression unit tests for Phase C OpenEarth regional drivers."""
from __future__ import annotations
import gzip
import io
import json
import os
import re
import ssl
import struct
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
OE_LIBS = Path(os.environ.get("NIGHTRELAY_OPEN_LIBS") or Path.home() / "Documents/NightRelay/SDK/OpenEarth479/python")
if OE_LIBS.is_dir():
    sys.path.insert(0, str(OE_LIBS))

import open_models
import open_plateau
import open_remote
from open_tile import Tile
from rasterio.warp import transform_bounds


class _FakeHeaders(dict):
    def get(self, key, default=None):
        for k, v in self.items():
            if k.lower() == key.lower():
                return v
        return default


class _FakeResp:
    def __init__(self, body: bytes, status: int = 200, headers: dict | None = None):
        self._buf = io.BytesIO(body)
        self.status = status
        self.headers = _FakeHeaders(headers or {})

    def read(self, n: int = -1) -> bytes:
        return self._buf.read(n)

    def __enter__(self):
        return self

    def __exit__(self, *args):
        return False


def _make_minimal_shp_dbf(da_id: int, bbox: tuple[float, float, float, float]) -> tuple[bytes, bytes]:
    x0, y0, x1, y1 = bbox
    ring = [(x0, y0), (x1, y0), (x1, y1), (x0, y1), (x0, y0)]
    rec = struct.pack("<I4dII", 5, x0, y0, x1, y1, 1, len(ring)) + struct.pack("<I", 0)
    for x, y in ring:
        rec += struct.pack("<2d", x, y)
    rec_hdr = struct.pack(">II", 1, len(rec) // 2)
    total_bytes = 100 + len(rec_hdr) + len(rec)
    shp_hdr = struct.pack(">IIIIIII", 9994, 0, 0, 0, 0, 0, total_bytes // 2)
    shp_hdr += struct.pack("<II4d4d", 1000, 5, x0, y0, x1, y1, 0, 0, 0, 0)
    shp = shp_hdr + rec_hdr + rec

    field_desc = b"DELIVERY_A\x00" + b"N" + b"\x00" * 4 + bytes([4, 0]) + b"\x00" * 14
    dbf_hdr = struct.pack("<4BIHH20x", 3, 26, 12, 31, 1, 32 + len(field_desc) + 1, 5)
    dbf_rec = b" " + f"{da_id:>4}".encode("ascii")
    dbf = dbf_hdr + field_desc + b"\r" + dbf_rec + b"\x1a"
    return shp, dbf


def _make_nyc_citygml(x: float, y: float, z_ft: float = 32.8084) -> bytes:
    return f"""<?xml version="1.0" encoding="UTF-8"?>
<core:CityModel xmlns:core="http://www.opengis.net/citygml/2.0"
  xmlns:bldg="http://www.opengis.net/citygml/building/2.0"
  xmlns:gml="http://www.opengis.net/gml">
  <core:cityObjectMember>
    <bldg:Building gml:id="test_bldg_1">
      <bldg:boundedBy>
        <bldg:RoofSurface>
          <bldg:lod2MultiSurface>
            <gml:MultiSurface srsName="EPSG:2263" srsDimension="3">
              <gml:surfaceMember><gml:Polygon><gml:exterior><gml:LinearRing>
                <gml:posList>{x} {y} {z_ft} {x+40} {y} {z_ft} {x+40} {y+40} {z_ft} {x} {y+40} {z_ft} {x} {y} {z_ft}</gml:posList>
              </gml:LinearRing></gml:exterior></gml:Polygon></gml:surfaceMember>
            </gml:MultiSurface>
          </bldg:lod2MultiSurface>
        </bldg:RoofSurface>
      </bldg:boundedBy>
      <bldg:boundedBy>
        <bldg:GroundSurface>
          <bldg:lod2MultiSurface>
            <gml:MultiSurface srsName="EPSG:2263" srsDimension="3">
              <gml:surfaceMember><gml:Polygon><gml:exterior><gml:LinearRing>
                <gml:posList>{x} {y} 0 {x} {y+40} 0 {x+40} {y+40} 0 {x+40} {y} 0 {x} {y} 0</gml:posList>
              </gml:LinearRing></gml:exterior></gml:Polygon></gml:surfaceMember>
            </gml:MultiSurface>
          </bldg:lod2MultiSurface>
        </bldg:GroundSurface>
      </bldg:boundedBy>
    </bldg:Building>
  </core:cityObjectMember>
</core:CityModel>
""".encode("utf-8")


class PhaseCDriverTests(unittest.TestCase):
    def test_ssl_context_strict(self):
        ctx = open_remote.ssl_context()
        self.assertEqual(ctx.verify_mode, ssl.CERT_REQUIRED)
        self.assertTrue(ctx.check_hostname)
        self.assertIn("archive.3dbag.nl", open_remote.HOSTS["3dbag"])
        self.assertIn("s-media.nyc.gov", open_remote.HOSTS["nyc"])

    def test_nyc_range_zip_extracts_matching_da_and_parses_citygml(self):
        with tempfile.TemporaryDirectory() as tmp:
            # Lower Manhattan tile (approx 40.71N, -74.00W)
            tile = Tile(tmp, 4824, 6160, 40.71, -74.00, seconds=30, offline=False)
            tile.begin("nyc", 2, 2024)
            bx0, by0, bx1, by1 = transform_bounds("EPSG:4326", "EPSG:2263", *tile.bounds, densify_pts=9)
            cx, cy = (bx0 + bx1) * 0.5, (by0 + by1) * 0.5
            shp, dbf = _make_minimal_shp_dbf(7, (bx0 - 200, by0 - 200, bx1 + 200, by1 + 200))
            gml_bytes = _make_nyc_citygml(cx - 20, cy - 20, 40.0)
            zbuf = io.BytesIO()
            with zipfile.ZipFile(zbuf, "w", compression=zipfile.ZIP_DEFLATED) as z:
                z.writestr("DeliveryArea.shp", shp)
                z.writestr("DeliveryArea.dbf", dbf)
                z.writestr("DA_WISE_GMLs/DA7_3D_Buildings_Merged.gml", gml_bytes)
                z.writestr("DA_WISE_GMLs/DA8_3D_Buildings_Merged.gml", b"should not download")
            archive = zbuf.getvalue()

            class _RangeOpener:
                def open(self, req, timeout=10):
                    url = req.full_url
                    self.last_url = url
                    hdrs = {"Accept-Ranges": "bytes", "ETag": '"nyc-test-v1"'}
                    if req.get_method() == "HEAD":
                        hdrs["Content-Length"] = str(len(archive))
                        return _FakeResp(b"", 200, hdrs)
                    rng = req.get_header("Range")
                    m = re.fullmatch(r"bytes=(\d+)-(\d+)", rng or "")
                    self_assert = m is not None
                    if not self_assert:
                        raise AssertionError(f"Expected Range header, got {rng}")
                    s, e = int(m[1]), int(m[2])
                    body = archive[s : e + 1]
                    hdrs["Content-Range"] = f"bytes {s}-{s + len(body) - 1}/{len(archive)}"
                    hdrs["Content-Length"] = str(len(body))
                    return _FakeResp(body, 206, hdrs)

            net = open_remote.Anonymous(tile, 32 << 20)
            net.opener = _RangeOpener()
            open_remote.nyc(tile, net)
            self.assertEqual(len(tile.buildings), 1)
            self.assertAlmostEqual(tile.buildings[0]["observedHeight"], 40.0 * 0.3048006096, places=2)
            gz_files = list((net.files / "nyc").glob("*.gml.gz"))
            self.assertEqual(len(gz_files), 1)
            with gzip.open(gz_files[0], "rb") as f:
                self.assertIn(b"test_bldg_1", f.read())

    def test_berlin_atom_feed_filters_utm_grid(self):
        with tempfile.TemporaryDirectory() as tmp:
            # Central Berlin (52.52N, 13.405E)
            tile = Tile(tmp, 8801, 5374, 52.52, 13.405, seconds=30, offline=False)
            tile.begin("de-be", 2, 2026)
            bx0, by0, bx1, by1 = transform_bounds("EPSG:4326", "EPSG:25833", *tile.bounds, densify_pts=9)
            e_in = int((bx0 + bx1) / 2000)
            n_in = int((by0 + by1) / 2000)
            root_atom = f"""<?xml version="1.0" encoding="UTF-8"?>
<feed xmlns="http://www.w3.org/2005/Atom" xmlns:georss="http://www.georss.org/georss">
  <entry>
    <title>3D-Gebäudemodelle LoD 2</title>
    <link href="https://gdi.berlin.de/data/a_lod2/atom/0.atom" rel="alternate" type="application/atom+xml"/>
    <georss:polygon>52.69 13.07 52.69 13.78 52.32 13.78 52.32 13.07 52.69 13.07</georss:polygon>
    <category term="http://www.opengis.net/def/crs/EPSG/0/25833"/>
  </entry>
</feed>""".encode("utf-8")
            sub_atom = f"""<?xml version="1.0" encoding="UTF-8"?>
<feed xmlns="http://www.w3.org/2005/Atom">
  <entry>
    <title>LoD2 EPSG25833</title>
    <link href="https://gdi.berlin.de/data/a_lod2/atom/LoD2_{e_in:03}_{n_in:04}.zip" rel="section" type="application/x-gmz"/>
    <link href="https://gdi.berlin.de/data/a_lod2/atom/LoD2_999_9999.zip" rel="section" type="application/x-gmz"/>
  </entry>
</feed>""".encode("utf-8")
            taken = []

            class _Net:
                remaining = 50 << 20
                def __call__(self, url, limit=0, meta=False):
                    return sub_atom if url.endswith("0.atom") else root_atom
                def take(self, url, opt, limit=0, ext=None):
                    taken.append((url, opt))

            open_remote.berlin(tile, _Net())
            self.assertEqual(len(taken), 1)
            self.assertIn(f"LoD2_{e_in:03}_{n_in:04}.zip", taken[0][0])
            self.assertEqual(taken[0][1]["crs"], "EPSG:25833")

    def test_german_progress_resume_advances_past_48_cap(self):
        with tempfile.TemporaryDirectory() as tmp:
            tile = Tile(tmp, 8709, 5679, 48.135, 11.58, seconds=30, offline=False)
            tile.begin("de-by", 2, 2026)
            bx0, by0, bx1, by1 = transform_bounds("EPSG:4326", "EPSG:25832", *tile.bounds, densify_pts=9)
            e0 = int(bx0 // 1000)
            n0 = int(by0 // 1000)
            urls = "".join(
                f"<file name='{e0}_{n0}_{i}.gml'>"
                f"<url>https://download1.bayernwolke.de/a/lod2/citygml/{e0}_{n0}.gml?part={i}</url>"
                f"<url>https://download2.bayernwolke.de/a/lod2/citygml/{e0}_{n0}.gml?part={i}</url>"
                f"</file>"
                for i in range(52)
            )
            xml = f"<metalink xmlns='urn:ietf:params:xml:ns:metalink'>{urls}</metalink>".encode("utf-8")
            taken = []
            limits = []

            class _Net:
                def __call__(self, url, limit=0, meta=False):
                    return xml
                def take(self, url, opt, limit=0, ext=None):
                    taken.append(url); limits.append(limit)

            open_remote.german(tile, _Net(), True)
            self.assertEqual(len(taken), 48)
            self.assertTrue(all(u.startswith("https://download1.") for u in taken))
            self.assertEqual(limits[0], 192 << 20)
            self.assertTrue(tile.incomplete)
            tile.incomplete = False
            open_remote.german(tile, _Net(), True)
            self.assertEqual(len(taken), 52)
            self.assertFalse(tile.incomplete)

    def test_ign_wfs_resume_construction_lineaire_and_pos_rel(self):
        with tempfile.TemporaryDirectory() as tmp:
            tile = Tile(tmp, 8300, 5642, 48.8566, 2.3522, seconds=30, offline=False)
            tile.begin("ign-topo", 2, 2026)
            calls = []

            class _Net:
                def __init__(self):
                    self.page_calls = 0
                def source_exhausted(self):
                    return False
                def json(self, url, params=None, limit=0):
                    tn = params["TYPENAMES"]
                    si = params["startIndex"]
                    calls.append((tn, si))
                    if tn == "BDTOPO_V3:construction_lineaire":
                        return {"features": [
                            {"type": "Feature", "id": "cl.1", "geometry": {"type": "LineString", "coordinates": [[tile.lon - 0.001, tile.lat], [tile.lon + 0.001, tile.lat]]},
                             "properties": {"nature": "Pont", "name": "Pont Test"}},
                            {"type": "Feature", "id": "cl.2", "geometry": {"type": "LineString", "coordinates": [[tile.lon - 0.001, tile.lat + 0.0005], [tile.lon + 0.001, tile.lat + 0.0005]]},
                             "properties": {"nature": "Tunnel", "name": "Tunnel Test"}},
                            {"type": "Feature", "id": "cl.3", "geometry": {"type": "LineString", "coordinates": [[tile.lon - 0.001, tile.lat], [tile.lon + 0.001, tile.lat]]},
                             "properties": {"nature": "Mur"}},
                        ]}
                    if tn == "BDTOPO_V3:troncon_de_route":
                        return {"features": [
                            {"type": "Feature", "id": "r.1", "geometry": {"type": "LineString", "coordinates": [[tile.lon - 0.001, tile.lat], [tile.lon + 0.001, tile.lat]]},
                             "properties": {"nature": "Route à 1 chaussée", "position_par_rapport_au_sol": "1"}},
                            {"type": "Feature", "id": "r.2", "geometry": {"type": "LineString", "coordinates": [[tile.lon - 0.001, tile.lat + 0.0003], [tile.lon + 0.001, tile.lat + 0.0003]]},
                             "properties": {"nature": "Route à 1 chaussée", "position_par_rapport_au_sol": "-1"}},
                        ]}
                    if tn == "BDTOPO_V3:troncon_de_voie_ferree":
                        return {"features": [
                            {"type": "Feature", "id": "f.1", "geometry": {"type": "LineString", "coordinates": [[tile.lon - 0.001, tile.lat], [tile.lon + 0.001, tile.lat]]},
                             "properties": {"position_par_rapport_au_sol": "-1"}},
                        ]}
                    return {"features": []}

            open_remote.ign(tile, _Net())
            self.assertTrue(any(r.get("bridge") and r.get("roadName") == "Pont Test" for r in tile.roads))
            self.assertTrue(any(r.get("tunnel") and r.get("roadName") == "Tunnel Test" for r in tile.roads))
            self.assertTrue(any(r.get("bridge") and r.get("segId") == "ign-topo:r.1" for r in tile.roads))
            self.assertTrue(any(r.get("tunnel") and r.get("segId") == "ign-topo:r.2" for r in tile.roads))
            self.assertTrue(any(f.get("properties", {}).get("tunnel") == "yes" for f in tile.features if f.get("properties", {}).get("railway")))

            # Verify WFS resumes from saved startIndex cursor
            cursor = tile.checkpoint("wfs", "BDTOPO_V3:batiment")
            tile.progress[cursor] = 1500
            seen = []
            class _NetResume:
                def source_exhausted(self): return False
                def json(self, url, params=None, limit=0):
                    seen.append(params["startIndex"])
                    return {"features": []}
            list(open_remote.wfs(tile, _NetResume(), "BDTOPO_V3:batiment"))
            self.assertEqual(seen, [1500])
            self.assertNotIn(cursor, tile.progress)

    def test_zoomstack_delegates_oversized_archive(self):
        with tempfile.TemporaryDirectory() as tmp:
            tile = Tile(tmp, 8185, 5447, 51.5074, -0.1278, seconds=30, offline=False)
            tile.begin("zoomstack", 2, 2026)

            class _Net:
                def json(self, url, params=None, limit=0):
                    return [
                        {"format": "GeoPackage", "size": 4317333511, "url": "https://api.os.uk/downloads/v1/products/OpenZoomstack/downloads?area=GB&format=GeoPackage&redirect"},
                        {"format": "Vector Tiles", "subformat": "(MBTiles)", "size": 2860400640, "url": "https://api.os.uk/downloads/v1/products/OpenZoomstack/downloads?area=GB&format=Vector+Tiles&redirect"},
                    ]
                def take(self, *args, **kwargs):
                    raise AssertionError("Should not attempt GB-scale national download")

            with self.assertRaises(open_remote.OversizedArchiveError):
                open_remote.zoomstack(tile, _Net())

    def test_plateau_skips_redundant_fallback_and_prioritizes_municipal(self):
        with tempfile.TemporaryDirectory() as tmp:
            tile = Tile(tmp, 14544, 6454, 35.65, 139.58, seconds=30, offline=False)
            tile.begin("plateau", 3, 2025)
            requested = []

            class _Net:
                ceiling = 120 << 20
                def json(self, url, limit=0):
                    if "citygml/" in url:
                        return [{"cityCode": "13101", "year": 2025, "files": {"bldg": []}}]
                    if "plateau-datasets" in url:
                        return {"datasets": [
                            {"type_en": "bldg", "city_code": "13101", "format": "3D Tiles", "lod": "3", "year": 2025, "texture": True,
                             "url": "https://assets.cms.plateau.reearth.io/test/bldg-lod3/tileset.json"},
                        ]}
                    return {}

            with patch.object(open_plateau, "tileset", side_effect=lambda t, u, n, r, l, lim: requested.append((u, l, lim))):
                open_plateau.acquire(tile, _Net(), open_remote.attempt)
            urls = [u for u, _, _ in requested]
            self.assertEqual(urls[0], "https://assets.cms.plateau.reearth.io/test/bldg-lod3/tileset.json")
            self.assertFalse(any("all-bldg-lod3-latest" in u or "all-bldg-lod2-latest" in u or "all-bldg-lod1-latest" in u for u in urls))
            self.assertEqual(requested[0][2], 18)

    def test_gml_fast_bbox_skips_far_buildings(self):
        with tempfile.TemporaryDirectory() as tmp:
            tile = Tile(tmp, 4824, 6160, 40.71, -74.00, seconds=30, offline=True)
            tile.begin("nyc", 2, 2024)
            bx0, by0, bx1, by1 = transform_bounds("EPSG:4326", "EPSG:2263", *tile.bounds, densify_pts=9)
            far_xml = _make_nyc_citygml(bx0 + 50000.0, by0 + 50000.0, 40.0)
            open_models.gml(tile, io.BytesIO(far_xml), {"role": "buildings", "lod": 2, "crs": "EPSG:2263", "scaleZ": 0.3048006096})
            self.assertEqual(len(tile.buildings), 0)
            near_xml = _make_nyc_citygml((bx0 + bx1) * 0.5 - 20, (by0 + by1) * 0.5 - 20, 40.0)
            open_models.gml(tile, io.BytesIO(near_xml), {"role": "buildings", "lod": 2, "crs": "EPSG:2263", "scaleZ": 0.3048006096})
            self.assertEqual(len(tile.buildings), 1)


if __name__ == "__main__":
    unittest.main(verbosity=2)
