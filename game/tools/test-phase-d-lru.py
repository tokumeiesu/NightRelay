"""Unit tests for Phase D LRU cache manager and open_cache LRU recency bump."""
from __future__ import annotations
import json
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

import open_cache
import open_lru


class PhaseDLRUTests(unittest.TestCase):
    def _make_item(self, folder: Path, name: str, size: int, mtime: float, checked: int | None = None) -> Path:
        folder.mkdir(parents=True, exist_ok=True)
        p = folder / name
        p.write_bytes(b"x" * size)
        os.utime(p, (mtime, mtime))
        if checked is not None:
            ent = p.with_name(name + ".entity")
            ent.write_bytes(json.dumps({"length": size, "checked": checked, "etag": "", "modified": ""}).encode())
            os.utime(ent, (mtime, mtime))
        return p

    def test_evicts_oldest_by_entity_checked_and_protects_recent_and_claims(self):
        with tempfile.TemporaryDirectory() as tmp:
            oe = Path(tmp) / "open-earth-v1"
            dl = oe / "downloads"
            now = time.time()
            # Protected directories must never be touched
            imp = oe / "imports" / "plateau" / "keep.gml"
            imp.parent.mkdir(parents=True)
            imp.write_bytes(b"keep")
            mdl = oe / "models" / "aa" / "keep.nrb"
            mdl.parent.mkdir(parents=True)
            mdl.write_bytes(b"keep")

            # Oldest by mtime, BUT recently accessed (entity.checked = now - 30) -> protected
            f_recent = self._make_item(dl / "plateau", "recent.b3dm", 400, now - 9000, checked=int(now - 30))
            # Claimed file -> protected even though ancient
            f_claimed = self._make_item(dl / "plateau", "claimed.b3dm", 400, now - 9000, checked=int(now - 9000))
            f_claimed.with_name("claimed.b3dm.claim").write_text("owner", encoding="ascii")
            # Evictable old files
            f_oldest = self._make_item(dl / "plateau", "oldest.b3dm", 400, now - 8000, checked=int(now - 8000))
            f_mid = self._make_item(dl / "copernicus", "mid.tif", 400, now - 4000, checked=int(now - 4000))
            f_newer = self._make_item(dl / "osm", "newer.pbf", 400, now - 2000, checked=int(now - 2000))

            # Stale pending + absent files
            p_stale = self._make_item(dl / "plateau", "dead.b3dm.pending", 50, now - 8 * 86400)
            p_fresh = self._make_item(dl / "plateau", "live.b3dm.pending", 50, now - 3600)
            a_stale = self._make_item(dl / "open-buildings", "old.csv.gz.absent", 6, now - 15 * 86400)

            # Cap = 1600 bytes -> total=2000 -> low-water = 1360 -> must evict oldest (400) + mid (400) => 1200
            dry = open_lru.prune_downloads(oe, max_bytes=1600, force=True, dry_run=True, now=now)
            self.assertEqual(dry["status"], "dry-run")
            self.assertEqual(dry["evictedFiles"], 2)
            self.assertTrue(f_oldest.exists())

            res = open_lru.prune_downloads(oe, max_bytes=1600, force=True, dry_run=False, now=now)
            self.assertEqual(res["status"], "ok")
            self.assertFalse(f_oldest.exists())
            self.assertFalse(f_oldest.with_name("oldest.b3dm.entity").exists())
            self.assertFalse(f_mid.exists())
            self.assertTrue(f_newer.exists())
            self.assertTrue(f_recent.exists())
            self.assertTrue(f_claimed.exists())
            self.assertFalse(p_stale.exists())
            self.assertTrue(p_fresh.exists())
            self.assertFalse(a_stale.exists())
            self.assertTrue(imp.exists())
            self.assertTrue(mdl.exists())

            # Second call without force is throttled
            res2 = open_lru.prune_downloads(oe, max_bytes=1600, force=False, dry_run=False, now=now + 60)
            self.assertEqual(res2["status"], "throttled")

    def test_open_cache_known_bumps_entity_checked(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "tile.bin"
            p.write_bytes(b"hello")
            old_ts = int(time.time()) - 7200
            open_cache.write(open_cache.side(p), json.dumps({"length": 5, "checked": old_ts, "etag": '"e1"', "modified": ""}).encode())
            usable, fresh = open_cache.known(p, 100, False)
            self.assertEqual((usable, fresh), (True, True))
            updated = open_cache.facts(open_cache.side(p))
            self.assertGreater(int(updated["checked"]), old_ts + 3600)
            self.assertEqual(updated["etag"], '"e1"')


if __name__ == "__main__":
    unittest.main(verbosity=2)
