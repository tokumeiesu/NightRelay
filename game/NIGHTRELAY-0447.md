# Night Relay 0.3.447 — 川範囲の安定化・橋上の鋸歯隆起＆急勾配解消・車両通行帯の白線修正

## 変更内容

1. **プレイヤー位置で川の範囲が変わる不具合の根本修正 (`NRRiverTerrain.h`, `NRRiverTerrainRuntime.inl`, `NRRiverSections.inl`, `NRGameMode.cpp`, `NRStreetRiver.inl`)**
   - `NRRiverTerrainRuntime.inl` が `Data.V.Num() - BaseVertices <= 24000` でタイル途中の川掘り下げを打ち切っていた問題を解消。タイル全体の `Refined` 数から `Detail`（`1` または `0`）を一律決定し、`Detail == 0` でも**全頂点に確実に川底掘り下げを適用**。
   - `ProfileCache` が 25m ブロックごとに先着頂点の `fraction`（岸〜中央割合）を固定していた問題を分離。水面高（`level` / `width`）は生 DEM＋世界座標 20m セル中心で決定論的に計算し、`bankFactor` は各頂点で隣接ポリゴン境界（内部シーム）を考慮して滑らかに算出。
   - `EvalRawDEM` により `LocalRoadGrade` やプレイヤー位置に依存せず生 DEM 基準で川底・水面を統一。
   - `UpdateWaterVisual()` で `RoadFormation->bCollect` 実行中に水だけ先に確定していた競合を解消。
   - `NRStreetRiver.inl` で `RiverBedsApplied` 済みの幅 4m 以上の河川にプレイヤー中心の補助リボンが重複しないよう抑制。

2. **川上の橋の鋸歯状の盛り上がり＆急勾配ハンプの解消 (`NRRoadEarthwork.inl`, `NRViaduct.inl`)**
   - `NRRoadEarthwork.inl` の河川ポリゴン境界の急激な `return Base` 切替を `140..800 cm` の滑らかなイージングに緩和し、河川セルの分割上限を `Div = 4` に揃えて鋸歯状スパイクを抑制。
   - `NRViaduct.inl` で `mapped-bridge-flag` の急勾配・低高度橋（`Grade <= 1`, 勾配 > 8.5%）が DEM 高値と `rise` を二重加算していたハンプを両岸アバットメント間で平滑化。

3. **車両通行帯の白線（破線）修正 (`NRRoadRuntime.inl`)**
   - 橋梁（`Road.Deck`）にも `Markings()` を適用し、`ContactAt(Slice(T), T, Y).Z + 2.1` で橋面に追従。
   - 分割された短いカーブ区間（1.2m〜）にも `HasChain` 位相合わせで途切れず破線を描画。
   - `DividedMedianSide` ペアリングに橋梁（同一/隣接 `Grade`）を含め、一方向（`5.2m〜`）/ 対面 4・6 車線（`9.6m〜` / `13.8m〜` または `DeckLanes`）の破線閾値を整備。
