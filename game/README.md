# Night Relay UE 0.3.374

[走行中の道路・高架・トンネルの差し替え](NIGHTRELAY-0374.md)

[高架の勾配と地上への取り付き](NIGHTRELAY-0373.md)

[急坂・交差点・遠景の地形補正](NIGHTRELAY-0372.md)

[道路データの追加読み込みと地形・車両の接地](NIGHTRELAY-0371.md)

[坂道に沿う地形・舗装の自動調整と地図の拡大縮小](NIGHTRELAY-0370.md)

[店舗までの車・徒歩案内と駐車ガイド](NIGHTRELAY-0368.md)

[店舗前の駐車区画・歩行通路・塀と生け垣](NIGHTRELAY-0367.md)

[立体交差での案内・周囲の車・夜間照明](NIGHTRELAY-0366.md)

[周辺検索・お気に入り・経路案内](NIGHTRELAY-0365.md)

[操作ガイドと開発メモ](NIGHTRELAY-0364.md) を参照してください。以下は旧版の技術メモで、操作と生成の仕様には変更があります。

## 0.3.13 — Observed 3D source streaming

Default local mode: open the game via Universal Manager; the game loads the previous cached region, then requests an updated local region around the player. The manager no longer has a manual map acquisition button. Use M or the minimap (Alt to expose cursor), drag the map, scroll to zoom around the cursor, select a destination, and press Enter. Touch: tap minimap, drag one finger, pinch two fingers, tap a destination and the bottom-right Warp label. The same orthographic projection is used at all scales; new aerial-image patches fade in over existing NASA/parent imagery. This is a HUD projection, not a second 3D globe scene. The local terrain limit is approximately ±85 degrees latitude.

Local terrain: Mapzen AWS Terrarium, 65 vertices per z14 tile, rolling 3x3 windows. Visible terrain preserves the source DEM and aerial imagery. Ground repair v2 is a separate hidden collision height field: road-local isolated extrema only, 0.12–0.7 m candidate discrepancy, at most 0.35 m correction, no building pads, no steep slope or bridge/tunnel correction, outer window boundary unchanged. This coarse DEM heuristic cannot make a road drivable merely from satellite imagery. No synthetic buildings, roof/door/window plans, road overlays, bridge piers or vegetation are displayed in local mode. Existing vector records remain metadata. v1 conditioned active windows are rejected and rebuilt automatically from raw tile caches; temporary loading platform is not real map data. Full real photomesh collision repair is not implemented.

Overture official GeoParquet client: at most three new areas per region job, center first; cached empty areas are valid. Source URLs and terms: https://docs.overturemaps.org/attribution/ . OpenFreeMap only on explicit user detail request, never automatic. Attribution is shown in game. Mapzen credits: https://github.com/tilezen/joerd/blob/master/docs/attribution.md .

Imagery: GSI Japan, licensed external XYZ, Sentinel-2 RGB COGs and NASA GIBS fallback. Source photo data is not bundled; follow provider terms. GSI / GRUS (c) Axelspace: https://maps.gsi.go.jp/development/ichiran.html . Copernicus Sentinel-2 / Element 84 Earth Search: https://earth-search.aws.element84.com/v1/ . Rasterio/GDAL adapter reads a 256x256 projected window via HTTPS range reads; local GeoTIFF fixture verified. Low-resolution global NASA imagery is not global high-resolution aerial photography. High resolution imagery is region-dependent. No Google/Bing scraping. Independent MSFS exporter is separate GPL software.

Windows manager automatically prepares Overture and Rasterio in SDK/Overture on launch if Python 3 is available; missing environment failures are logged and game build continues. Existing GDAL tools take precedence. Native Android/iOS map-worker replacement not yet connected.

Optional Cesium mode: install a compatible official Cesium plugin, use manager environment selection and choose experimental ground mode. Plugin version matching is enforced; local mode remains default. Cesium terrain physics enabled; asynchronously sample ellipsoidal height, wait for actual collision, place character above ground and switch to walking; on timeout fall back to flight. Re:Earth URL services are development-only best-effort, not a production backend. Walking outside a local origin and integrating Cesium geometry with local road/pad generator remains unfinished. UE5.9 and Cesium real builds and render not verified in this environment.

## 0.3.10
Fix UE5.9 C3535/C2440 pawn pointer deduction and C4458 inherited member shadowing in the character and vegetation generator. Keep all 0.3.9 map and gameplay features. Actual UE build remains to be verified.

## 0.3.11 — Procedural City
`tools/city-rules.mjs` generates junction, grade-separation, roof and facade plans from the local region. Bridge heights, entrance placement and regional profiles are inferred, not surveyed. Actual tunnel traversability and UE PCG graph/GPU compute are pending. Windows/doors use tile-owned instanced meshes with a distance cutoff (150–250 m), not unique actors. Cesium detail warp (F) transitions to a procedural region on a successful map request; Cesium is not concurrently rendered underneath the local terrain. Existing map data stays on disk. UE runtime not verified in this environment.

## 0.3.12 — Reality-first map (supersedes procedural appearance in 0.3.11)
Actual aerial imagery and source geometry are authoritative; do not fill missing visual detail with lookalike assets. Cesium no longer loads the default extruded Re:Earth building layer. Optional `Data/World/observed-3d.json` accepts an explicitly authorized HTTPS buildings-only 3D Tiles endpoint: `{"approved":true,"scope":"buildings-only","url":"https://YOUR_AUTHORIZED_SOURCE/tileset.json","attribution":"PROVIDER","license":"TERMS"}`. This is an optional integration interface, not a supplied dataset; operator must check permissions and coverage. It is render-only for now, not a verified collision source. No automatic full-scene photogrammetry selection or repair. Cesium/UE execution not tested. If a source is missing, report missing detail rather than inventing it.

## 0.3.13 — Observed 3D source streaming
With a compatible Cesium plugin and the experimental Cesium ground mode enabled, the native game selects a source at initial landing, warp, and a catalog-region boundary crossing. Luxembourg City trial area (49.57–49.65 N, 6.07–6.20 E): government 2020 photomesh, CC0, official tileset. Japan candidate rectangle: Project PLATEAU textured LoD2 composite, no procedural façade or untextured building fallback. Rectangles are selection hints, not guaranteed coverage. Actual coverage and dataset-specific licenses must be checked before production distribution. The existing explicitly approved buildings-only observed-3d.json override takes precedence. No full-city archive download.
For full-scene photomesh, base terrain is retained while checking collision at five points against the reference terrain height. A successful candidate disables reference terrain visibility and collision; failure falls back to reference terrain (25-second trial cutoff after landing begins, 60-second overall failure fallback). This validates a possible surface, not a verified road: vertical datum differences, roofs, gaps and later LOD changes still need actual mesh analysis. There is no continuous full-scene coverage monitoring within a region yet. Source selection is not an assertion that tiles have streamed. No mesh mutation, vehicle removal or GPU mesh repair in this release.
The local DEM repair additionally protects known building footprint bounding boxes and grade-separated road crossings, with fail-closed behavior if protection metadata is invalid or the budget runs out. This affects newly generated regions only. Original visual DEM is untouched; this is separate from future photomesh collision repair.
Sources: https://data.public.lu/en/datasets/maquette-3d-du-grand-duche-de-luxembourg/ (Administration du cadastre et de la topographie, CC0); https://docs.plateauview.mlit.go.jp/api/rest/operations/datacatalog3dtilesspectilesetjson/ ; https://www.mlit.go.jp/plateau/faq/ (dataset-specific licenses). Public stream availability and Cesium/UE compilation have not been verified here.
Portable test: `g++ -std=c++17 game/tools/test-reality-policy.cpp -o /tmp/nr-reality-test && /tmp/nr-reality-test`.

### 0.3.14: source-backed fallback and observed mesh inspection
- Local fallback uses existing source footprint and explicit Overture `height` only (`heightProvenance`); old caches without that provenance do not generate a building. Overture heights may be estimates, not independently surveyed. LoD1 flat roof is an approximation; unknown facades are neutral, no invented windows, roofs, trees or region-style assets. The existing terrain photo material is projected on roofs in the same tile. Roof imagery is plan-view, not a facade or photogrammetric reconstruction. Other sources remain as before; full textured 3D is Cesium's observed mode, not automatically combined with local LoD1.
- Swiss Federal geoportal `https://3d.geo.admin.ch/ch.swisstopo.swissbuildings3d.3d/v1/tileset.json`: documented building model, initial Bern interior bounding box; source is not necessarily textured. Endpoint/coverage not live tested. Lyon, Helsinki and Hong Kong official datasets remain candidates pending exact stream endpoint and permission checks. Luxembourg/PLATEAU unchanged.
- `node game/tools/mesh-inspect.mjs <local.glb-or-b3dm>` audits uncompressed GLB2 triangle primitives, indices, degeneracy, per-primitive boundary/nonmanifold edges, UV/material texture references. Does not decode textures, process compressed geometry, node transforms, georeferencing or hook into Cesium's live tile pipeline. Open edges may be intentional seams, not holes.
- `NRRoadPatch.h` tests conservative five-sample road repair eligibility (including a missing central sample) using an independent height reference; CPU-only portable core, not yet connected to Cesium mesh generation. Existing DEM road collision repair remains active and bounded. No automatic removal of photographed vehicles.
- Observed full-scene mode keeps last verified contact, pauses on disappearing collision near that point, resumes after revalidation. Walking off an intact ledge is not treated as missing collision. This is a protective stop, not retained physics meshes or seamless LOD; real UE/Cesium testing required. Warp resets it.
- Existing MSFS external XYZ import remains independent; only imagery explicitly licensed for this use. GBA LoD1 and FABDEM have non-commercial constraints: no automatic ingestion added. No Google/Bing scraping. No GPU compute implementation in this release.

### 0.3.15: noncommercial reality data
EOxCloudless 2024 on-demand WMTS, regional FABDEM V1-2 GeoTIFF/ZIP sampling, and independent GBA Part II height/footprint SQLite ingestion are now wired to the runtime map worker. The manager indexes locally supplied GBA release pairs on launch. NC data enabled by default for the free noncommercial project; see [source conditions and local folders](tools/NONCOMMERCIAL-DATA.md). Source-backed geometry only; no style-based generation. Official GBA/FABDEM bulk downloads are not automated in this release. UE and live service verification remain outstanding.

### 0.3.16: bounded regional data retrieval and image alignment
- GBA official release index and size-limited region pair download, FABDEM byte-range ZIP member extraction. No WFS scraping. See tools/REGIONAL-REALITY.md.
- Clip source-height building roofs to XYZ image tile boundaries; separate collision-only roof from visual fragments and use original DEM for building placement.
- Add 3DBAG Amsterdam trial. Local metric triangle repair tool with optional CuPy CUDA path; not yet attached to Cesium runtime mesh ingestion.

### 0.3.17
See tools/STREAMING-317.md for observed surface retention, Swiss imagery, multi-pack external cache support, regional GBA transfer and offline decompression. Existing source attribution and noncommercial options remain in effect.

### 0.3.18
- Bundled MSFS 5.0.9 Regional Exporter, automatically invoked for authorized caches from region/atlas workers after one-time source configuration. GPL tools are separate processes; no linking into Unreal.
- Japan/Swiss detailed regional imagery can use 64 z17 children (2048² atlas) on explicit detail request, with byte/time budget, z16 and ordinary imagery fallbacks. Existing MSFS imports remain z16. Actual rendering and remote services untested.
- Observed mesh retention copies up to 1025 actual triangles within six metres of a verified support point, constrained to a local height band and normal. It is not full tile pinning or seamless driving. Real drop-offs are not filled.
- On loss of previously confirmed support, the runtime can sample four directly validated glTF ground triangles, check existing Overture road and building data and independent Cesium reference height, and generate a temporary invisible collision-only hole patch. Requires current cached Overture data, same source component, strict local tolerances and no grade-separated/building overlap. No visual mesh edits and no removal of actual obstructions. Character remains protected until current source collision returns. UE/Cesium runtime not tested.
- Optional NRRepairCompute RDG module runs the hole candidate calculation in a global shader, returns compact results asynchronously, and keeps CPU certification/recheck authoritative. Disabled by default pending UE build validation. SM5 only, not proof of all-OS GPU operation.

### 0.3.19 — live enrichment / prepared observed collision
- Z18 regional detail: 16×16 children, up to 64 new tiles per detail request; complete set only, lower LOD fallback. Map viewport supports z18 on demand. Detail JPEG decode on worker, texture upload on game thread. 4096² BGRA is 64 MiB before upload; no performance guarantee.
- Desktop live-enrichment worker fetches Overture road/building data in Cesium mode (official CLI, cache-first), polls completed GBA SQLite revisions in local mode and replaces building tiles without replacing terrain. Defers updates close to existing/new buildings; GBA noncommercial mode respected.
- Prepare observed collision before source LOD disappears; enable only if old source is absent and backup contact verifies. Keep bounded snapshots, fall back to safe wait. No guaranteed uninterrupted vehicle motion.
- RDG road-hole candidates batch up to 25 around previously confirmed contact; independent height and source road/protection checks, CPU revalidation, untouched render geometry. No full-mesh GPU rewrite.
- Optional NIGHTRELAY_CHAOS=1 stages the official ChaosVehiclesPlugin and wheel-contact LOD adapter for a configured wheeled pawn. Starting in 0.3.95, the standard build also includes an independent road car based on the packaged basic meshes.
- Unreal Engine / Cesium / RDG / Chaos runtime not tested here; tests are portable or simulated.

### 0.3.20 — asynchronous collision preparation / live photography / vehicle input
- Current ground snapshot remains separate from a candidate async PMC cook. Candidate is isolated from world collision, component-local trace verifies its contacts before replacing the inactive backup. Stale pawn/warp/time/distance results are discarded; emergency wait still available. Does not guarantee seamless high-speed travel.
- Observed-road repair evaluates up to 81 points over a 9x9 lattice, each road file parsed once per request. RDG classification distinguishes small isolated rises from holes; rises are diagnostics only, no deletion of original triangles/colliders. Certified holes still get CPU verification.
- Local ground mode: a dedicated current-tile worker acquires z18 photo tiles in batches of at most 64, bounded by byte/time budgets, reuses the cache and publishes only a complete atlas. Existing lower LOD stays while waiting. Japan/Swiss providers only, no automatic bulk prefetch. External approved photos retain priority.
- 0.3.95 standard vehicle controls: V spawns, E enters/exits (clear space and stopped vehicle), W/S throttle/brake, A/D steer, R reverse at rest, Space handbrake, M map. Exit before warp. Gamepad: click right stick to spawn, X to enter/exit, triggers to accelerate/brake, left stick to steer, D-pad Down to reverse at rest. The basic vehicle does not require Chaos or third-party assets. A cooked optional Chaos rig may still be configured via NIGHTRELAY_CHAOS=1 and NIGHTRELAY_VEHICLE_CLASS=/Game/...BP_Car_C or [NightRelay.Vehicle] PawnClass.
- UE, GPU shader, runtime physics cook and driving are not verified in this environment. Portable policy and worker tests are not UE compilation.

### 0.3.29 — Transit mesh recovery
Original bus, rail, aircraft and boat OBJ files now contain valid indexed UVs and face normals and triangulated convex polygons. Their optional importer is isolated from required material generation. On failure, the game uses schematic built-in meshes; bus/rail cabins retain door openings and seats even without imported meshes. These are not real-world observed vehicle models. Actual UE import, C++ compile and runtime rendering still require device testing.

### 0.3.30 — Action gameplay prototype
F6 helicopter spawn; 3 blaster; F equipment use; T reload; C outfit; F5/F11 save/load (on foot); F10 trial with physical rival when available. Road actors are destroyed on region change; route workers are bounded and canceled on teardown. `NRActionMath.h` portable rotor/combat/snapshot math, `NRActionRoad` Chaos road agent, `pursuit-route.mjs` graph dispatch, `global-water.mjs` ETOPO and `lake-reference.mjs` HydroLAKES cache. See root README for limits; UE runtime not verified. Inland surface reference is not a real-time level and mean lake depth is not local bathymetry.


## 0.3.31 — Build recovery
The 0.3.30 diagnostic shows successful material and four transit imports, then RunUAT exit 3221225794 (0xC0000142) before output. Windows retries that specific pre-output failure once in the same staging workspace, using the engine's bundled .NET host and AutomationTool.dll if the runtime configuration matches; otherwise retries the official wrapper. Logs record both exit codes, output length and mode. No general compiler or Cook failure is suppressed. Fix UE 5.9 TObjectPtr<APawn> deduction in transit and road AI using explicit APawn pointers. Windows/UE execution remains unverified in this environment.


## 0.3.32 — Character Compiler Hotfix
UE 5.9 build log: UAT reached UBT, which reported C4458 in `ANRCharacter::ApplyOutfit` (local `Mesh` hides `ACharacter::Mesh`). Rename to `SelectedOutfitAsset`; retain skeleton compatibility and all outfit behavior. Also remove C4457 local/parameter shadow in `NRTransitScene.h`. Source regression checks only; actual Windows UE compile and Cook remain unverified. No new manager buttons or SDK changes.

### 0.3.34 — terrain and city streaming recovery
- Automatic loading no longer waits for regional FABDEM/GBA downloads or Overture CLI before displaying the terrain. Three independent tile jobs run at once, using verified cached vectors and same-XYZ atlas imagery where available. The explicit detailed import remains available for the full source pipeline.
- The local scene worker requests the nearest loaded tile's Overture geometry in the background, converts it to the active window coordinates, and queues source-height buildings and mapped at-grade road strips. Missing measured heights are not invented; strips use estimated class widths and do not change collision or simulate elevated roads. GBA enrichment remains separately scheduled.
- Base imagery is explicitly decoded to BGRA and uploaded as a runtime texture; failed detailed atlas decode falls back to the base tile. GSI/Swiss detail upgrades progress through z16, z17, z18. Source-attribution and geometry/texture logs distinguish missing data from rendering failure.
- Local scenes add a UE Sky Atmosphere and atmosphere sunlight; Windows packaging and visual validation are still required.

### Measured world and regional water (0.3.35)
Use detailed warp (`F` in the world map) for PLATEAU / supported observed sources when a matching Cesium plugin was detected at build time. `Enter` uses the regional game world. See root README for coverage, datum, and physics limitations. PLATEAU data: https://docs.plateauview.mlit.go.jp/datasets/3d-tiles/ and https://docs.plateauview.mlit.go.jp/datasets/terrain/ . GSI: https://maps.gsi.go.jp/development/ . Water polygon visuals: Overture Maps / OpenStreetMap contributors (ODbL), HydroLAKES v1.0 (CC BY 4.0) and approximate mean-level context; never a navigable-depth guarantee.

0.3.36: observed ground gameplay is gated by collision-confirmed landing. Detailed warp can use reference terrain outside catalog cities; regional fallback remains. See root README for limits, locally approved character pack and water data contract.

0.3.37: correct Sky Atmosphere API include; both base imagery and detail atlases now share an asynchronous decode path with stale-result guards. GPU texture creation remains on the game thread. Windows UE build/rendering not executed in the portable test environment.

0.3.38: active-section resident photo materials survive LOD promotion; cancel obsolete atlas jobs on region replacement and revision change. Per-frame photo polling, base-first scheduling, deferred far terrain, bounded road batches and roof bounding-box pruning reduce redundant preparation. Quick-window requests use a rolling three-tile queue. See `test-stream-338.cpp`, `test-stream-pool.mjs`, and `test-ue-compiler.mjs`; Windows runtime timing not measured.

0.3.39: runtime sunlight API and bathymetry local shadowing corrected; explicit float color literals reduce avoidable precision warnings. `test-ue-compiler.mjs` includes regression guards for these issues. 0.3.38 asynchronous world streaming retained.

0.3.40: directional fringe prefetch (three tiles, 25 s prediction), cached terrain decode reuse and deferred far terrain/water visual work on photo upload frames. Run `node tools/test-prefetch-fringe.mjs` and compile `tools/test-prefetch-policy.cpp` with C++17. These are not UE runtime tests.

### 0.3.42 — Detailed imagery / MSFS exchange (direct update from 0.3.40)
Normal terrain loading prefers complete verified cached z18/z17/z16 imagery from an approved XYZ pack or regional provider, with a bounded first z16 pass at the center (fallback to base if incomplete), then warms z16 after base fringe data. Live imagery uses up to four bounded concurrent official regional requests, stages incomplete atlases, and can select a higher complete MSFS exchange atlas directly. Existing separate GPL offline exporter supports 16/64/256 cached children, with source permission and SHA checks. No Google unofficial requests, interception, TLS bypass or credentials. Existing aerial-photo/cache manager control configures the approved cache. Far terrain and draped road meshes do not cast redundant shadows; nearby building/player shadows and collision remain. Texture dimensions and credits logged. No Windows/UE build or actual MSFS/Google data test performed here.

### 0.3.43
Official Google Photorealistic 3D Tiles are available through an opt-in native Cesium ion visualization path (not gameplay collision); see tools/GOOGLE-VISUAL.md. Licensed MSFS caches are consulted directly at the center of the normal regional window before new regional detail fetches. Read-only SQLite connections are reused within each export. See tools/EXTERNAL-XYZ.md. UE compile and actual Google service access are not verified here.

0.3.44: Independent local z18 four-child ground overlay with verified source cache, bounded parallel requests, same-parent provenance checks, stale result cancellation and measured bound texture size in the source-notes HUD. It complements, not replaces, the full-region detail atlas. The regional terrain/road collision is unchanged. One overlay covers a z17 parent; outside it, existing regional imagery remains. Actual image quality depends on source coverage. Google visual-only streaming remains separate. See tools/MSFS-HIGH-LOD.md.

0.3.45: Measured world startup is the default when a compatible Cesium binary exists and the operator has not explicitly selected regional mode. Use existing Manager environment selection to choose an installed compatible UE. Regional HUD reports missing plugin or catalog/landing fallback. PLATEAU composite textured layers use original materials, not synthetic facade colors; availability varies. Extra feature layers are visual-only. Source references: https://docs.plateauview.mlit.go.jp/api/rest/operations/datacatalog3dtilesspectilesetjson/ and https://docs.plateauview.mlit.go.jp/spec/visualization/. GSI XYZ uses reverseY (north-origin) with Cesium WebMercator. Full-scene operator override requires valid geographic bounds and approved source license; collision checks remain conservative. Google visual mode stays separate from gameplay. See root README for limits.

0.3.46: nearby photomesh landing candidate search (25 positions, max 16 m), independent reference terrain collision trace, existing five-point and capsule clearance checks, and bounded fallback. Preserves upstream texture colors and geometry rather than synthesizing a replacement. Actual photomesh coverage/rendering and UE integration remain unverified on Windows. Google visual-only mode unchanged.

### 0.3.47 — Measured-world readiness gate
The user screenshot explicitly shows `Cesium plugin not built`. Windows auto/preview launch and build now require a verified installed Cesium runtime and headers, instead of silently packaging the regional renderer. Explicit local mode is still available through existing environment selection. The combined preparation reports official release and source results, tries source even if release metadata fails, exports a bounded native log tail into Logs/Cesium-setup-latest.log, and invalidates the previous failed-build cooldown once by recipe revision. Source builds select an installed UE-preferred MSVC family when recognizable, including the upstream vcpkg toolset setting; otherwise log the compiler-selection limitation. No global compiler config change. Runtime logs distinguish requested datasets from verified ground. No new buttons. Windows UE/Cesium compilation and actual photomesh coverage/rendering remain unverified.

### 0.3.48 — Exact-base package repair
Rebuilt using the canonical Manager writer from 0.3.47. Direct Windows CLI builds prepare missing Cesium before packaging, using the configured Python where available, with bytecode generation disabled. Explicit local mode and setup opt-out are retained. The source packager excludes Python interpreter caches; strict ZIP path and SHA checks remain enabled.

### 0.3.49 — Cesium Insiders toolchain discovery
Includes prerelease VS instances, checks real x64 compiler/linker and vcvars, prefers UE compiler family, verifies CMake generator capability, sets vcpkg VS instance, and retries tool-discovery errors without the expensive-build cooldown. Native Windows compilation remains to be verified.


### 0.3.50 — Cesium explicit x64 MSVC/Ninja build

- Fix the observed VS 2026 Insiders/MSB8020 failure: do not request a VS 2022 v143 MSBuild project generator for Cesium Native. Initialize the installed UE-preferred x64 compiler via vcvars and use Ninja with the selected cl.exe. Install Ninja if absent through the official package manager.
- Before expensive source retrieval, configure, compile, link and run a small x64 C/C++ Windows SDK executable. Reject a different compiler or missing SDK environment.
- Explicitly pass the selected UE installation to Cesium's extern CMake project and vcpkg, set the upstream x64-windows-unreal triplet and compatible MSVC family. Isolate ezvcpkg/binary caches by UE, compiler and SDK; preserve shared downloads and other applications' caches.
- Use a fresh, shorter build path, retain detailed phase and errors, verify native libraries before UAT and compare observed UBT compiler family before installing the plugin. Preflight/configure failures can retry on the next normal launch.
- The measured-world requirement remains enabled; no silent regional fallback or new Manager buttons. Windows compile, upstream dependency builds and actual 3D rendering remain to be verified on the target PC.


### 0.3.51 — Verified Cesium build checkpoints

Completed Cesium Native plugin input and completed UE BuildPlugin packages are checkpointed with SHA-256 inventories, upstream commit and toolchain identity (UE build metadata, editor module manifest, UBT, compiler, SDK and build tools). A later launch can resume after a UE plugin or installation failure without rebuilding completed stages. Invalid or incomplete checkpoint data is ignored; no unverified plugin is installed. Set NIGHTRELAY_RETRY_CESIUM_SOURCE=1 to bypass checkpoints for a clean source build. Source/native build failures before a completed checkpoint retain the existing cooldown. This is build infrastructure, not a new rendering feature; actual Windows build and measured scene rendering remain to be verified.

### 0.3.52 — Short-path Cesium build and launch recovery
Windows Cesium working files use a per-installation LocalAppData/NR directory with a temporary unused SUBST drive alias during the build (removed in finally). Original download and ABI-specific binary caches remain under Data/BuildCache/Cesium. The source configure/build stage can resume after a failure with the same verified Git checkout and toolchain; verified later-stage checkpoints remain supported. MSVC generated-object path length is bounded and native parallelism uses up to eight workers. GBA GeoJSON is read directly without Fiona, with ijson only for large input files; no GBA install/index work when no input pairs exist. The actual Windows compile and rendering still require verification.

## 0.3.54 — Engine portability / migration
Recommended UE 5.8 latest patch as of 2026-12-15 (Cesium 2.32.0 official binaries support 5.6–5.8). Project build candidates remain 5.7–5.9; unknown versions discovered but gated until source compatibility is verified. 5.9 source fallback remains experimental. PLATEAU runtime 3D Tiles are streamed by Cesium, not the separately versioned PLATEAU SDK (v3.2.2 targets 5.5.4).
- Source .uproject has no fixed association. Manager sets association on the isolated stage; target rules use the selected UE defaults. Do not open or convert the managed source tree in the editor.
- Install UE 5.8 through Epic Games Launcher with editor and Windows C++ build components. Close running builds/game, apply the update, choose UE 5.8 under the existing environment/UE selector, then launch. Auto discovery favors complete SDKs, installed compatible Cesium, and the recommended stable release family. Existing pins and environment overrides are not silently changed.
- Check actual measured-world build and rendering before uninstalling 5.9 via Epic Games Launcher. Keep NightRelay Data, SDK tools, History, and Logs. No engine is uninstalled or downgraded by Manager. Engine-specific generated assets/build outputs are not reused across incompatible SDKs; UBT and editor module manifest participate in the fingerprint. Shared geographic data remain outside UE.
- Engine descriptor/readiness and Cesium archive checks are preflight only. Actual UE 5.8 compilation, plugin download and live original-color 3D rendering have not been tested in this container. First package still requires compilation/cook.

0.3.59: Runtime registered surface input and piecewise roof synthesis; see
`tools/COMPOSITE-SURVEY.md`. The new observed sources are opt-in registered local
inputs, not universal automatic reconstruction from raw street images or LAS.
