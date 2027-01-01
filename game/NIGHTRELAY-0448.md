# Night Relay 0.3.448 — 車両通行帯の統一描画・川岸のプレイヤー位置依存解消・コンクリート護岸・橋上路面電車の平坦化

## 変更内容

1. **車両通行帯（白破線）と中央線（オレンジ）の消失・出現問題の根本修正 (`game/BuildAssets/generate.py`, `NRRoadRuntime.inl`, `NRRoadPaintRuntime.inl`)**
   - 路側帯のみが `M_NRAsphalt` シェーダー内で描画され、車両通行帯が別メッシュ `M.Paint`（`M_NRPortrait` 布/肌マテリアル、+2.1cm 浮遊）および 3 秒ポーリングの `NRRoadPaintRuntime.inl`（`RoadPaintSurface` を破棄・再生成）の二重系統になっていた問題を解消。
   - `RoadData.a`（線形 1 バイト、`bSRGBConversion = false`）に車線モード（対面／分離帯左／分離帯右／一方通行）と車線数を格納し、`ASPHALT_SHADER` 内で `fwidth` アンチエイリアス付きの白破線（3m/3m）・オレンジ中央線・分離帯内側オレンジ線を路側帯と同一パスで描画。
   - `NRRoadRuntime.inl::Markings()` の重複フローティング描画を廃止し、`NRRoadPaintRuntime.inl` から重複する `LaneApprox` / `OpposingApprox` / `OpposingDeck` を除外（停止線・横断歩道・ゼブラ・導流帯は維持）。

2. **プレイヤー位置によって川岸が変わる不具合の根本修正 (`NRRiverTerrain.h`, `NRRiverTerrainRuntime.inl`, `NRRiverSections.inl`, `NRGameMode.cpp`)**
   - 根本原因：`PollNearPhoto()` が生成する `257m × 257m` の `NearPhotoMesh`（玉江橋のすぐ横 `E = 257.17m` に z17 境界 `112820/52906` ↔ `112821/52906` が存在）が `NRRiverTerrainRuntime.inl` を通らず未掘削の生 DEM + 2cm で川を覆っていた。
   - `NRRiver::ReachField` を追加し、タイル単位で隣接 `riverSections` の水面高を 24+8 回ラプラシアン平滑化（隣接 20m セル間の最大 2m 段差を解消）。
   - `TerrainTiles`・`NearPhotoMesh`・`WaterVisual`・護岸すべてが同じ `ReachField` と生 DEM を参照するよう統一。`NearPhotoMesh` にも同一の川底掘削を適用。
   - `void rescue` が水泳中プレイヤー（`InWater()`）および `SwimSurface` 上を誤って陸へ戻していた問題を修正。

3. **川両岸の垂直に近いコンクリート護岸の導入 (`NRRiverSections.inl`, `NRGameMode.cpp`)**
   - `riverSections` の外側境界（内部シームを除外）に沿って、水面下 -1.65m から天端までのほぼ垂直なコンクリート護岸（`M_NRStreetKit`、喫水線付近の濡れ暗色グラデーション＋天端の笠石キャップ・背面スカート付き）をタイル固定で生成。

4. **橋上の路面電車高架化・橋の起伏・並走歩道橋の平坦化 (`NRRoadFixturesRuntime.inl`, `NRRunningTrack.inl`, `NRViaduct.inl`)**
   - 玉江橋等の路面電車区間（`bStreetRail`, `grade=1`）が `Alt()` で +5.55m 持ち上げられ単独の高架橋脚上に描画されていた問題を解消。並走する上下道路橋（`Deck`）を検出して橋面高さへフラットに着座させ、橋桁と同じ厚みのフラットな軌道敷スラブを両車道間に接続（高架橋脚・単独スラブを抑制し架線高も路面電車基準 5.25m に統一）。
   - `NRViaduct.inl` の低高度橋判定から `!Road.InferredDeckHeight` 制約を外し（玉江橋が `inferred-layer-clearance` だったため未適用だった）、`Rise <= 360cm`・`Grade <= 1` の橋を両岸アバットメント間で平坦化。
   - 道路橋に近接並走する `footway` 橋梁（玉江橋両脇の `rise=5.3m` 歩道橋）を隣接車道橋 + 14cm の歩道高さに揃え、Google ストリートビューのようなフラットな橋梁構成へ統一。
