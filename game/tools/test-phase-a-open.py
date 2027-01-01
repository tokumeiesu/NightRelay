"""Regression tests for Phase A OpenEarth fixes:
- osmium PBF C++ KeyFilter, zero [WinError 32], zero leaked tmp* dirs, resumable cursor
- stale tmp* / tmp-osmium/* sweeping
- per-source HTTP hit budgets in Anonymous (Tier 1 cannot starve Tier 2-4)
- OversizedArchiveError distinct from transient ValueError
"""
from __future__ import annotations
import importlib.util
import os
import sys
import tempfile
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
OE_LIBS = Path(os.environ.get("NIGHTRELAY_OPEN_LIBS") or Path.home() / "Documents/NightRelay/SDK/OpenEarth479/python")
if OE_LIBS.is_dir():
    sys.path.insert(0, str(OE_LIBS))

import open_import
import open_remote
from open_tile import Tile

KANTO_PBF = Path.home() / "Documents/NightRelay/Data/World/open-earth-v1/downloads/osm/d6641626ba94429d7a98f1c0281cdfbf9cea9c3f6871409f26f43eac2fd7f433.pbf"


class PhaseAOpenTests(unittest.TestCase):
    def test_per_source_hit_budget_isolation(self):
        with tempfile.TemporaryDirectory() as tmp:
            tile = Tile(tmp, 14544, 6453, 35.65, 139.58, seconds=30, offline=False)
            net = open_remote.Anonymous(tile, 10 << 20)
            tile.begin("plateau")
            net.hits = open_remote.Anonymous.SOURCE_HIT_LIMIT
            self.assertTrue(net.source_exhausted())
            # Another source still has its own budget
            tile.begin("copernicus")
            self.assertFalse(net.source_exhausted())
            net.hits += 1
            self.assertEqual(net.source_hits["copernicus"], 1)
            self.assertEqual(net.hits, open_remote.Anonymous.SOURCE_HIT_LIMIT + 1)
            # Global ceiling stops all sources
            net.hits = open_remote.Anonymous.GLOBAL_HIT_LIMIT
            self.assertTrue(net.source_exhausted())

    def test_oversized_archive_error_type(self):
        err = open_remote.OversizedArchiveError("too large")
        self.assertIsInstance(err, ValueError)
        self.assertEqual(type(err).__name__, "OversizedArchiveError")

    def test_sweep_stale_osmium_dirs(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            old_legacy = root / "tmpold123"
            fresh_legacy = root / "tmpfresh123"
            old_new = root / "tmp-osmium" / "oldjob"
            fresh_new = root / "tmp-osmium" / "freshjob"
            for d in (old_legacy, fresh_legacy, old_new, fresh_new):
                d.mkdir(parents=True)
                (d / "nodes.idx").write_bytes(b"123")
            ancient = time.time() - 7200
            os.utime(old_legacy, (ancient, ancient))
            os.utime(old_new, (ancient, ancient))
            open_import.sweep_stale_osmium_dirs(root, max_age_s=3600)
            self.assertFalse(old_legacy.exists())
            self.assertFalse(old_new.exists())
            self.assertTrue(fresh_legacy.exists())
            self.assertTrue(fresh_new.exists())
            self.assertTrue((root / "tmp-osmium").exists())

    @unittest.skipUnless(KANTO_PBF.is_file() and importlib.util.find_spec("osmium"), "Kanto PBF or osmium unavailable")
    def test_pbf_no_winerror32_and_resumes_cursor(self):
        with tempfile.TemporaryDirectory() as tmp:
            # Run 1: short deadline triggers resumable exit without WinError 32 or tmp* leak
            tile = Tile(tmp, 14544, 6453, 35.65, 139.58, seconds=3.0, offline=True)
            tile.folder.mkdir(parents=True, exist_ok=True)
            tile.reader_id = "test-pbf"
            tile.begin("osm")
            open_import.pbf(tile, KANTO_PBF, {})
            leaked = list(tile.folder.glob("tmp*"))
            self.assertEqual(leaked, [], f"Leaked temp dirs: {leaked}")
            key = tile.cursor("pbf-item")
            pos = tile.resume(key)
            self.assertTrue(tile.incomplete or pos == 0)
            # If interrupted before end, cursor must have advanced (> 0)
            if tile.incomplete:
                self.assertGreater(pos, 0, "Expected resumable cursor > 0 on timeout")


if __name__ == "__main__":
    unittest.main(verbosity=2)
