# Night Relay 0.3.404 — クラッシュ修正 & 地形/メモリ/GPU 負荷の根本削減

`0.3.403` のクラッシュレポート（`UECC-Windows-5F1737D64B199FC6ACD8308FCC9477DE_0000`）および `0.3.402` のメモリ・GPU ログの徹底解析から、クラッシュと「異常に重くメモリを大量に食う」最大原因を特定し、根本修正しました。

> なお `0.3.403` のログで、キャラクター **Kara 全 14 パーツの読み込み・実寸化・接地**（`parts=14 rawH=1.667 scale=100.8000 footOff=0.00`）および `SOverlay` フォーカスエラー解消、高速増分ビルド（`build-cook-package` `273s`）の成功は確認済みです。

## 修正内容

### 1. 起動直後のクラッシュ修正（`Array.h:2196` エイリアシング Assert）
- **原因**: `NRRiverTerrainRuntime.inl` の `Split` が `Data.C[IA/IB/IC]` を参照渡しで受け取ったまま、`Data.Vertex()` による `Data.C.Add()` 再確保が発生し UE 5.8 の `TArray` エイリアシングアサートでクラッシュしていた。
- **対策**: `Split` / `Keyed` の頂点カラー引数をすべて値渡しに変更し、呼び出し前にコピーを確定。あわせて `Data.V.Num() - BaseVertices > 24000` 上限到達時に `break` で残りの三角形を捨てず、元の三角形をそのまま出力して地形の穴開きも防止。

### 2. 地形頂点数 **4,096,811 頂点 / タイル（約 458 MB）** の根本削減
- **原因**: クラッシュアサートに **`ArrayNum: 4096811`** が記録されていた。`NRRoadEarthwork.inl` が道路沿い地形セルを `MaxDiv = 32`（`33×33 = 1,089` 頂点/セル）まで、**2.4 mm 精度（`Partition(.24)`） / 1.2 mm 境界精度（`BorderDivision(.12)`） / 0.12 mm 差分判定** で細分化しており、1 タイルあたり CPU だけで約 `458 MB` + Chaos TriMesh + GPU バッファ + 影マップで数 GB を浪費し、ロード時間・フリーズ・メモリ消費の最大原因になっていた。
- **対策（`NRRoadEarthwork.inl`）**:
  - `MaxDiv`: `32 / 16` → **`4 / 2`**（最大 `25` 頂点/セル、理論上 **最大 ~43 倍削減**）
  - 許容誤差を車両サスペンションに適合する現実値へ調整（`NeedsFinerBed: 1.45→12.0cm`、`Partition: 0.24→6.0cm`、`BorderDivision: 0.12→4.0cm`、`FarN: 2.15→18.0cm`、`Changed: 0.012→1.5cm`）
  - `AddTerrainTile` に `NightRelay terrain tile built | section %d near=%d verts=%d tris=%d async=%d` ログを追加し、実機での削減量を直接検証可能に。

### 3. メモリ解放・上限の抜本強化（`18.9 GiB` 膨張対策）
- **原因**: 32 GB PC では `avail < 5500 MiB` までトリムが動かず、`ReleaseObjects` も `Reset()` でヒープバッファを保持したまま、`CompositePatches` は最大 `9` パッチまで常駐していた。
- **対策（`NRGameMode.cpp` / `NRCompositePolicy.h`）**:
  - `UsedMiB > 9000 || AvailMiB < 8000` で先回りのメモリトリムを開始（深刻時 `UsedMiB > 13000 || AvailMiB < 4000`、間隔 `20s`）。
  - `ReleaseObjects` で各種コンテナを `Empty()` して OS 側へ解放。
  - `CompositePatches` 上限を `9` → **`5`**（圧迫時 `3` / 深刻時 `2`）、`ObjectTiles` 可視保持を圧迫時 `3` / 深刻時 `2`、`GreenBits` 解放距離を `700m`（圧迫時 `450m`）へ短縮。
  - 実際に解放が発生した時のみ非同期 GC（`ForceGarbageCollection(false)`）を要求。

### 4. RTX 4060（8 GB VRAM）向け GPU/VRAM 設定の最適化 & NPC 負荷半減
- **`DefaultEngine.ini` / `DefaultDeviceProfiles.ini`**（Lumen GI・スクリーン空間反射の質感は維持）:
  - `r.GenerateMeshDistanceFields=False`、`r.Lumen.TraceMeshSDFs=0`（動的 `ProceduralMesh` での無駄な SDF 負荷を除去）
  - `r.LumenScene.SurfaceCache.AtlasSize=1024`（`2048` 比で VRAM/更新コスト 1/4）
  - `r.VolumetricFog=0`（大気表現は `ExponentialHeightFog` を維持しつつ VRAM/GPU を大幅削減）
  - `r.Shadow.Virtual.ResolutionLodBiasDirectional=1.0` / `Local=1.5`、`SMRT.RayCountLocal=1` / `Directional=2`（VSM ページプール溢れ対策）
  - `r.Streaming.PoolSize=1200`、`r.BloomQuality=3`、`r.ScreenPercentage=85`
- **`NRCharacter.cpp` / `NRPedestrianRuntime.h`**:
  - Kara の微小顔パーツ（目・歯・眉・まつ毛・LED）の `CastShadow` を無効化。
  - `SetLeaderPoseComponent` 追従パーツの `bCanEverTick=false`、NPC は `TickInterval=0.05f`（20Hz）化。
  - NPC 上限を `6` → **`3`** にして総スキン頂点数・ドローコールを半減。

## 次の操作
- **`NightRelayManager.exe`** から `0.3.404` のビルド・起動を行ってください（増分ビルドで高速反映されます）。
