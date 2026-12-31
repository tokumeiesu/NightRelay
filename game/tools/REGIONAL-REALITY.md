# 0.3.16 — Regional reality data

## Automatic NC releases
- FABDEM V1-2: https://data.bris.ac.uk/datasets/s5hqmjcdj8yo2ibzi9b4ew3sn/ (CC BY-NC-SA 4.0). HTTP 206 required; no full ZIP retrieval if a server ignores Range. ZIP central directory and only needed 1° GeoTIFF members, CRC and CRS validation. Limit 96 MiB per remote ZIP reader, per-worker deadline 40 s, process timeout 55 s. Still requires coverage of the entire 3×3 active window. Server support and official bytes not tested here.
- GBA Part II: https://huggingface.co/datasets/zhu-xlab/GBA.LoD1 (CC BY-NC 4.0, https://github.com/zhu-xlab/GlobalBuildingAtlas). Use `representative/lod1.geojson` (WGS84), `properties.tile`, Polygon/ and LoD1/ matching releases. HEAD size required, combined cap 128 MiB by default, optionally NIGHTRELAY_GBA_MAX_MIB (1–2048). Many 5° regions exceed this and fall back to Overture; do not harvest the interactive WFS. The previous manual import remains available. Height is ML-derived, not surveyed. Separate ODbL polygons are not fused here. Downloads and conversion are executed by separate worker; existing region remains visible while pending. Retry markers: 1 h per center tile, large GBA region 24 h. Local cached originals remain under noncommercial. Source-code ZIP does not contain datasets.
- Existing NC switch remains; NIGHTRELAY_NC_AUTO=0 disables automatic release fetching only. Users must comply with upstream terms. Network traffic is not free of all provider limits.

## Additional model sources
- 3DBAG LoD1.2 (Amsterdam trial, geometry not photomesh), https://data.3dbag.nl/v20250903/cesium3dtiles/lod12/tileset.json ; 3DBAG by TU Delft 3D geoinformation and 3DGI, CC BY 4.0, https://docs.3dbag.nl/en/copyright/ . Rectangular selection hint, not full surveyed coverage. Cesium runtime not tested.
- Lyon 2023 photomesh: https://www.data.gouv.fr/datasets/photomaillage-3d-de-la-metropole-de-lyon (Open Licence 2.0). Candidate, not enabled; verify binary glTF version compatibility before use.
- Strasbourg: https://data.strasbourg.eu/explore/dataset/pm3d_2022/information/ (requires logos and credits). Candidate; not enabled until attribution fulfilled.
- Hong Kong: https://portal.csdi.gov.hk/csdi-webpage/apidoc/3d-visualisation-map-api (free key required, no reuse of example key); photo-realistic data separate https://data.gov.hk/en-data/dataset/hk-pland-pland1-3d-photo-realistic-model . Candidate, not enabled.
- Hamburg: https://suche.transparenz.hamburg.de/dataset/3d-mesh-hamburg3 (Datenlizenz Deutschland Namensnennung 2.0; large archive; direct streaming not verified).

## Local repair tool
`python game/tools/mesh-patch.py input.json [auto|cpu|cuda]`. Input: vertices [[east,north,up],...] in local ENU metres; triangles [[index,index,index],...]; queries [{x,y,spacing,reference,road,protected},...]. Independent reference must use the same vertical datum, and road/protection classification must be supplied by caller. Outputs separate collision-only fan for a small hole; does not change source. CPU NumPy and optional CuPy CUDA batched ray intersection (no GPU package auto-install; on auto, falls back to CPU). No direct Cesium decoded mesh access or engine integration yet; no claim of CUDA execution or performance. Do not use this candidate patch as a proven surface: four supporting rays do not certify the entire region. Need denser validation and collision cook before gameplay.

## Tests
`python game/tools/test-nc-fetch.py` synthetic HTTP Range/real GeoTIFF, `python game/tools/test-mesh-patch.py` CPU triangles, `g++ -std=c++17 game/tools/test-photo-clip.cpp ...` area conservation and UV. UE, official network, CUDA not tested.
