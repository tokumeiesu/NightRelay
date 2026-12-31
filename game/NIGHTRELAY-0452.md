# Night Relay 0.3.452 — 装飾/電停の再構築ループ停止・大波止電停の適合修正・埋め込み軌道コミットログ

## 変更内容
1. **`NRRoadScenery.inl`**: `StreetScenery` の `Signature` から建物扉・写真・周辺情報など道路形状と無関係な要素を除外し、進行中の道路外更新で歩道・軌道が再構築されないよう修正。`PendingRail` のアトミックコミットをメッシュ有無にかかわらず確実に実行しログ出力。
2. **`NRRoadFixturesRuntime.inl`**: `RoadFixtures` の再ビルドを実データ更新・移動・初回 `StreetScenery` 公開時に限定し、12秒コアレスを導入して `0.3.451` で残っていた約10秒周期の再構築を停止。
3. **`NRStationPlatform.inl`**: 長崎の勾配区間・複線電停（大波止など）向けに `Tram` の傾斜/高低差許容（`Tilt>=0.84`, `dz<=55cm`）・コンパクト余白（`Gap=115cm`, `OtherRail=28cm`）を調整し、除外時の理由ログを追加。
