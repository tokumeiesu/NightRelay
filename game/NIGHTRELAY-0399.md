# Night Relay 0.3.399 — ユーザーモデル未反映の根本修正・カクつき分離・メモリ解放刷新・UI 自動撮影 QA

`0.3.398` の実機ログ（`game-20261224-184924-cfd4fb.log`）とパッケージ済み `Releases\UE-0.3.398-windows-f464dcdeefc6287a283f30ac` の検証から、報告された 4 課題の直接原因をすべて特定して修正しました。

## 1. ユーザー指定モデルが一切表示されていなかった原因と修正
- **原因**: `+DirectoriesToAlwaysCook=(Path="/Game/NightRelayGenerated")` は `.uasset` のみを cook し、`manifest.json` をパッケージへコピーしないため、`Releases` 内に `manifest.json` が **0 件** になっていました。その結果、全ローダー（車・人物・バス・路面電車・電車・飛行機・一般交通）が `false` を返してフォールバックしていました。
- **修正**:
  - [NRUserModels.h](Source/NightRelay/NRUserModels.h)（新規・統一ローダー）: ① NonUFS ステージされた `UserModelsManifest/manifest.json` → ② 既存 `UserModels/manifest.json` → ③ **cook 済み `AssetRegistry.bin` 直接スキャン** の 3 段フォールバックで確実に読み込み、結果と読込経路をログ出力します（生ポインタ保持なし）。
  - [NightRelay.Build.cs](Source/NightRelay/NightRelay.Build.cs): `AssetRegistry` 依存を追加。
  - [DefaultGame.ini](Config/DefaultGame.ini) / [build.mjs](../manager/platform/build.mjs): `manifest.json` を `UserModelsManifest` として NonUFS ステージ。
  - [NRCharacter.cpp](Source/NightRelay/NRCharacter.cpp) / [NRPlayerRoadPawn.cpp](Source/NightRelay/NRPlayerRoadPawn.cpp) / [NRTransitScene.h](Source/NightRelay/NRTransitScene.h) / [NRTransportPawn.cpp](Source/NightRelay/NRTransportPawn.cpp): すべて `NRUserModels::Find` へ移行し、一般交通は初回スパイク防止のため **1 車種ずつの遅延ロード** に変更。

## 2. カクつき（10〜21 秒停止）の根本修正とエラー/遅延隔離
- **原因**: 実機ログで **`NRRoadPaintRuntime.inl` の横断歩道投影処理が毎フレーム 10〜21 秒停止** し（内側ループに時間制限なし＋0.05 秒ごとに 1 MB JSON を再読込・再 SHA-256）、さらに同期 `CollectGarbage` が **16.47 秒停止** させていました。
- **修正**:
  - [NRRoadPaintRuntime.inl](Source/NightRelay/NRRoadPaintRuntime.inl): 制限時間を `4ms` に短縮し、`ObjectTiles` / `RoadVisuals` / 三角形ループ内部でも中断チェックを追加（1 ティック最大 2 件）。JSON パース結果をキャッシュして再読込・再ハッシュを解消し、継続ポーリングを `0.05s → 0.35s`、完了後を `8.0s` に延長。
  - [NRGameMode.cpp](Source/NightRelay/NRGameMode.cpp): 7 つの非必須サブシステムに **適応型サーキットブレーカー（`RunGuarded`）＋負荷時ラウンドロビン** を導入。`25ms` 超で `1s`、`100ms` 超で `4s` 自動バックオフし、1 機能の遅延や異常データで運転・視点・UI 全体が止まらないようにしました。

## 3. メモリ管理の根本改善（20.6 GiB / 空き 601 MiB 対策）
- **原因**: `ObjectTiles`・`CompositePatches`・`GreenBits`（近距離）に距離解放処理が存在せず、さらに `CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS)` が同期停止を引き起こしていました。
- **修正** ([NRGameMode.cpp](Source/NightRelay/NRGameMode.cpp)):
  - `GreenBits` を通常時 `1100m` 超・逼迫時 `600m` 超で解放。
  - 空き物理メモリ `4.5 GiB` 未満（深刻時 `2.5 GiB` 未満）では、遠方の `ObjectTiles`（最寄り `4` / 深刻時 `3` タイルのみ保持）と `CompositePatches`（最寄り `5` / 深刻時 `3` のみ保持・メッシュ Actor 破棄含む）を実際に解放。
  - 同期 `CollectGarbage` を **非ブロッキング `GEngine->ForceGarbageCollection(false)`** に置換。

## 4. UI 自動スクリーンショット QA モード（`-NRUIShots` / `nr.CaptureUI`）
- [NRHUDCapture.cpp](Source/NightRelay/NRHUDCapture.cpp) / [NRGameMode.cpp](Source/NightRelay/NRGameMode.cpp):
  - `NightRelay.exe -NRUIShots` 起動（またはコンソール `nr.CaptureUI`）で、`C:\Users\syumi\Documents\NightRelay\Logs\QA\` へ以下を自動保存します：
    - `01_startup.png`（スタート画面）
    - `02_hud_foot.png`（徒歩 HUD）
    - `03_phone_ui.png`（スマホ UI）
    - `04_settings_menu.png`（設定・ポーズメニュー）
