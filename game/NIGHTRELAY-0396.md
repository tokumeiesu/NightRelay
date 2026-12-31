# Night Relay 0.3.396 — スタート画面刷新・読み込み高速化・操作不能修正・公共交通モデル統一

`0.3.395` の実機ログ（`game-20261224-164503-04c92a.log`）およびフィードバックに基づき、以下 4 点を根本改善しました。

## 1. スタート画面（プレイヤー選択）の根本刷新
- [NRStartupProfiles.inl](Source/NightRelay/NRStartupProfiles.inl):
  - 英語・標準 Slate の単列画面を廃止し、`NRSlateHUD::GetFont`（FreeType 日本語合成フォント）と `FSlateRoundedBoxBrush` を用いた **日本語 2 カラム構成のスタート画面** に全面刷新しました。
  - 左カラム「セーブデータから続ける」: スロットカード（`SLOT 1〜4`）・プレイヤー名・外見サマリ・目立つ「このデータで開始」ボタン・インライン確認付き「削除」ボタン。
  - 右カラム「新規プレイヤーを作成」: 名前入力欄（ダークスタイル）・顔/衣装/身長/体型セレクタ・「新しいゲームを開始」CTA ボタン。
  - 下部に基本操作ガイド（`WASD`/`E`/`V`/`U`/`K`/`M`/`Esc`）を配置し、遷移中は読み込みカードを表示します。

## 2. 読み込み速度・中盤フリーズの大幅改善
- 実機ログで確認された起動時の **29.69 秒停止**（`NRRiverTerrainRuntime`）と中盤の **12〜18 秒停止**（`NRRoadFixturesRuntime` の `UWidgetComponent` 大量生成・ログ大量出力）を解消しました。
  - [NRRiverTerrain.h](Source/NightRelay/NRRiverTerrain.h): 河床断面の探索上限を `12500→6000 cm`、ステップを `175→400 cm`、二分探索を `5→3 回` に最適化。
  - [NRRiverTerrainRuntime.inl](Source/NightRelay/NRRiverTerrainRuntime.inl): 分割レベル上限を `3→2`（頂点予算 `135k→90k`）へ調整し、10m セル単位の `ProfileCache` を導入。
  - [NRRoadFixturesRuntime.inl](Source/NightRelay/NRRoadFixturesRuntime.inl): オフスクリーン日本語標識 `UWidgetComponent` 上限を `96→24`、描画サイズ上限を `2048x168→1024x128`（フォント `32`）へ縮小し、毎標識の `Display` ログを `Verbose` 化。
  - [NRRoadPaintRuntime.inl](Source/NightRelay/NRRoadPaintRuntime.inl): 毎回の道路ペイントログを `Verbose` 化。

## 3. 操作不能（入力ロック・フォーカス喪失）の解消
- 実機ログでスタート画面後に `Viewport MouseCaptureMode` が `NoCapture` / `DoNotLock` のまま復帰していなかった問題を修正しました。
  - [NRStartupProfiles.inl](Source/NightRelay/NRStartupProfiles.inl) / [NRGameMode.cpp](Source/NightRelay/NRGameMode.cpp): `RestoreGameInput` を追加し、`OpenLevel(NRPlay=1)` 後の初回 Tick とメニュー終了時に必ず `SetInputMode(FInputModeGameOnly())`・`bShowMouseCursor=false`・移動/視点ロック解除・ビューポートフォーカス復帰を実行します。
  - [NRCharacter.cpp](Source/NightRelay/NRCharacter.cpp): `PossessedBy` で `height` / `build` / `skin` / `hair` / `cloth` を含む全外見設定を `ApplyAppearanceFull` で反映するよう修正しました。

## 4. 全公共交通機関へのユーザー提供モデルの適用
- `Downloads` にあった 2 つの ZIP を SHA-256 記録付きで `Data\UserModels\` へ展開し、バス・路面電車・電車・飛行機すべてをユーザーモデル対応にしました（Downloads の ZIP を削除してもビルド可能です）。
  - **バス (`bus`)**: `brisbane_city_scania_l94ub_bus_rhd_free.glb` (`ScaniaBus`)
  - **路面電車 (`tram`)**: `Tram_HessLighTram25/source/brisbane_metro.fbx` (`Tram`)
  - **電車 (`rail`)**: `Train_TransperthA/source/transperth_a_series_sketchfab.fbx` (`Train`)
  - **飛行機 (`aircraft`)**: `boeing_737-200_white.glb` (`B737`)
- [user_models_import.py](BuildAssets/user_models_import.py): `Tram`/`Train` を追加し、VRAM 肥大防止のため `Texture2D` の `max_texture_size` を `1024`（小型交通車は `512`）に制限しました。
- [NRTransitScene.h](Source/NightRelay/NRTransitScene.h): `bus`/`tram`/`rail` で `manifest.json` の実モデルを自動スケール・接地・向き補正付きで読み込み、旧キューブドアの重複表示を抑止（GC セーフな `TWeakObjectPtr` キャッシュ）。
- [NRTransportPawn.cpp](Source/NightRelay/NRTransportPawn.cpp): 飛行機で `B737` を読み込み（カメラ距離調整・自動スケール・接地）。
- [DefaultGame.ini](Config/DefaultGame.ini): `TramFolder` / `TrainFolder` を追記。
