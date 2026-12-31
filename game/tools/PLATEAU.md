# PLATEAU runtime volumes (0.3.65)

Regional scene workers request the official PLATEAU LOD1 catalog, filter by the
active XYZ tile, and decode up to 48 intersecting leaf files off the game thread.
https://api.plateauview.mlit.go.jp/datacatalog/3dtiles/all-bldg-lod1-latest/tileset.json

Supported layout: REPLACE b3dm, glTF Y-up CESIUM_RTC, Draco, one untransformed
mesh node, gml_id and bldg:measuredHeight JSON columns. Holes, multi-polygons
and unsupported transforms are omitted. Neither wall photography nor roof shape
is inferred. Relative height is added to the resident DEM. GSI photo tiles are
sampled in the corresponding XYZ coordinates, independent of terrain datum.
Derived cache: Data/World/plateau-v1, SHA-256 checked. Initial warp reads cache
only. Scene enrichment fills the cache for later frames and repeat visits.
NIGHTRELAY_GEO_PYTHON requires numpy, shapely 2 and DracoPy 2.2.0.
Partial coverage is possible; the network deadline is 55 seconds. Partial caches
become eligible for refresh after one hour on a subsequent scene request.
Run node game/tools/test-plateau.mjs to test source precedence and roof linkage.

### Progressive source handoff (0.3.78)

The current regional scene can publish verified cached footprints or the first
available height-bearing source before transport sidecar generation and the
complete PLATEAU response. Overture building and road queries are independent;
a SHA-256 checked building-only cache is never treated as a ready road graph.
Only the relevant z14 section's composite patches are invalidated when evidence
changes. Stronger PLATEAU/registered geometry remains authoritative.

For timing, compare the first source and first composite building after the same
warp, and separate an empty cache from a repeated visit. The staged mock-provider
test measures early delivery and file reuse, not real network latency or Unreal
rendering delay. The logs publish vector, imagery, analysis and cache-hit stages.

### Optical fallback when source heights are absent

Only checked high-resolution imagery is used, from the existing authorized XYZ
path (e.g. [GSI aerial imagery](https://maps.gsi.go.jp/development/ichiran.html)).
At most 48 shallow visual hypotheses are accepted per z17 patch. A mapped
footprint must agree with the image; new outlines also require multiple sharp
edges, adjacent shadow, contextual road data and clearance from water and
existing features. The conservative height heuristic is not elevation evidence.
No colliders, procedural occupation or surveyed-wall attribution are emitted.
This inference does not modify existing source geometry or put aerial roof
pixels onto walls. Sample material grain and opening/balcony detail on
unobserved walls are explicitly modelled. A single optical image cannot reveal
a hidden wall or guarantee the actual height of a building.

Fixtures: test-aerial-roofs.py, test-aerial-composite.mjs, test-scene-progress.mjs
and test-scene-378.cpp. No new external analysis dependency is required.
