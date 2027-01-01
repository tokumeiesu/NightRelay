# Small opaque photo facade patches (0.3.132)

Grounded photo review keeps roof and facade classification separate. A thin vertical camera-supported triangle must match one mapped building edge in position and orientation. It may survive without a reconstructed roof when the evidenced interval can be tied to independent ground. Clip the visible triangle and its RGB/UV to that interval: no texture from an adjacent building, no full footprint extrusion, and no guess that the observed strip represents the entire wall. The inferred continuation only goes down from the same observed strip, with a bounded distance and its own face role; Unreal independently checks and snaps valid base endpoints to live ground. Collision remains off.

Verified atlas texels, when available inside that same projected triangle, remain visible. Coverage masks control the choice of color, not mesh opacity. An uncovered atlas sample falls back to verified RGB from that same wall, not transparent or default white. An opaque material is required before a review panel can draw. Unknown geometry is reported as not observed, not as transparent or reconstructed.

References: ISPRS, https://isprs-annals.copernicus.org/articles/IV-2/209/2018/ ; Epic material properties, https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-material-properties .

