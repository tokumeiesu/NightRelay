# Night Relay 0.3.393 — 実写系 3D モデル統合・実寸化・ドア/ワイパー/ライト/音/連動メーター・キャラメイク

`C:\Users\syumi\Downloads\フリーモデル` の Sketchfab Free Standard モデル（GLB）をビルド時に自動インポートするパイプラインと、実寸スケール修正・ドア開閉・ワイパー・ライト・サウンド・一人称スピードメーター連動・拡張キャラメイクを実装しました。

> 再配布安全のため、モデル本体はソース ZIP や `History/Versions` には同梱せず、UE 5.8 ビルド時にローカルのダウンロードフォルダーから直接読み込みます。

## 主な変更点

1. **ローカル Sketchfab GLB 自動インポート & 最適化ツール**
   - [user_models_import.py](BuildAssets/user_models_import.py) / [build.mjs](../manager/platform/build.mjs) / [DefaultGame.ini](Config/DefaultGame.ini)
   - `porsche_panamera.glb`（ドア・ワイパー・ステアリング・メーター・ライト・ホイール分離）、`kara_-_detroit_become_human.glb`（Mixamo 骨格・idle アニメ）、`brisbane_city_scania_l94ub_bus_rhd_free.glb`、`2015_suzuki_every.glb`、`2017_honda_n-box.glb`、`toyota_hiace_ambulance.glb`、`boeing_737-200_white.glb` を `/Game/NightRelayGenerated/UserModels/` へ自動インポートします（Nanite 無効）。
   - 超高ポリモデル（Alphard / Aqua / Harrier / Accord 等の 180万〜284万 tris）用に Blender 5.3 バッチ最適化スクリプト [optimize_user_models.py](BuildAssets/optimize_user_models.py) を同梱しました。

2. **実寸スケール修正 & ローポリ人体・車両の廃止**
   - **人**（[NRCharacter.cpp](Source/NightRelay/NRCharacter.cpp)）: カプセルを `HalfHeight=84cm`（身長約 168cm）へ正規化し、`Kara` を実寸スケーリングしてロード。ロード成功時は従来のローポリ人体（`Figure`）を非表示にします。
   - **車**（[NRPlayerRoadPawn.cpp](Source/NightRelay/NRPlayerRoadPawn.cpp)）: `Ride=66` / `BoxExtent=(204,86,44)` / 追従距離 `540` へ調整し、`Panamera` を全長約 465cm に実寸スケーリングしてロード。ロード成功時は従来のローポリ立方体パーツを非表示にします。

3. **ドア開閉・ワイパー・ライト・サウンド・一人称連動メーター**
   - **ドア開閉**: `E` キー乗降時に `DoorPivotFL` が `0° ↔ 58°` へ滑らかに回転し、ドア開閉音（`NRAudio::PlayDoorClunk`）が鳴ります。
   - **ワイパー**: `U` キーで `OFF → LOW → HIGH` を切り替え、左右ワイパー（`WiperPivotL`/`WiperPivotR`）が往復し、`NRAudio::PlayWiperSweep` が鳴ります。
   - **クラクション & エンジン音**: `K` キーで 2 和音ホーン（`NRAudio::PlayHorn`）。走行中は車速連動のエンジン音と FOV 変化が連動します。
   - **ライト**: `L` キー（AUTO / LOW / HIGH）、ブレーキ、後退に応じて実ライト（`HeadSpotL/R`, `TailGlowL/R`）が点灯します。
   - **一人称スピードメーター**（[NRGameMode.cpp](Source/NightRelay/NRGameMode.cpp)）: `X` キーの一人称視点時、Slate ベクター＆SDF でアナログ針＋デジタル `KM/H`・`RPM`・ギア（`P/D/R`）・ライト・ワイパー・ドア警告をリアルタイム表示します。

4. **拡張キャラメイク（[NRSessionStore.h](Source/NightRelay/NRSessionStore.h) / [NRSessionMenu.h](Source/NightRelay/NRSessionMenu.h) / [NRSessionMenu.inl](Source/NightRelay/NRSessionMenu.inl) / [NRSessionView.inl](Source/NightRelay/NRSessionView.inl)）**
   - `Esc → セーブとロード → キャラクター作成` に **身長（90〜110%） / 体格（90〜110%） / 肌トーン / 髪色 / 服カラー** を追加し、リアルタイムプレビューと `appearance-v2.json` 保存に対応しました。
