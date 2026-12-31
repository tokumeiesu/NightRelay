# 0.3.83: photo / geometry evidence in the live renderer

- The canonical photo frame can be read from a checked disk cache without waiting for other network workers. Composite jobs do not cancel on their own photo publication. A different photo identity still invalidates a stale render result; source height/RPC/survey changes still invalidate the scene.
- A nearby database entry is not evidence of wall/roof coverage in an entire 2–3 km parent tile. Check gaps against existing measured and known volumes in the actual patch, then consider eligible footprint or photo evidence in those gaps. Source-supported measurements take priority. Photo/outline-only volumes are visual and have no additional collision.
- Rectilinear roof outlines with four or more consistent contrasted edges may sample a shifted orthophoto. Each translation is ≤4 m and source/identity bound. This does not move the building or change its height, does not sample a neighboring roof, and cannot override reliable surveyed or RPC textures. No new wall photography is implied.
- For contrast without a full unlit fake, a small source-color fraction on photo-bound materials avoids re-lighting all of the photograph; it fades to zero at night. Give the camera's active building patch dynamic shadows on frame budgets that support it. Surrounding patches remain unchanged. Real hardware GPU impact is unverified.
- Diagnostic HUD shows the actual game version and camera patch's original reconstruction count, estimated-height class, shaped roofs, roof image alignments, and accepted wall images. Terrain displays its own active image state. Zero wall images means no approved registered or RPC wall photo was applied; estimated texture is not counted.

## Same-place acceptance

1. Apply the exact-base 0.3.82 → 0.3.83 ZIP in Manager and build/launch Win64 again. Do not compare screenshots from an older executable.
2. Warp to 32.84280,129.83555 and wait for the local patch evidence to finish loading. Compare the same heading, time and vantage (map overhead, oblique, street). The streets/roof outlines should be in the same place; camera-local colour, eaves, shadows and photo IDs are separately inspectable.
3. Where data do not exist, the fix cannot create measured wall photos or heights. Inspect confirmed vs estimated evidence rather than relying on the city-wide count. No Google Earth screenshots are used as input.
4. The CPU fixture validates image and mesh math and workers. It is not a Windows UE screen capture. Portable test commands: `node test-patch-coverage.mjs`, `python -B test-ortho-roof-registration.py`, `g++ -std=c++17 test-roof-display-policy.cpp -o /tmp/nr-roof && /tmp/nr-roof`.
