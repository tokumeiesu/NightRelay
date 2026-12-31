# Privacy Policy — Night Relay

Last updated: 2026-12-31

## 1. Data Collected by the Developer
Night Relay does **not** operate developer-run analytics, advertising trackers, or telemetry servers.
When you play offline or in standalone mode, the developer receives **no** personal information, location history, or gameplay logs.

## 2. Direct Open-Data Requests
To stream real-world 3D buildings, roads, and elevation directly to your PC without registration or developer-hosted servers, the game and launcher send HTTPS requests directly to public open-data providers (for example: PLATEAU/MLIT, 3D BAG, swisstopo, Berlin GDI, Bavaria BVV, NYC OpenData, IGN France, USGS, Environment Agency UK, LINZ, Overture/AWS S3, Geofabrik OSM, Copernicus DEM, JAXA Earth API, and Natural Earth).

- Those requests contain standard network metadata (your **IP address** and HTTPS User-Agent) and the **geographic bounding box / tile coordinates** (`z=14`) of the area being loaded or pre-fetched.
- Each external provider's own privacy policy governs how it logs HTTP access.
- All downloaded/converted assets and settings remain stored locally on your device under `%LOCALAPPDATA%\NightRelay` (or your selected portable directory).

## 3. Optional Online Services (EOS / Steamworks)
When you explicitly run a build with **Epic Online Services (EOS)** or **Steamworks** enabled and sign in:
- Authentication, friends/overlay, achievements, and multiplayer lobbies are processed by Epic Games, Inc. or Valve Corporation under their respective privacy policies.
- EOS client credentials are never committed to the open-source repository.

## 4. Local Cache Deletion
You can clear cached world data at any time from the launcher's cache button or by deleting `%LOCALAPPDATA%\NightRelay\World`.

## 5. Contact
For privacy inquiries, open an issue on the official Night Relay repository or contact the maintainer listed on the store page.
