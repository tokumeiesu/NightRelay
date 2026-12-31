# Night Relay 0.3.408 — マップ画面範囲 POI・道路中央線（オレンジ）/通行帯/右折レーン/幅員・建物はみ出し修正・公共交通モデル拡張・Lumen 警告解消

## 1. マップ画面範囲の店舗・施設一覧（`NRMapDirectory.h` / `NRMapDirectory.inl`）
- `PopulatePlaces()` の距離基準とフィルタをプレイヤー現在地から **現在のマップ表示中心（`ViewLat`, `ViewLon`）および画面表示範囲（`Zoom`）** に変更。
- 地図をパン・ズームすると `0.25s` 程度で自動更新され、ワープ先の目印（お店・駅/停留所・駐車場・施設/ランドマーク）を画面中央から近い順に一覧表示します（画面内に 0 件のときのみ「画面中央付近」へフォールバック）。

## 2. 道路標識ペイント・通行帯・右折専用レーン・幅員（`NRRoadRuntime.inl` / `NRRoadPaintRuntime.inl` / `NRGameMode.cpp`）
- **対向車線の中央線（オレンジ色）**: 2 方向道路（`!OneWay && Width >= 5.2m`）にソリッドのオレンジ中央線を描画。あわせて `NRRoadPaintRuntime.inl` で `M_NRAsphalt` シェーダーが `B=0.025 >= 0.014` のためオレンジ線を消していた不具合（`pigment = 0`）を `B=0` へ修正。
- **車両通行帯・外側線**: 広い 2 方向道路（4/6 車線相当）と広い一方通行道路（`OneWay && Width >= 5.8m`）に白破線の車線境界線・外側線を追加。
- **右折専用レーン**: 主要道路（`primary/secondary/tertiary/trunk/motorway`、`Width >= 8.2m`）の交差点手前に、白破線→実線の右折ポケット線・停止線・右折矢印ペイントを追加（日本式左側通行）。
- **幅員の適正化**: `RepairLegacyCrossSection` の最低幅員を引き上げ（高速 `10.5m`・幹線 `9.0m`・主要 `7.5m`・2 次 `6.8m`・3 次 `6.0m`・住宅 `4.8m`、一方通行最低 `3.6〜4.8m`）。

## 3. 道路・歩道への建物はみ出し修正（`NRDeckBuildingClearance.inl` / `NRGameMode.h/.cpp`）
- 平面自動車道＋歩道マージンを `GroundRoads` 空間グリッドにインデックス化し、建物中心が車道内に入る場合は除外、角や壁が車道/歩道にはみ出す場合は外側へ自動押し出し（`ResolveBuildingGroundRoads`）。

## 4. バス以外の公共交通機関モデル適用強化（`NRTransitScene.h` / `NRTransportPawn.cpp`）
- `NormalizeTransitMode()` を追加し、`train` / `subway` / `metro` / `monorail` → `Train`、`light_rail` / `lrt` / `streetcar` → `Tram`、その他 → `ScaniaBus` へ正規化（`Read()` での取りこぼしを解消）。
- 航空機に `B737` に加えて `B757` フォールバックを追加し、全長スケールを現実的な `2600 cm` に調整。各モデルの寸法ログを追加。

## 5. 画面左上の赤い Lumen 警告を解消（`DefaultEngine.ini` / `DefaultDeviceProfiles.ini`）
- `r.GenerateMeshDistanceFields=False` 環境で Lumen GI を有効にしていたことで出ていた警告を解消し、SSGI（`r.DynamicGlobalIlluminationMethod=2`）＋ SSR（`r.ReflectionMethod=2`）へ切り替え（VRAM 節約も維持）。

## ビルド・起動確認
- `NightRelayManager.exe` 相当のビルドパイプラインと `Runtime\windows\NightRelay.exe` でビルドおよび起動確認を実施します。
