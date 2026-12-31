# Night Relay 0.3.384 — 全 UI ベース C++ Slate 移行・デザインシステム刷新

従来の `UCanvas`（生ポリゴン＋固定ビットマップフォント）によるピクセル・ジャギーと文字のボヤけを根本解消するため、全 UI 描画基盤（`NRDash::Paint`）を **純 C++ Slate パイプライン** へ移行し、合わせて意味色分離・アニメーション・設定画面・統一デザインを適用しました。

## 主な変更点

1. **C++ Slate UI レンダリング基盤の新設（[NRSlateHUD.h](Source/NightRelay/NRSlateHUD.h) / [NRSlateHUD.cpp](Source/NightRelay/NRSlateHUD.cpp)）**
   - `GEngine->GameViewport->AddViewportWidgetContent` 上にヒットテスト透過の `SNRCanvasHost`（`SBackgroundBlur` + `SNRVectorCanvas`）を常駐させ、全 `NRDash::Paint` 描画を GPU Slate 要素で描画します。
   - **GPU SDF 角丸・円・枠線**: `FSlateRoundedBoxBrush` により、2K / 4K 環境でもジャギーの無い滑らかな角丸・枠線・円を描画します（`BrushPool` で描画フレーム終了までの生存期間を確保）。
   - **アンチエイリアス線 & バッチ頂点**: `FSlateDrawElement::MakeLines(..., bAntialias=true)` と `MakeCustomVerts` により、斜め線・円リング・グラデーション・武器ホイールを滑らかかつ省ドローコールで描画します。
   - **FreeType 動的複合フォント**: 英数は `Roboto-Regular` / `Roboto-Bold`、日本語は Windows 標準の `YuGothM.ttc` / `YuGothB.ttc`（または `meiryo.ttc`）→ エンジン同梱 `DroidSansFallback.ttf` へフォールバックし、実解像度でシャープに描画します。`bBold` も実際に太字ウェイトが反映され、幅超過時は 78% 下限で `…` 省略します。
   - **本物のすりガラス**: `Esc` メニューおよび装備ホイール表示中のみ `SBackgroundBlur`（`BlurStrength = 10`）が背後の 3D 映像をリアルタイムにぼかします。

2. **デザインシステム刷新・意味色分離（[NRDashCanvas.h](Source/NightRelay/NRDashCanvas.h) / [NRGameMode.cpp](Source/NightRelay/NRGameMode.cpp)）**
   - 7 役を兼務していた `Rose` を分離し、`Aqua`（フォーカス／操作中）、`Safe`（Emerald：体力通常・駐車完了・ON）、`Gold`（注意・クレジット・目的地）、`Danger`（Signal Red：被弾・低体力・追跡中・終了確認）、`Lilac`（マイホーム・帰路）に整理しました。
   - 被弾フラッシュを 4 辺の 5px ベタ矩形から、四辺内側へのグラデーションビネットへ変更しました。
   - `ring()` / `arcRing()` バッチヘルパーを追加しました。

3. **メニュー・設定・武器ホイール・駐車ガイドの統一**
   - [NRSessionView.inl](Source/NightRelay/NRSessionView.inl): `Menu.Since` による 160ms ease-out スライド遷移を追加。設定画面の右パネルが「視点の感度」固定だった問題を解消し、選択中の項目ごとに専用スライダー・説明を切り替えるように変更。操作ガイドのキー表示を `D.keycap()` に統一し、マップ同心円をバッチ `ring()` 化しました。
   - [NRLoadout.inl](Source/NightRelay/NRLoadout.inl): 武器ホイールの 32 分割個別 `poly()` ループをバッチ `arcRing()` へ置換し、体力バーに `Safe` / `Danger` を適用しました。
   - [NRParkingGuide.inl](Source/NightRelay/NRParkingGuide.inl): 旧 `tag()` / `box()` / `Black` 枠を `card()` / `rrect()` / `pill()` に統一しました。
