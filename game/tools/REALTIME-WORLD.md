# Real-time measured Earth (0.3.56)

The globe is not a cooked collection of city assets. Build only executable code,
small reusable materials/actors and the runtime decoders. The active camera
selects 3D Tiles at runtime; independent geographic workers fetch terrain, imagery,
road and POI data near the player. Keep data and cache outside the engine-specific
build output. Preserve original geometry, colors, UVs, credits and provider terms.

## Implemented in 0.3.56

- Fix leaked Windows API aliases at Cesium include boundaries, two local/global
  name collisions, two UTF8_TO_TCHAR ternary macro expressions, and a bool return.
- Measured terrain and primary mesh have separate cache/request targets (128/384
  MiB and 6/8 simultaneous tile loads). Each of up to five supplemental PLATEAU
  visual layers has a 32 MiB and 2-load target. No sibling preloading. Primary
  mesh SSE=4, supplementary SSE=8. Google visual-only mode remains isolated.
- Request supplemental features only after landing certification, one per 250 ms
  polling interval, not all during the initial ground request. Clear pending
  features on source changes. No changes to source textures or collision meshes.
- Targets are not hard total RAM/VRAM or HTTP caps: visible tiles, decoding,
  physics, overlays and other workers can exceed them. No benchmark yet.

## Next implementation sequence / acceptance criteria

1. Validate live full-scene meshes and catalog coverage per region; distinguish
   measured phototextured, measured untextured and inferred fallback surfaces.
   Report source readiness, frame time, queue and memory; no global prebuild.
2. Separate source render mesh from near-player gameplay collision. Road/path
   topology and terrain reference constrain ground repair. Keep bridge/tunnel
   levels and genuine curbs/barriers. Remove captured transient objects only
   where segmentation and surrounding measured samples agree; recover textures
   from other allowed source imagery or label any inferred fill. Never mutate
   source data, and never treat an unverified patch as measured. Existing contact
   triangle and hole repair prototypes are not a general obstacle-removal system.
3. Generate local navigation/traffic graph and verified walking/driving surface;
   stage and swap collision safely with generation IDs. Recreate NPCs and moving
   vehicles as independent runtime entities rather than retaining captured cars.
4. Resolve mapped facilities into stable semantic IDs (police, rail/bus/airport,
   property, retail/auto, and fictional game shops). Reuse map categories for
   gameplay roles without claiming invented interiors or services exist in real
   life. Keep source attributes separate from fictional game state and inventories.
5. Test walking/driving/flight in multiple regions, boundary crossings, slow/offline
   data, missing tiles and memory pressure. Prioritize reliable near-player ground
   over distant details; measure time to first verified ground and frame spikes.

Google photorealistic tiles are only the existing authorized visual mode, not a
source of extracted collision or reworked assets. Use datasets whose terms permit
those operations for the playable world. Global uniform photomesh coverage is
not established. The current UE and live stream have not been tested here.

## 0.3.57: continuous globe, context scheduling and first gameplay role bridge

- Automatic Cesium mode now starts at any supported geographic coordinate, even
  when the photomesh catalog has no entry. Normal map warp from Earth mode keeps
  the global coordinate system. The no-photomesh HUD explicitly reports reference
  terrain only; no global photomesh coverage is implied. Explicit regional mode
  and the existing terrain-failure fallback remain. The operational latitude
  range is approximately ±84.99 degrees, not the polar caps.
- The reference terrain URL is changed only when the provider changes; imagery
  source colors and primary photomesh LOD targets are unchanged. Eight consecutive
  250ms pressure checks above 40ms (smoothed frame time) reduce optional feature
  request targets from 2 to 1 and SSE from 8 to 16; below 25ms for eight checks
  restores them. Feature start spacing is 2s under pressure, 250ms normally.
  These are control targets, not measured speedups or hard memory limits.
- One async desktop context worker per active world: current z14 road and mobility
  topology, then mapped place hints, then a neighboring tile predicted from 20s
  movement (maximum 100m/s, one adjacent tile). 64-entry bounded road scheduler,
  ten-minute successful validation reuse, exponential 15/30/60/120s failure retry.
  Separate places cache verifies SHA-256 and tile identity, refreshes after one
  day on next access, can use stale verified cached results on network failure.
  Places are resident for the current tile; stale result generation IDs are rejected.
  Overture Places new taxonomy/basic_category and legacy categories supported;
  no scraping or name-based role guessing. Overture source-specific licensing applies.
- Near mapped rail/bus/airport points can influence existing civilian footway
  preview direction, still subject to physical ground checks. Ordinary tile
  transitions retain nearby existing traffic and walkers, explicit warp clears
  them. Ground guard now runs before action/NPC updates. Existing hole repair
  snapshots are limited to 25 nearby candidates and non-neighborhood fallback
  triangle search to 6000 indices/vertices; uncertain surfaces remain untouched.
- Mapped role hints include police, rail, bus, airport, port, medical, retail,
  auto, fuel, parking, property. They do not identify entrances, legal access,
  availability, actual stock, or property rights. HUD displays the nearest role.
  On verified ground, on foot within 30m of a medical/retail role, J invokes a
  fictional game service (medical +35 health for 25 credits, retail +1 medkit
  for 15 credits; max 5 medkits, 30s cooldown). Session wallet starts at 100;
  a completed existing time trial earns 25 credits, limited to once per minute.
  Not persisted yet. No real transactions or real-world weapons shop mapping.
- Full obstacle removal, texture inpainting, general drivable road surface
  synthesis, real rail/bus boarding in Earth mode, property ownership, interiors,
  AI dispatch and global coverage remain unfinished. No visual geometry is deleted.
- No new geographic assets are cooked. UE/Windows/live network tests are not run
  in the Linux development container. C++ policy tests and Node cache fixtures are
  executable, but not a substitute for UE runtime tests.

## 0.3.58 — Original-colour composite foundation

Priority: improve generic reconstruction quality, not add regional photomesh
catalog entries indefinitely. The measured tileset still takes precedence where
selected. With no primary building tileset, the normal georeferenced terrain
mode now streams a camera-near 3x3 window of z17 building patches at runtime.
Geometry is reconstructed from Overture footprints and supplied heights, or
locally indexed CC BY-NC GBA heights when enabled and no Overture volumes are
available in a patch. A supplied height is not proof of a direct survey.
Overture appearance tags (facade/roof hex colours, roof shape and height) are
retained. An old vector cache refreshes only building data, keeping roads and
traffic/mobility sidecars. Flat roofs are approximations; a convex pyramidal
roof uses a supplied roof height and a reconstructed apex. Other roof types,
parts, holes and overhangs need further support. Elevated buildings are skipped.

The preferred roof source is the existing permitted four-child z18 image
snapshot (512x512), aligned to the same XYZ coordinates. Otherwise a tagged roof
colour takes precedence over coarse z14 photography, then a neutral fallback.
A roof crossing the image boundary uses a source colour or neutral fallback,
never clamped edge pixels. Aerial images can contain relief displacement and
baked lighting; they are not measured facade textures. Missing facade colours
are neutral, never claimed as real colours. The HUD distinguishes z18 and z14
roof projections and facade colour tag counts. Provider attribution is retained.
Google visual-only mode is not used for reconstruction.

Only one worker is in flight. The existing geographic-road scheduler owns
vector downloads, and the composite worker reads verified vector caches. Image
and JSON decoding are asynchronous; the main thread uses bounded building
batches (up to two, time target 1.5ms), a maximum of 9 patches, 64 buildings
per patch and 32 footprint vertices per building. These are initial budgets,
not a completeness or frame-rate guarantee. Foundations require current terrain
collision at each footprint vertex. Unavailable terrain is retried once without
replacing already drawn buildings. Stale requests are discarded and distant
patches are destroyed. Reconstructed meshes are visual-only with shadows off;
collision/road repair and facade imagery reconstruction remain separate work.
No new map bake or city content assets. Does not automatically fill gaps inside
an existing primary tileset, and no high-resolution imagery is guaranteed
worldwide. No real UE compile or live GPU quality measurement in the Linux test
container.
