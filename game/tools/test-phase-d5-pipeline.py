"""Unit tests for Phase D.5 lightweight prefetch, NRPatch rules, and quality presets."""
from __future__ import annotations
import io
import json
import os
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path
from unittest.mock import patch

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
OE_LIBS = Path(os.environ.get("NIGHTRELAY_OPEN_LIBS") or Path.home() / "Documents/NightRelay/SDK/OpenEarth479/python")
if OE_LIBS.is_dir():
    sys.path.insert(0, str(OE_LIBS))

import open_models
import open_patch
import open_prefetch
from open_tile import Tile


def _make_textured_glb(size: int = 1024) -> bytes:
    verts = np.array([[0, 0, 0], [8, 0, 0], [8, 12, 0], [0, 12, 0], [0, 0, 8], [8, 0, 8]], dtype="<f4")
    idx = np.array([0, 1, 2, 0, 2, 3, 0, 4, 5, 0, 5, 1], dtype="<u2")
    uv = np.array([[0, 0], [1, 0], [1, 1], [0, 1], [0, 0.5], [1, 0.5]], dtype="<f4")
    rng = np.random.default_rng(7)
    arr = rng.integers(0, 255, size=(size, size, 3), dtype=np.uint8)
    img_buf = io.BytesIO()
    Image.fromarray(arr).save(img_buf, format="PNG")
    img_bytes = img_buf.getvalue()

    buf = bytearray()
    bvs = []
    def push(raw: bytes, target: int | None = None) -> int:
        while len(buf) % 4:
            buf.append(0)
        off = len(buf)
        buf.extend(raw)
        bv = {"buffer": 0, "byteOffset": off, "byteLength": len(raw)}
        if target:
            bv["target"] = target
        bvs.append(bv)
        return len(bvs) - 1

    bv_pos = push(verts.tobytes(), 34962)
    bv_idx = push(idx.tobytes(), 34963)
    bv_uv = push(uv.tobytes(), 34962)
    bv_img = push(img_bytes)
    doc = {
        "asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "TEXCOORD_0": 2}, "indices": 1, "material": 0}]}],
        "materials": [{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}],
        "textures": [{"source": 0}], "images": [{"bufferView": 3, "mimeType": "image/png"}],
        "buffers": [{"byteLength": len(buf)}], "bufferViews": bvs,
        "accessors": [
            {"bufferView": bv_pos, "componentType": 5126, "count": 6, "type": "VEC3", "min": verts.min(0).tolist(), "max": verts.max(0).tolist()},
            {"bufferView": bv_idx, "componentType": 5123, "count": 12, "type": "SCALAR"},
            {"bufferView": bv_uv, "componentType": 5126, "count": 6, "type": "VEC2"},
        ],
    }
    js = json.dumps(doc, separators=(",", ":")).encode("utf-8")
    while len(js) % 4:
        js += b" "
    while len(buf) % 4:
        buf.append(0)
    total = 12 + 8 + len(js) + 8 + len(buf)
    return struct.pack("<4sII", b"glTF", 2, total) + struct.pack("<I4s", len(js), b"JSON") + js + struct.pack("<I4s", len(buf), b"BIN\0") + bytes(buf)


class PhaseD5PipelineTests(unittest.TestCase):
    def test_patch_rules_exclude_override_altitude_and_road_flags(self):
        with tempfile.TemporaryDirectory() as tmp:
            tile = Tile(tmp, 14544, 6454, 35.65, 139.58, seconds=30, offline=True)
            tile.folder.mkdir(parents=True, exist_ok=True)
            rules_path = tile.folder / "nr-patch-rules.json"
            rules_path.write_text(json.dumps({
                "schema": 1,
                "revision": "test-rev",
                "disableSources": ["srtm"],
                "excludeIds": ["plateau:bad1"],
                "excludeBoxes": [],
                "heightOverrides": {"plateau:fix1": 42.5},
                "altitudeOffsets": {"plateau": 3.0},
                "roadFlags": {"osm:r1": {"bridge": True, "width": 14.0}},
            }), encoding="utf-8")
            rules = open_patch.load_rules(tile.folder)
            self.assertIn("srtm", rules["disableSources"])
            data = {
                "buildings": [
                    {"id": "plateau:bad1", "openSource": "plateau", "ring": [[0, 0], [1, 0], [1, 1]], "openAltitude": 10.0},
                    {"id": "plateau:fix1", "openSource": "plateau", "ring": [[0, 0], [2, 0], [2, 2]], "height": 10.0, "openAltitude": 5.0},
                ],
                "roads": [{"segId": "osm:r1", "width": 6.0}],
                "assets": [],
            }
            stats = open_patch.apply_rules(tile, data, rules)
            self.assertEqual(stats["excluded"], 1)
            self.assertEqual(stats["heights"], 1)
            self.assertEqual(stats["altitudes"], 1)
            self.assertEqual(stats["roads"], 1)
            self.assertEqual(len(data["buildings"]), 1)
            self.assertEqual(data["buildings"][0]["height"], 42.5)
            self.assertEqual(data["buildings"][0]["openAltitude"], 8.0)
            self.assertTrue(data["roads"][0]["bridge"])
            self.assertEqual(data["roads"][0]["width"], 14.0)
            self.assertIn("patchRevision", data)

    def test_quality_presets_lite_medium_high(self):
        raw_glb = _make_textured_glb(1024)
        sizes = {}
        for q in ("lite", "medium", "high"):
            with tempfile.TemporaryDirectory() as tmp, patch.dict(os.environ, {"NIGHTRELAY_QUALITY": q}):
                tile = Tile(tmp, 14544, 6454, 35.65, 139.58, seconds=30, offline=True)
                tile.begin("plateau", 3, 2025)
                open_models.glb(tile, raw_glb, "qtest", "buildings", 3, opts={"crs": "local"})
                if q == "lite":
                    self.assertEqual(len(tile.textures), 0)
                    for blob in tile.meshes.values():
                        self.assertNotEqual(blob[:4], b"NRB2")
                else:
                    self.assertEqual(len(tile.textures), 1)
                    jpg = next(iter(tile.textures.values()))
                    im = Image.open(io.BytesIO(jpg))
                    self.assertLessEqual(max(im.size), 512 if q == "medium" else 1024)
                    sizes[q] = len(jpg)
        self.assertLess(sizes["medium"], sizes["high"])

    def test_prefetch_estimate_evict_raw_and_pause_resume(self):
        with tempfile.TemporaryDirectory() as tmp:
            world = Path(tmp) / "World"
            oe = world / "open-earth-v1"
            dl = oe / "downloads" / "plateau"
            dl.mkdir(parents=True)
            raw_file = dl / "tile1.b3dm"
            raw_file.write_bytes(b"b" * 2048)
            raw_file.with_name("tile1.b3dm.entity").write_text(
                json.dumps({"length": 2048, "checked": 100, "etag": '"t1"', "modified": ""}), encoding="utf-8"
            )
            # Active claim protects raw file
            claimed = dl / "active.b3dm"
            claimed.write_bytes(b"a" * 512)
            claimed.with_name("active.b3dm.claim").write_text("owner", encoding="ascii")
            # Spatial zipindex is preserved
            zidx = oe / "downloads" / "nyc" / "abc.zipindex.json"
            zidx.parent.mkdir(parents=True)
            zidx.write_text("{}", encoding="utf-8")

            est_evict = open_prefetch.estimate_selection(["jp-tokyo", "de-berlin"], "medium", False, world=world)
            est_keep = open_prefetch.estimate_selection(["jp-tokyo", "de-berlin"], "medium", True, world=world)
            self.assertLess(est_evict["finalKeptMB"], est_keep["finalKeptMB"])
            self.assertEqual(est_evict["tileCount"], 18)

            ev = open_prefetch.evict_raw_after_batch(oe, dry_run=False)
            self.assertEqual(ev["evictedFiles"], 1)
            self.assertFalse(raw_file.exists())
            self.assertTrue(claimed.exists())
            self.assertTrue(zidx.exists())
            ledger = json.loads((oe / "downloads" / ".evicted-index.json").read_bytes())
            self.assertEqual(ledger["plateau/tile1.b3dm"]["etag"], '"t1"')

            # Stop file causes clean cooperative pause without running any subprocess
            stop = Path(tmp) / "batch.stop"
            stop.write_text("1", encoding="ascii")
            with patch.object(open_prefetch, "_run_tile", side_effect=AssertionError("Should not run when stopped")):
                rc = open_prefetch.run_fetch(world, ["jp-tokyo"], "medium", False, stop_file=stop)
            self.assertEqual(rc, 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
