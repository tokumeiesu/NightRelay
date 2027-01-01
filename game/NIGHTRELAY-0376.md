# Night Relay 0.3.376 改善まとめ

## 適用した改善

1. **自動容量整理の ENOENT 復旧（[manager/platform/storage-policy.mjs](../manager/platform/storage-policy.mjs)）**
   - `Downloads` 上の自動バックアップフォルダーが手動削除された場合でも、`ENOENT` で永続的に失敗せず新しいポリシー所有フォルダーを安全に再初期化するよう修正しました。既存の別フォルダーは引き続き採用しません。

2. **VSM オーバーフロー対策と Windows 描画プロファイル（[Config/DefaultDeviceProfiles.ini](Config/DefaultDeviceProfiles.ini) / [Config/DefaultEngine.ini](Config/DefaultEngine.ini)）**
   - Windows 用 `[Windows DeviceProfile]`（SMRT レイ数、VSync、60fps 上限）を追加しました。
   - `[SystemSettings]` に `r.Shadow.Virtual.NonNanite.IncludeInCoarsePages=0`、`r.Shadow.Virtual.Cache.MaxDynamicPageInvalidateDistance=15000` 等を追加し、`ProceduralMeshComponent` 多用時の VSM ジョブキュー負荷を抑えます。

3. **専用ログカテゴリ分離と不要な再処理の抑止（[Source/NightRelay/NRLog.h](Source/NightRelay/NRLog.h) / [NRLog.cpp](Source/NightRelay/NRLog.cpp) / [NRGameMode.cpp](Source/NightRelay/NRGameMode.cpp)）**
   - `LogNightRelay` / `LogNightRelayWorld` / `LogNightRelayPerf` を定義しました。
   - 建物 1 棟ごとに出力されていた同期 `LogTemp`（`building outcome` / `missing building audit` / `independent local foundation` / `provisional building draw`）を `LogNightRelayWorld` の `Verbose` レベルへ下げ、通常プレイ時のディスク書き込みとログ肥大化を抑制しました。
   - 結果が変わらない空タイル／再試行の `CompositeRetry` 間隔を 15秒 → 180秒、120秒 → 300秒、30秒 → 60秒に延長しました。

4. **アセット依存ゼロのプロシージャル音響基盤（[Source/NightRelay/NRAudio.h](Source/NightRelay/NRAudio.h)）**
   - 既存の `NRFirearms.inl` と同じ `USoundWaveProcedural` 方式で、UI 操作音、足音（舗装／草土／水／室内）、店舗自動ドアチャイム、無線キュー（スケルチ・章ジングル・カセットクリック）、速度連動エンジンパルスを実装しました。
   - メニューのカーソル移動・決定・キャンセル・無線通信応答に効果音を接続しました。

5. **UI 日本語統一と設定画面の拡充（[NRGameMode.cpp](Source/NightRelay/NRGameMode.cpp) / [NRTransitBoarding.inl](Source/NightRelay/NRTransitBoarding.inl) / [NRVehicleController.cpp](Source/NightRelay/NRVehicleController.cpp) / [NRSessionMenu.h](Source/NightRelay/NRSessionMenu.h) / [NRSessionMenu.inl](Source/NightRelay/NRSessionMenu.inl) / [NRSessionView.inl](Source/NightRelay/NRSessionView.inl)）**
   - 英語のまま混在していた `ClientMessage` 36 箇所を日本語に統一しました。
   - 設定メニュー（`display-v1.json`）に **音量（0〜100%）** と **描画品質（軽量 / 標準 / 高）** を追加し、保存・起動時反映・即時反映に対応しました。

## 今後の推奨事項（Windows UE 5.8 実機作業）
- この改善ツリー（`BuildWork/relay-improvements-0376`）を Windows の Unreal Engine 5.8 でビルドして、VSM 警告の消失・FPS・音声再生・設定メニュー表示を実機確認してください。
- Cドライブの空き容量確保のため、Manager の自動容量整理が復旧した後、不要な古い `BuildWork/`・`Releases/`・`Logs/` を整理してください。
