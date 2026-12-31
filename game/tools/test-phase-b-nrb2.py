"""Unit tests for Phase B NRB2 textured meshes, multi-texture splitting,
NRB1 backward compatibility, and open-earth.mjs attachModels magic detection.
"""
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

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
OE_LIBS = Path(os.environ.get("NIGHTRELAY_OPEN_LIBS") or Path.home() / "Documents/NightRelay/SDK/OpenEarth479/python")
if OE_LIBS.is_dir():
    sys.path.insert(0, str(OE_LIBS))

import open_models
from open_tile import Tile, payload, payload_v2


def make_test_glb(textures_rgb: list[tuple[int, int, int]] | None = None) -> bytes:
    """Build a minimal valid GLB with 1 or 2 quad primitives (optionally textured)."""
    buf = bytearray()
    buffer_views = []
    accessors = []
    materials = []
    textures = []
    images = []
    primitives = []

    def push(raw: bytes, target: int | None = None) -> int:
        while len(buf) % 4:
            buf.append(0)
        off = len(buf)
        buf.extend(raw)
        bv = {"buffer": 0, "byteOffset": off, "byteLength": len(raw)}
        if target is not None:
            bv["target"] = target
        buffer_views.append(bv)
        return len(buffer_views) - 1

    count = len(textures_rgb) if textures_rgb else 1
    for i in range(count):
        x0 = 0.0
        z_off = float(i * 8.0)
        verts = np.array([
            [x0, 0.0, z_off],
            [x0 + 8.0, 0.0, z_off],
            [x0 + 8.0, 12.0, z_off],
            [x0, 12.0, z_off],
            [x0, 0.0, z_off + 8.0],
            [x0 + 8.0, 0.0, z_off + 8.0],
        ], dtype="<f4")
        indices = np.array([0, 1, 2, 0, 2, 3, 0, 4, 5, 0, 5, 1], dtype="<u2")
        bv_pos = push(verts.tobytes(), 34962)
        bv_idx = push(indices.tobytes(), 34963)
        acc_pos = len(accessors)
        accessors.append({
            "bufferView": bv_pos, "componentType": 5126, "count": len(verts), "type": "VEC3",
            "min": verts.min(0).tolist(), "max": verts.max(0).tolist(),
        })
        acc_idx = len(accessors)
        accessors.append({"bufferView": bv_idx, "componentType": 5123, "count": len(indices), "type": "SCALAR"})
        prim = {"attributes": {"POSITION": acc_pos}, "indices": acc_idx}

        if textures_rgb:
            uvs = np.array([[0, 0], [1, 0], [1, 1], [0, 1], [0, 0.5], [1, 0.5]], dtype="<f4")
            bv_uv = push(uvs.tobytes(), 34962)
            acc_uv = len(accessors)
            accessors.append({"bufferView": bv_uv, "componentType": 5126, "count": len(uvs), "type": "VEC2"})
            prim["attributes"]["TEXCOORD_0"] = acc_uv
            img = Image.new("RGB", (16, 16), textures_rgb[i])
            jb = io.BytesIO()
            img.save(jb, format="PNG")
            bv_img = push(jb.getvalue())
            img_idx = len(images)
            images.append({"bufferView": bv_img, "mimeType": "image/png"})
            tex_idx = len(textures)
            textures.append({"source": img_idx})
            mat_idx = len(materials)
            materials.append({"pbrMetallicRoughness": {"baseColorTexture": {"index": tex_idx}}})
            prim["material"] = mat_idx

        primitives.append(prim)

    doc = {
        "asset": {"version": "2.0"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": primitives}],
        "buffers": [{"byteLength": len(buf)}],
        "bufferViews": buffer_views,
        "accessors": accessors,
    }
    if materials:
        doc["materials"] = materials
        doc["textures"] = textures
        doc["images"] = images

    js = json.dumps(doc, separators=(",", ":")).encode("utf-8")
    while len(js) % 4:
        js += b" "
    while len(buf) % 4:
        buf.append(0)
    total = 12 + 8 + len(js) + 8 + len(buf)
    return (
        struct.pack("<4sII", b"glTF", 2, total)
        + struct.pack("<I4s", len(js), b"JSON") + js
        + struct.pack("<I4s", len(buf), b"BIN\0") + bytes(buf)
    )


class PhaseBNRB2Tests(unittest.TestCase):
    def test_nrb2_binary_layout_matches_cpp_parser(self):
        v = np.array([[0, 0, 0], [10, 0, 0], [0, 0, 10]], dtype="f8")
        t = np.array([[0, 1, 2]], dtype="u4")
        uv = np.array([[0.0, 1.0], [1.5, 1.0], [0.0, -0.25]], dtype="f4")
        col = np.array([[200, 100, 50]], dtype="u1")
        tex_hash = "a" * 64
        blob = payload_v2(v, t, np.array([0.0, 0.0]), 0.0, col, uv, tex_hash)
        self.assertIsNotNone(blob)
        magic, geo_size, comp_size = struct.unpack_from("<4sII", blob, 0)
        self.assertEqual(magic, b"NRB2")
        self.assertEqual(comp_size, len(blob) - 12)
        raw = zlib.decompress(blob[12:])
        self.assertEqual(len(raw), geo_size)
        gmagic, nv, nt, has_tex, _, hbytes = struct.unpack_from("<4sIIB3s64s", raw, 0)
        self.assertEqual(gmagic, b"NRG2")
        self.assertEqual((nv, nt, has_tex), (3, 1, 1))
        self.assertEqual(hbytes.decode("ascii"), tex_hash)
        self.assertEqual(geo_size, 80 + nv * 12 + nv * 8 + nt * 15)
        parsed_uv = np.frombuffer(raw, dtype="<f4", count=nv * 2, offset=80 + nv * 12).reshape(nv, 2)
        np.testing.assert_allclose(parsed_uv, uv)

    def test_untextured_glb_stays_nrb1(self):
        with tempfile.TemporaryDirectory() as tmp:
            tile = Tile(tmp, 14544, 6453, 35.65, 139.58, seconds=30, offline=True)
            tile.begin("plateau", 2, 2025)
            open_models.glb(tile, make_test_glb(None), "untex", "buildings", 2, opts={"crs": "local"})
            self.assertEqual(len(tile.textures), 0)
            self.assertGreaterEqual(len(tile.meshes), 1)
            for blob in tile.meshes.values():
                self.assertNotEqual(blob[:4], b"NRB2")
                raw_size = struct.unpack_from("<I", blob, 0)[0]
                self.assertEqual(zlib.decompress(blob[4:])[:4], b"NRB1")
                self.assertEqual(len(zlib.decompress(blob[4:])), raw_size)

    def test_multi_texture_glb_emits_nrb2_fragments_and_shared_jpegs(self):
        with tempfile.TemporaryDirectory() as tmp:
            tile = Tile(tmp, 14544, 6453, 35.65, 139.58, seconds=30, offline=True)
            tile.begin("plateau", 3, 2025)
            open_models.glb(tile, make_test_glb([(220, 40, 40), (40, 120, 220)]), "tex2", "buildings", 3, opts={"crs": "local"})
            self.assertEqual(len(tile.textures), 2)
            self.assertEqual(len(tile.buildings), 1)
            b = tile.buildings[0]
            self.assertIn("openShape", b)
            self.assertIn("openFragments", b)
            self.assertEqual(len(b["openFragments"]), 1)
            self.assertIn("openPacket", b)
            all_hashes = [b["openShape"], *b["openFragments"]]
            seen_tex = set()
            for h in all_hashes:
                blob = tile.meshes[h]
                self.assertEqual(blob[:4], b"NRB2")
                raw = zlib.decompress(blob[12:])
                _, _, _, has_tex, _, th = struct.unpack_from("<4sIIB3s64s", raw, 0)
                self.assertEqual(has_tex, 1)
                hex_id = th.decode("ascii")
                self.assertIn(hex_id, tile.textures)
                self.assertEqual(tile.textures[hex_id][:2], b"\xff\xd8")
                seen_tex.add(hex_id)
            self.assertEqual(len(seen_tex), 2)
            tile.flush_pending()
            for hex_id in seen_tex:
                self.assertTrue((tile.folder / "models" / "tex" / hex_id[:2] / f"{hex_id}.jpg").is_file())


if __name__ == "__main__":
    unittest.main(verbosity=2)
