# Night Relay 0.3.385 — 白下地 UI バグ修正・VRAM 大幅削減

`0.3.384` の実機ログ（`game-20261224-124238-47a72e.log`）および UE 5.8 の `SlateCore` ソースから特定した 2 つの重大不具合を修正しました。

## 修正内容

1. **白下地に白い文字になる不具合を修正（[NRSlateHUD.cpp](Source/NightRelay/NRSlateHUD.cpp)）**
   - UE 5.8 の `FSlateDrawElement::MakeBoxInternal` は `FSlateBrush::TintColor` ではなく第 6 引数 `InTint` のみで塗りつぶすため、従来 `FLinearColor::White` を渡していたことで全カード・ボタン・キーキャップ・ピルが真っ白に塗られていました。
   - `InTint` に実際の背景色 `FillTint` を渡すよう修正し、枠線のみの要素（`Cmd.Color.A <= 0.001f`）も `bUseBrushTransparency = false` で白塗りせず枠線のみ描画します。

2. **フォントアトラスのパンク・毎 18 秒の 32MB 再ロードを解消（[NRSlateHUD.cpp](Source/NightRelay/NRSlateHUD.cpp)）**
   - 実機ログで確認された `Large atlases out of space; 2/1 Textures; frames since last flush: 720` の原因である浮動小数点フォントサイズを **2pt 刻み（8〜42pt）に量子化** し、フォントアトラスの肥大化と定期フラッシュを防止しました。
   - 複合フォントの不要な二重日本語フォールバック（`YuGoth` + `DroidSansFallback` 同時ロード）を削除しました。
   - `SBackgroundBlur` の半径を `8`、強度を `10 → 4` に軽減しました。

3. **VRAM 爆増・応答不能対策（[DefaultEngine.ini](Config/DefaultEngine.ini) / [DefaultDeviceProfiles.ini](Config/DefaultDeviceProfiles.ini)）**
   - 実機ログで確認された高 VRAM 設定を削減しました：
     - `MegaLights` 無効化（`r.MegaLights.EnableForProject=0`, `r.MegaLights.Allowed=0`）
     - `r.Shadow.Virtual.MaxPhysicalPages`: `4096 → 1024`（VSM VRAM 約 1/4）
     - `r.LumenScene.SurfaceCache.AtlasSize`: `4096 → 2048` / `CardTexelDensityScale`: `100 → 50`（Lumen VRAM 約 1/4）
     - `r.VolumetricFog.GridPixelSize`: `8 → 16` / `GridSizeZ`: `128 → 64` / `HistoryMissSupersampleCount`: `4 → 1`（Fog VRAM 約 1/8）
     - `r.Streaming.PoolSize=1500` / `r.Streaming.LimitPoolSizeToVRAM=1`（VRAM 上限自動制限）
     - `r.ScreenPercentage=85` / `r.Lumen.Reflections.Allow=0`（標準設定での負荷削減）
