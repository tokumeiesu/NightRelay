# Runtime calibrated capture reconstruction (0.3.60)

The active z17 patch requests an approved image-pair descriptor, downloads or
reads the two original photos, verifies SHA-256, and runs the bounded OpenCV
worker. ORB feature matches verify epipolar alignment after calibrated stereo
rectification. SGBM computes disparity; reciprocal matches, local contrast,
color agreement, positive range and a conservative depth-error envelope reject
unreliable pixels. Valid RGB/depth samples are transformed into WGS84 ellipsoid
coordinates, grouped into observed grids and passed to the existing UE mesh
renderer. No earth-wide asset build or capture-image alteration. Camera pose
accuracy is an input declaration; the envelope is a filter, not a certified
accuracy measurement. Unmatched or occluded regions stay unobserved.

## Inputs

`Data/World/composite-capture/17-X-Y.json` is an approved, local descriptor.
Alternatively `Data/World/composite-capture/providers.json` can declare a
provider index; the requested patch is resolved automatically. No public
calibrated-photo provider is bundled or enabled by default. Only configure a
provider whose terms permit the requested download, caching and reconstruction.
Do not use Google/Bing imagery or restricted tiles. Provider registry shape:

```json
{"schema":1,"providers":[{"source":"YOUR APPROVED SURVEY","license":"CC BY 4.0","rightsConfirmed":true,"derivativesAllowed":true,"noncommercial":false,"approvedHost":"survey.example.org","template":"https://survey.example.org/{z}/{x}/{y}.json"}]}
```

`survey.example.org` is illustrative, not a real service. HTTPS only, exact
host, no redirects, URL credentials or query parameters. Remote manifests must
match the locally approved source, license, NC flag and host; remote photo
assets must be on that same host. The source and rights declarations must be
reviewed by the operator. A valid existing local registered survey takes
priority; remote provider descriptors are cached for 24h.

Descriptor required fields:

- `schema:1`, `patch:{z:17,x:X,y:Y}`, `datum:"WGS84-ellipsoid"`,
  `source`, `license`, `rightsConfirmed:true`, `derivativesAllowed:true`,
  `noncommercial` (false required for commercial use), `poseErrorM` <=0.10.
- `imageSize:[width,height]`, 256–1600 each, <=1.6 MP; two different PNG/JPEG
  images <=8 MiB each. `left` and `right` each have `sha256`, either `file`
  relative to the capture folder (local only) or `url` and `approvedHost`,
  `K` (3x3 pixel intrinsics), `distortion` (4/5/8 Brown-Conrady coefficients),
  `centerECEF` (3 metres), `cameraToECEF` (3x3 orthonormal proper rotation;
  camera +X right, +Y down, +Z forward). Horizontal stereo pair, left to right,
  calibrated baseline 0.15–100m. No invented camera poses. Images must not be
  resized without updating intrinsics. No automatic SfM pose estimation yet.
- `grids`: up to 8 objects `{kind,width,height,bounds:[u0,v0,u1,v1]}`.
  Kind ground/road/sidewalk/vegetation is supplied by the observation index,
  not inferred from the image. Geographic normalized NW-origin patch bounds,
  2–17 samples per axis, width/height bounds span 0.001–0.10. Missing or mixed
  height samples remain absent, and the existing survey triangle filters apply.
- Optional `facades`: up to 4 `{buildingId,a:[u,v],b:[u,v],base,top}` targets.
  Stable Overture ID and directed normalized footprint edge, ellipsoid heights.
  A projected quad is used only when the depth verification covers >=98% of
  its eroded interior, no inconsistent valid depth exists, and the 9x9 sample
  grid agrees with the registered plane. Perspective warp creates an atlas,
  not a synthesized image. UE still verifies footprint and vertical alignment.

The manager automatically installs an isolated `SDK/Capture` OpenCV/Pillow
runtime only if a capture descriptor or provider registry exists. No extra
buttons. The worker uses CPU OpenCV with two threads and a 25-second subprocess
limit, images are fetched in parallel with 6-second deadlines. Result cache
is keyed by descriptor and worker code SHA-256, committed by receipt last;
source files are untouched. No new binary assets are shipped. Successful
patches reuse the cached result on subsequent requests. Failed optional
reconstruction falls back to existing composite sources, never a fake survey.

This is not a full automatic global SfM/MVS or semantic recognition system.
No learned semantic model is run by this step; feature matching is real image
analysis, while grid/face classes remain catalog metadata. Sparse height
fields do not reconstruct full tree volumes or arbitrary vertical geometry.
CPU mesh section generation followed by existing GPU drawing remains the
rendering route; GPU-native mesh generation and semantic obstacle removal
are separate unfinished work. Existing source collision is not modified.

Tests: `python -B game/tools/test-capture-reconstruct.py` (real OpenCV on
synthetic calibrated image pairs, including a wall); `node game/tools/test-auto-capture.mjs`
(real Python child process, fixture provider, cache reuse/corruption, integrated
composite output). The synthetic images are fixtures only, never live data.
