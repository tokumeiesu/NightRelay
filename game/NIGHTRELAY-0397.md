# Night Relay 0.3.397 — GTA6 強化アップデート（メモリ/反射/Blender 車両群/ドリフト/警察サイレン/ラジオ/スマホ UI）

「GTA6 風にするのに不足している要素 1〜4」をすべてまとめて実装し、Blender 5.3.1 による高ポリ車両軽量化パイプラインを稼働させました。

## 1. メモリ圧迫の緩和 & ハーフ解像度反射・Bloom の復帰
- [DefaultEngine.ini](Config/DefaultEngine.ini) / [DefaultDeviceProfiles.ini](Config/DefaultDeviceProfiles.ini):
  - `r.Lumen.Reflections.Allow=1`、`r.Lumen.Reflections.ScreenTraces=1`、`r.Lumen.Reflections.DownsampleFactor=2` で、ガラス・車体・湿った路面向けの軽量スクリーントレース反射を復帰しました。
  - `r.ScreenPercentage=90`、`r.Streaming.PoolSize=1800`、`r.Streaming.DefragDynamicBounds=1`、`r.BloomQuality=4` に調整。
- [NRGameMode.cpp](Source/NightRelay/NRGameMode.cpp):
  - 物理空きメモリを 15 秒周期で監視し、4 GiB 未満になった際（45 秒クールダウン）に遠方 `PhotoTiles`（2.5 km 超）の `GreenBits` を解放して GC を実行する自動トリムを追加しました。

## 2. ガラス・ファサード反射のシャープ化
- [architectural_materials.py](BuildAssets/architectural_materials.py):
  - 窓ガラスの `glazeRough` を `.035〜.32` に引き締め、Lumen スクリーントレース反射と夜間の室内光がくっきり映り込むよう調整しました。

## 3. Blender 5.3 軽量化パイプライン・一般交通実車化・ドリフト演出
- [optimize_user_models.py](BuildAssets/optimize_user_models.py):
  - 残りの全 11 モデル（`Alphard` / `Aqua` / `Harrier` / `Accord` / `Freed` / `Caravan` / `Twister300` / `GTR` / `Acty` / `Mercedes` / `B757`）を `Data\UserModels\Optimized\` へ自動デシメート＋1024px テクスチャ縮小するバッチに対応（キャッシュ済みスキップ付き）。
- [user_models_import.py](BuildAssets/user_models_import.py):
  - Blender で最適化済みの全 11 モデルを自動取り込み対象に追加しました（未最適化の超重モデルのみ安全にスキップ）。
- [NRPlayerRoadPawn.h](Source/NightRelay/NRPlayerRoadPawn.h) / [NRPlayerRoadPawn.cpp](Source/NightRelay/NRPlayerRoadPawn.cpp):
  - 一般交通・駐車車両（`FNRStreetCar::Build` / `Parked`）を、取り込まれたユーザー車両群（Every / N-Box / Ambulance / Alphard / Aqua / Harrier / Accord / Freed / Caravan / Twister 300 / GT-R / Acty / Mercedes）へ自動割り当て（実車寸法へ正規化・GC セーフな `TWeakObjectPtr` キャッシュ・フォールバックあり）。
  - 急旋回・ハンドブレーキ走行時にタイヤスキール音（`NRAudio::PlayTireSkid`）と軽量プール型の後輪タイヤ煙を追加しました。

## 4. 警察サイレン追走・カーラジオ・GTA 風スマホ UI
- [NRAudio.h](Source/NightRelay/NRAudio.h):
  - `PlayTireSkid`、`PlayPoliceSiren`（空間音響・サイレン交互切替）、4 局シンセ・カーラジオ（`OFF` / `NIGHTWAVE FM` / `TOKYO LO-FI` / `HIGHWAY PULSE` / `WEATHER & NEWS`）を追加。
- [NRActionRoad.cpp](Source/NightRelay/NRActionRoad.cpp):
  - 警察車両の赤青パトライトを夜間向けに強化（`14000` / 半径 `900`）し、追跡中はサイレン音を空間再生します。
- [DefaultInput.ini](Config/DefaultInput.ini) / [NRVehicleController.cpp](Source/NightRelay/NRVehicleController.cpp):
  - **`O`**: カーラジオ局切替、`Z`: スマホ UI 開閉（非ブロッキングなので運転中も操作可能）。
  - 運転中の **`K`** が記録画面に奪われてクラクションが鳴らなかった不具合も修正しました。
- [NRGameMode.h](Source/NightRelay/NRGameMode.h) / [NRGameMode.cpp](Source/NightRelay/NRGameMode.cpp):
  - 右下に C++ Slate 製の非ブロッキング **スマホ UI**（時計・手配度・ラジオ表示・配車/地図/ライト/ワイパー/セーブ一覧・状況連動の街ニュース）と、画面右上のラジオ再生バッジを追加しました。
