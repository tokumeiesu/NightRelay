# Noncommercial geographic sources — Night Relay 0.3.15

The game is planned as a free, noncommercial GitHub project. Source-code licensing and geographic dataset licenses are independent. NC data is enabled in this distribution; set `NIGHTRELAY_NONCOMMERCIAL=0` in the launching environment before starting the manager to disable these new providers (restart the game). Do not upload source imagery, raw data, caches or derived databases to the software repository. This switch does not certify every other provider as commercially licensed; review all terms separately. No bulk service harvesting or Google/Bing replacement endpoint interception.

## EOxCloudless 2024 — direct WMTS

- https://cloudless.eox.at/license-non-commercial (CC BY-NC-SA 4.0 for 2024 imagery; EOxCloudless https://cloudless.eox.at by EOX IT Services GmbH (Contains modified Copernicus Sentinel data 2024)).
- https://tiles.maps.eox.at/wmts/1.0.0/WMTSCapabilities.xml
- Web Mercator, max zoom 14, on-demand center tile only, cache neighbors, separate EOX filenames. GSI/external detailed imagery is preferred when available; if EOX fails, use existing Sentinel-2 and NASA fallbacks. Source credit on map and in gameplay; retain visible attribution on screenshots/video. No standalone redistribution or tile service. 2024 layer selected deliberately (known endpoint). Not street-level imagery.

## FABDEM V1-2 — local regional elevation

- https://doi.org/10.5523/bris.s5hqmjcdj8yo2ibzi9b4ew3sn
- https://data.bris.ac.uk/datasets/s5hqmjcdj8yo2ibzi9b4ew3sn/ (official 10-degree bundles and index)
- https://research-information.bris.ac.uk/en/datasets/fabdem-v1-2/ (CC BY-NC-SA 4.0; University of Bristol/Fathom; Copernicus DEM derived). Preserve dataset attribution and license for derived data.
- Store original regional `NxxEyyy-NxxEyyy_FABDEM_V1-2.zip` bundles or the original 1-degree `NxxEyyy_FABDEM_V1-2.tif` files in `Data/World/noncommercial/fabdem/` (S/W also supported). Files are local, not bundled. The game automatically samples only the 65x65 lattice for the requested tiles; if an original ZIP is present only the named member is extracted. Full active 3x3 window must be covered; otherwise use the previous terrain path. No averaging of EGM2008 and another provider's vertical datum in a single window. Cross-region datum continuity and source validation on actual release files remain untested. The 30m class DEM is not a survey of road surfaces.
- Automatic retrieval in 0.3.16 attempts strict HTTP Range extraction of individual degree TIFF members. Full 10-degree ZIP download remains disabled. Rasterio in the existing geodata Python environment reads the DEM.

## GlobalBuildingAtlas — GBA.Polygon Part II + GBA.LoD1 height JSON

- https://github.com/zhu-xlab/GlobalBuildingAtlas (license notice; do NOT use the interactive WFS for automated feature streaming).
- https://huggingface.co/datasets/zhu-xlab/GBA.LoD1 (Part II CC BY-NC 4.0). Use representative tile index to choose needed released files.
- Zhu et al. (2025), Earth System Science Data, https://doi.org/10.5194/essd-17-6647-2025.
- Download corresponding files from `Polygon/` (Part II only) and `LoD1/`. Place them under `Data/World/noncommercial/gba-input/` with the same relative path and stem, e.g. `region.geojson` and `region.json`. Do not put GBA.ODbLPolygon there. The manager detects these pairs on launch, installs Fiona/ijson as needed and creates local SQLite indexes in `noncommercial/gba/`; unchanged inputs are not reindexed. The official source coordinate system is EPSG:3857, and each height is joined using source/id/region keys. Missing height is not invented. Heights are ML-derived estimates, not surveyed elevations. Only simple polygons are supported; interior holes are not flattened. Runtime selects GBA volumes where a tile has usable entries, otherwise keeps existing Overture. GBA coverage can be incomplete; the separate ODbL layer is not merged into the GBA database. 0.3.16 checks the official regional index and downloads a matching pair if both sizes are known and within the configured budget; large regions still fall back.
- Existing aerial photo roof projection is used when imagery is available; unknown side textures remain neutral. No regional style or fabricated windows/roofs. Source data and NC databases are excluded from version ZIP/handoff because they live under `Data/World` outside managed code. Distribution of derived data requires its own license assessment.

## Verification

`node game/tools/test-nc-data.mjs` — mocked WMTS, cache, NC switch, GBA provenance, full-window DEM and partial failure.
`python game/tools/test-nc-data.py` — synthetic but real GeoTIFF / ZIP and Fiona EPSG:3857 / SQLite join. Requires Rasterio and Fiona.
Actual external service responses, release files, UE rendering, long-running streaming and cross-platform mobile geodata runtime not verified in the development container.
