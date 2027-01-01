# County raw LAS evidence intake
Download a single chosen ZIP using the [official map](https://opennagasaki.nerc.or.jp/map.html), not from guessed URLs. Observe the [usage terms](https://opennagasaki.nerc.or.jp/termsofservice.html), verify any resource-specific exceptions, and retain agency, resource name, URL, capture year and SHA-256 separately. Official selection for Tokitsu target 32.84118673,129.83734574 is 01KE5744 (304.39 MB shown). No provider data are bundled.
Example (project's existing LAS/GDAL Python):
`python game/tools/nagasaki_las_audit.py 01KE5744.zip --sha256 <download-sha256> --sheet 01KE5744 --tile 112808 52864 --dem <matching-dem1a.png> --footprints <matching-world-composite.json>`
The optional CRS override is for documented provider-supplied metadata only, never a guess. A self-computed digest prevents unintended substitution across runs, but is not an independent provider signature. LAS header quantization is not absolute survey accuracy. Missing/empty RGB is not photographic evidence. Height samples inside building-class footprints are separate from proof of a roof shape, facade, absolute datum or reconstruction readiness. Ground residuals compare the LAS class-2 ground to the aligned terrain model without modifying either. The report cannot change production geometry or lift its confidence gate. The uncompressed LAS is temporary and is not duplicated in the game or delivered package.

## Locally acquired official survey surface, 0.3.134
Open Nagasaki (https://opennagasaki.nerc.or.jp/terms.html?20240228=) provides
JGD2011 / Japan Plane Rectangular CS I LAS under CC BY 4.0. An explicitly
downloaded official LAS or ZIP remains outside the distributed game. Authenticate
the local file SHA-256 against the download receipt, pass its sheet ID and
coordinate-matched composite plus GSI DEM, and use the existing managed geo Python.

    node game/tools/nagasaki-lidar.mjs --import-official-las WORLD ARCHIVE SHA256 SHEET X Y DEM COMPOSITE

Only matching points inside the tile are admitted. For unclassified returns,
select compact low-percentile groups outside mapped structures using point geometry
alone. The spatial holdout cells are not used as fit anchors, and independently
acquired DEM must meet the absolute residual gate. Ground samples and original
classification are distinct. No arbitrary vertical shift, no simulated wall RGB,
no catalogue/header counted as real geometry, and no network-heavy automatic
archive download as the player moves. Retain the original only as separately
managed source; the derived cache is size bounded and carries the archive
identity and provider attribution. A previously verified AIST cache is not overwritten.
