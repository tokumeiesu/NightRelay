# Night Relay 0.3.456 — 橋境目シーム解消・国道歩道統一（橋＝地形原則）・コンクリート護岸の煉瓦誤適用修正

## 原因と全地域共通の構造修正
1. **川岸の垂直煉瓦テクスチャ & 鋸歯状の土砂くさび解消** (`NRRiverSections.inl`, `NRRiverTerrainRuntime.inl`, `NRGameMode.cpp`, `NRRoadScenery.inl`):
   - `M_NRStreetKit` は頂点カラー `Alpha=0.6` を歩道の赤煉瓦インターロッキング（`paver`）として描画していたため、`WallBot`/`WallTop`/`Coping`（`.6f`）および `Slab`（`.6f`）が煉瓦模様になっていた。すべて `Alpha=1.0f` の打ちっぱなしコンクリートへ修正。
   - 護岸壁面を川側 `48cm` へ露出配置し、笠石幅 `210cm`・背面スカート `260cm` へ拡張。
   - `TerrainTiles` と `NearPhotoMesh` の双方で、岸辺（`Wet` 境界を跨ぐ三角形）のみ適応的に追加分割（`Level=2`）し、対岸の鋸歯状砂くさびを大幅に縮小。
2. **橋境目の傾斜タイル・赤煉瓦漏れ・ピンチ三角形・路面突き抜け解消** (`NRRoadEarthwork.inl`, `NRRoadRuntime.inl`, `NRRoadScenery.inl`, `NRStreetMedian.inl`, `NRRoadFixturesRuntime.inl`, `NRRoadCorridor.h`):
   - `NRRoadEarthwork.inl`: 橋台 seam（`OutAlong=0`）の天井オフセットを `0cm` → `-18cm`（外側 `14m` で `0cm`、橋内側 `2.8m` で `-56cm` へ連続接続）へ是正し、橋端で地形三角形がアスファルトを突き抜ける現象を解消。
   - `NRRoadRuntime.inl`: 並列分離橋の端部がずれている区間（例: 玉江橋の 12m ズレ）で `PairedDeck` の床版が相手端点へピンチしていた問題を修正（直交投影）。`DeckConc` と `NRStreetMedian` の `TramBed` をともに平滑コンクリート（`Alpha=1.0f`、ブロック目地除去）へ統一し、短区間（`<150cm`）のガードレール残り歯もペアリング下限 `20cm` 化で解消。
   - `NRRoadScenery.inl` / `NRStreetMedian.inl`: 並列橋を `bLowDeck` 付きで相互認識させ、橋端ズレ区間での傾斜 `TramBed` や中央帯への赤煉瓦歩道漏れを遮断。
   - `NRRoadFixturesRuntime.inl`: `SampleBridgeDeckForRail` の `EndGap` を `1400cm` → `180cm` へ引き締め、橋手前 14m からの軌道せり上がりを抑止。
3. **「橋を地形の一つとして扱う」太めの国道歩道の共通ルール化** (`NRRoadCorridor.h`, `NRRoadRuntime.inl`, `NRRoadScenery.inl`, `NRGameMode.h`):
   - `FSpan` で `Motorway`（自動車専用高速）と `Trunk`（一般国道）を分離。従来 `R.Fast` で一括除外されていた一般国道に地上・橋上とも歩道を生成。
   - 共通関数 `NRRoadCorridor::NationalSidewalkWidthCm()` を導入し、一般国道・幅員 `>=6.8m` の幹線道路・`>=9.0m` の道路の外側端に `1.65–2.40m` の連続歩道を配置。
   - 橋上では既存 `footway` 並走や中央帯側を自動除外した上で、`FDeck` が当たり判定付き `+12cm` コンクリート歩道床版と外側高欄・縁石を一体化生成し、`NRRoadScenery` が同じ舗装・点字誘導ブロックを地続きで描画。
