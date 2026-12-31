# GSI original aerial acquisition and height validation
- Sources: GSI [map-photo download and attribution](https://service.gsi.go.jp/map-photos/app/faq), [reference-image and height tiles](https://maps.gsi.go.jp/development/ichiran.html), [JGEOID2024](https://vldb.gsi.go.jp/sokuchi/surveycalc/api_help.html). Original imagery is fetched at run time only. An orthorectified map is a coordinate reference, never a stereo image.
- One bounded background job per world; up to five original 400 dpi frames from the best available catalogue date in the current patch. Offline uses only locally verified chips. Surveyed original inputs from other registered providers and the single-photo + independent measured support paths are unchanged.
- Original approximate envelope initializes image matching. No catalogue centre/corner is used as a calibrated exterior orientation. The camera fit uses feature matches, DEM5A and a disjoint block of local DEM1A samples. After fitting, the other local blocks use separately matched native photo pixels and source-independent terrain heights. Neither acceptance thresholds nor old geometry are relaxed. The ground heights are independent of the calibrated photo solution; this does not imply every ortho reference came from a distinct flight.
- Ground acceptance requires twelve distinct points and four blocks. Signed vertical median within ±0.75m, P90 absolute vertical error ≤2m, horizontal P90 ≤2m and original pixel reprojection P90 ≤0.67px. Independent gates re-run during stereo/mesh/engine projection. No crop is promoted from the catalogue alone. Ground-readiness is not a guarantee of successfully meshed roofs or facades.
- Tokitsu patch 17/112808/52864: five real 2025 original exposures, four pose estimates and six evaluated pairs. The best-pixel pair now has 32 withheld positions in 22 blocks, 0.448px reprojection, −1.023m median vertical bias, 4.630m vertical P90 and 1.126m horizontal P90. It is correctly not made playable as measured depth. More precise original exterior orientation or demonstrably stable, higher-resolution marked ground controls are needed to address the remaining height error.

## Local JGD normal-height frame (0.3.121)
- The GSI path no longer requests the per-location geoid value. Source-independent DEM5A/DEM1A observations retain official orthometric elevation. Camera matrices use a computational lift with WGS84 horizontal geodetic coordinates, explicitly identified as `WGS84-xy-JGD-height-lift` under `JGD-orthometric-local-v1`; those vectors are not physical ellipsoidal camera centres. Ellipsoidal cross-source camera assembly cannot consume this variant. No research geoid or external grids are substituted.
- Where all four native Z18 reference tiles are present, local feature matching uses the unstretched Z18 reference. The original views alone supply stereo. Optional pose recheck uses raw-photo features outside the reserved ground pixel neighborhoods; camera centres remain fixed. Every proposed pose is subjected to the same 12-point, four-block, ±0.75m vertical median and 2m vertical/horizontal P90 gates; a failed alternate does not overwrite a verified pose.
- The scene carries its independent ground receipt and must be accepted by the normal stereo worker. UE only places it on JGD-orthometric regional terrain after distributed live ground controls agree without any applied height shift. It is rejected for the ellipsoid globe or a mixed terrain reference.

## Photo review layer (0.3.122)
When independently matched pixels and reciprocal stereo demonstrate a surface
but surveyed-height validation fails, original GSI imagery can produce a
distinct `visualOnly` mesh after normal optical checks. It retains its raw
height errors and evidence and is only drawn on the matching local JGD terrain.
It never supplies the recovery solver, registered roof/wall masks, shadows,
collision, terrain data, or save information. Existing independently measured
photo or laser results have priority. No missing face is filled with stock geometry.
A single uniform review display translation is permitted only when a distributed
set of live-area anchor observations shows a coherent quantitative discrepancy.
This does not correct the raw camera positions or raw heights. Ground contacts
and ownership are not guaranteed. The HUD and logs identify this review.
