# Night Relay 0.3.403 — キャラクター表示修正・RoadFormation/河川非同期化・公共交通の当たり判定と飛び越え解消

`0.3.402` の実機ログ（`game-20261224-200248-4644bb.log`）および `kara_-_detroit_become_human.glb` の Blender 解析に基づき、報告された 3 件の不具合を根本修正しました。

## 修正内容

### 1. 人間キャラクター（Kara）が表示されない問題を修正
- 原因: `0.3.402` ログに `Kara ... rawH=1.00 scale=168.0000` が記録されており、① 14 パーツ（頭・体・ジーンズ・シャツ・靴・手・目・眉・まつ毛・歯・髪など）のうち先頭の `Object_10`（頭部のみ）しか読み込んでいなかった、② `kara` のアーマチュアスケール `0.0067` により `GetBounds().BoxExtent.Z * 2.0 < 1.0` となり `168.0` 倍に拡大されて非表示化していた、③ `ApplyOutfit` が `UserCharMIDs` を上書きしていた、④ `NRHumanRig.inl` が NPC をローポリに戻していた。
- 対策（`NRCharacter.h` / `NRCharacter.cpp` / `NRHumanRig.inl`）:
  - 全 14 SkeletalMesh パーツ（`Icosphere` は除外）を `TWeakObjectPtr` キャッシュ付きで読み込み、`SetLeaderPoseComponent(GetMesh())` で骨格同期。
  - 全パーツ合算の `GetImportedBounds()` から身長（`168 cm` 基準）と足底オフセット `UserCharFootOffset` を算出（異常値 `< 0.05` / `> 5000` の場合はフォールバック体を隠さない安全ガード付き）。
  - `SetBoundsScale(8.f)` と `AlwaysTickPoseAndRefreshBones`（NPC は `OnlyTickPoseWhenRendered`）を設定し、カリングを防止。
  - プレイヤー・NPC ともに Kara を表示（一人称視点のみ非表示）。NPC は `PersonSeed` ごとに身長・体型・肌・髪・服の色をバリエーション化。
  - `ApplyOutfit` が `bUserCharVisual` の動的マテリアルを上書きしないようガード。

### 2. カクつき・停止（8〜15 秒フリーズ）の根本解消と非同期読み込み化
- 原因: `0.3.402` の `hitch guard` 警告はすべて **`RoadFormation`**（`15.1s` / `10.0s` / `11.4s` / `8.5s` / `12.8s` / `12.3s` / `12.7s`）で、`PrepareRoadPublication()` が `bUseAsyncCooking=false` のまま Chaos TriMesh をメインスレッドで同期ビルドしていた。さらに河川床生成（`NRRiverTerrainRuntime.inl`）で頂点ごとに `GroundHeight(true)` が 5 回呼ばれ、水面メッシュ生成（`NRRiverSections.inl`）も `NRRiver::localProfile` を未キャッシュで毎頂点呼んでいた（`L1087` の `12.59s` 停止要因）。
- 対策（`NRGameMode.h` / `NRGameMode.cpp` / `NRRoadFormation.h` / `NRRoadPublication.inl` / `NRRiverTerrainRuntime.inl` / `NRRiverSections.inl`）:
  - `AddTerrainTile` に `bAsyncCook` 引数を追加し、`RoadFormation` 準備タイル・初期中央以外の `StreamTerrain` タイル・遠方 `UpdateWaterVisual` リビルドで **`Mesh->bUseAsyncCooking = true`** を有効化。
  - `NRRoadPublication.inl` は `To->ProcMeshBodySetup` が非同期クック完了するまで旧地形を維持したまま待機するため、運転・歩行・カメラ操作が一切止まらず、地面抜けも発生しない。
  - `NRRiverTerrainRuntime.inl` で頂点色を既存三角形から補間して過剰な `GroundHeight` 呼び出しを撤去し、プロファイルキャッシュを `25m` セル化、分割上限を `36,000` 頂点に最適化。
  - `NRRiverSections.inl` に `25m` セルのプロファイルキャッシュを追加。
  - `M_Water` 検索結果を `TWeakObjectPtr` でキャッシュ。
  - メモリトリム開始閾値を `4500 MiB` → `5500 MiB` に前倒し。

### 3. バス等公共交通機関の当たり判定追加・他の車の飛び越え解消
- 原因: `NRTransitScene.h` の `Spawn()` が全メッシュを `NoCollision` にしてルートに当たり判定を持たせておらず、さらに `Ground()` が `ECC_Visibility` で車両・歩行者・駐車車を無視していなかったため、車の屋根を道路と誤認してバス・トラムが他の車の上へ飛び上がっていた。
- 対策（`NRTransitScene.h` / `NRLocalTransit.inl`）:
  - バス・トラム・電車ごとの実寸 `UBoxComponent` 当たり判定（`ECC_Vehicle`、`QueryAndPhysics`、`ECR_Block`、`ECC_Camera` は無視して乗車時カメラ崩れを防止）を追加。
  - `Ground()` が `APawn` / `NRStreetTraffic` / `NRTransitActor` / `NRUserTransit` / `NRLotVehicle` をスキップして路面のみを取得するよう修正。
  - 前方障害物スイープ `BlockedAhead()` を追加し、前方車両・歩行者がいる場合は滑らかに減速・停止してすり抜け/飛び越えを防止。
  - 1 フレームあたりの垂直段差クランプを強化（定時便 `<= 35cm`、ローカル便 `<= 45cm`）。

### 4. 起動 UI の非フォーカス警告解消
- `NRStartupProfiles.inl` で `SOverlay`（非フォーカス可能）に対する `SetWidgetToFocus` 呼び出しを除去し、`LogPlayerController: Error` を解消。

## ビルド・更新メモ
- 変更は C++ ソースのみのため、既存の `Data/BuildWorkspace/windows` と `UserModels` キャッシュ（2,750 アセット）を再利用した高速増分ビルドになります。
- **`NightRelayManager.exe`** から `0.3.403` のビルド・起動を行ってください。
