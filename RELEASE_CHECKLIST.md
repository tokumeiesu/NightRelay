# Night Relay Release Checklist (Phase E: \$0 Launch → Steam & EGS)

## A. Pre-Release Mandatory Checks (Before ANY Public Upload)
- [x] **Replace vehicle 3D models** in `Data\UserModels\` with your own original models (`kaorax.glb`, `kei_truck.glb`, `city_bus.glb`; legacy third-party car GLBs moved to `Data\UserModels_Backup_Original\`).
- [ ] **Final non-car model audit**: confirm redistribution rights for all remaining models in `Data\UserModels\` (especially `Train_TransperthA\textures\Copyright.png`, `kara_-_detroit_become_human.glb`, `boeing_*`, `brisbane_city_scania_*`).
- [ ] **Visual & FPS playtest**: launch `Runtime\launcher\NightRelayLauncher.exe`, test 1 regional pre-fetch end-to-end, press Play, verify `NRB2` textured buildings, continuous `mesh`, `structures.json` slabs, and zero `UVChannelData.bInitialized` ensures in `Logs\`.
- [ ] **Build Shipping package**:
  ```powershell
  $env:NIGHTRELAY_CONFIG='Shipping'
  node manager\platform\build.mjs build C:\Users\syumi\Documents\NightRelay windows C:\Users\syumi\Documents\NightRelay\SDK\UE\UE_5.8
  ```
- [ ] **Assemble standalone bundle** (includes `NightRelay.exe`, `tools\`, `node\`, embeddable Python 3.12 in `python\`, `python-libs\`, `living-479\`, `NightRelayLauncher.exe` + `ui\` + WebView2 DLLs, `THIRD_PARTY_NOTICES.txt`, `LICENSE`, `PRIVACY.md`):
  ```powershell
  node manager\platform\bundle-standalone.mjs C:\Users\syumi\Documents\NightRelay --out C:\NightRelayDist
  ```
- [ ] **OSS GitHub hygiene export** (verifies zero GPL-3.0 `msfs-exporter`, zero NC fetchers, zero secrets):
  ```powershell
  node manager\platform\export-oss.mjs C:\Users\syumi\Documents\NightRelay --out C:\NightRelayOSS
  ```

## B. Stage 1: \$0 Free Public Release (Stability Testing)
- [ ] **GitHub Open Source + GitHub Releases** (free; keep each release archive < 2 GiB, split if needed).
- [ ] **itch.io** (free; upload with `butler` for 2 GB+ delta updates).
- [ ] **Microsoft Store** (individual developer account is \$0, ID verification, no card required).
- [ ] **Game Jolt** (free).
- [ ] **Epic Online Services (EOS)** free developer testing (put credentials strictly in `%LOCALAPPDATA%\NightRelay\Online\eos-client.json`, never commit to git).

## C. Stage 2: Steam & Epic Games Store (\$100 USD each)
- [ ] Submit **UE5 Release Notification Form** at `https://dev.epicgames.com/portal` (required before public release; royalty-free under \$1M USD gross).
- [ ] **Steam Direct** (\$100 USD, recoupable > \$1k, 21-day wait):
  - Rebuild with `NIGHTRELAY_STEAM=1` and your assigned `NIGHTRELAY_STEAM_APPID` (480 is Spacewar test only).
  - Complete **AI Content Disclosure** (mention launcher key-art image if included).
  - Configure Steamworks launch option pointing to `NightRelayLauncher.exe --store=steam` (verify Steam Overlay attaches to child `NightRelay.exe`).
- [ ] **Epic Games Store** (\$100 USD, recoupable > \$1k):
  - Rebuild with `NIGHTRELAY_EOS=1`.
  - Complete free **IARC** age rating.
  - Ensure **achievements parity** and **PC crossplay** (EOS unified backend satisfies both Steam and EGS).
  - Configure launch option pointing to `NightRelayLauncher.exe --store=egs` (verify EOS Overlay attaches to child `NightRelay.exe`).
- [ ] Host optional lightweight `nr-patch-rules.json` on GitHub and set `NIGHTRELAY_PATCH_URL` for zero-rebuild data fixes.
