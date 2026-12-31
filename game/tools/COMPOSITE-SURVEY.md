# Runtime registered surface evidence (0.3.59)

The current ground source and actual photomesh are protected. This is a bounded
supplement for composite world mode, not Google imagery extraction. Nothing is
precooked into the game. The worker reads approved local evidence only when its
z17 patch is requested. No new setup buttons or runtime packages are needed.

## Data contract

Under the existing world directory: `composite-surveys/17-X-Y.json`, companion
`17-X-Y.json.sha256` (SHA-256 hex of exact bytes). JSON <=2 MiB. Fields:

- `schema:1`, `patch:{z:17,x:X,y:Y}`, `datum:"WGS84-ellipsoid"`,
  `rightsConfirmed:true`, `derivativesAllowed:true`, `source`, `license`,
  `registrationErrorM` <=0.30, `method` = `lidar`, `dsm`,
  `registered-multiview`, or `registered-imagery`. `noncommercial:false` is
  required in commercial mode. Source and license identify the actual observation;
  these declarations are the importer's responsibility, not legal verification.
- `grids`: organized registered height fields, at most 17x17 vertices per grid.
  `kind` = `vegetation`, `ground`, `road`, `sidewalk`. `width`, `height`,
  `vertices` in row-major order: `[u,v,ellipsoidHeightMetres,r,g,b]` (north-west
  origin, u east/v south, normalized XYZ z17, RGB sRGB bytes), or null for missing
  observations. Vertices must have consistent winding and adjacent spacing.
  Worker rejects long edges, extreme height differences, inverted/zero-area faces;
  it does not fill missing observations or turn a DSM into a true volumetric tree.
  Ground triangles undergo additional terrain ray checks in UE and remain visual-only.
- For `registered-multiview`, optional `rayGrids` with the same kind/width/height,
  `frame:"WGS84-ECEF-metres"`, `samples`: `{a:{origin:[x,y,z],direction:[x,y,z]},
  b:{origin:[x,y,z],direction:[x,y,z]},rgb:[r,g,b]}` or null. Origins are calibrated
  ECEF camera centers; directions are corresponding ECEF image rays. The worker
  triangulates, checks ray separation and positive range, then transforms the
  result to the patch's WGS84 ellipsoid frame. Camera pose estimation, feature
  matching, dense stereo and LAS/GeoTIFF ingestion are not provided by this step.
- Optional `facades`: `{buildingId,a:[u,v],b:[u,v],base,top,uv:[[u0,v0],
  [u1,v1],[u2,v2],[u3,v3]]}`. Stable Overture building ID, directed footprint
  edge endpoints after ring normalization, base/top ellipsoid heights. UVs are
  atlas corners bottom-a, bottom-b, top-b, top-a. Atlas is `17-X-Y.json.jpg`,
  <=1024x1024 and <=4 MiB, SHA-256 `atlasHash` in JSON. No image substitution
  if IDs, endpoints, elevations, hash or rights do not agree. Atlas must already
  be orthorectified/registered to the vertical plane; keep UV padding for filtering.

The worker publishes at most 64 buildings and 1024 survey triangles per patch.
Roof planes are reconstructed from provided roof height and shape, using ridge
bearing when supplied, inferred orientation otherwise. Gables and skillions are
clipped against triangulated concave footprints; hips require a near-rectangular
footprint. Complex intersecting roofs, building parts and true wall geometry
remain future work. Aerial images are projected, not reconstructed facade photos.

Build/decoder I/O overlaps existing geometry submission. The game thread still
creates UE procedural mesh sections; there is no full GPU mesh generator yet.
Optional RDG and CPU road correction fill bounded verified depressions (12-35 cm)
without removing any source faces. Large steps, raised obstacles and protected
features are not automatically deleted. Source collision and rendering remain
unchanged; the correction is a temporary local collision patch.
