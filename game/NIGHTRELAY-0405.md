# Night Relay 0.3.405 — Kara 141m 吹き飛び修正・埋没/灰色空間からの自動脱出・VSM 負荷軽減

`0.3.404` で **クラッシュ解消・`LoadMap` `46.67s → 2.36s`（約 20 倍高速化）・起動時メモリ `8,211 MiB → 2,469 MiB`（約 3.3 倍軽量化）・`hitch guard` 0 件・地形頂点数 `4,096,811 → 228,237`** が実機ログ（`game-20261224-203722-8a387e.log`）で確認できました。

一方で報告された「プレイヤーが見えず、灰色の空間の中で、外に出ようと移動すると歩道のオブジェクトが動いた」原因を解析し、以下を根本修正しました。

## 原因と修正内容

### 1. Kara が **141 m 吹き飛んで非表示** になる不具合を修正（`NRCharacter.h` / `NRCharacter.cpp`）
- **原因**: `kara_-_detroit_become_human.glb` は親ノードに `0.01 × 0.66667 = 0.006667` のスケールを持ちながら、`idle` アニメーションの `mixamorig:Hips_01` トラックに **`139.78` 単位** の未スケール位置オフセットが記録されています。`UserCharBaseScale = 100.8` の状態で `PlayAnimation(IdleAnim, true)` を再生したため、**ボーン位置が `139.78 × 100.8 ≒ 141 m` 吹き飛んでプレイヤーカプセルから消えていました**。
- **対策**:
  - `UserCharBaseScale > 10.f` の場合は未スケール GLB `IdleAnim` の直接再生をスキップ（今後 Blender でスケール 1.0 ベイク済みモデルを用意するまでは安全に基準姿勢を使用）。
  - 起動 `0.25s` 後に全 14 パーツの `Bounds`（`BoundsScale` 除外）を統合して実測ログ出力（`NightRelay character bounds check`）し、カプセルからのズレ `> 250 cm` または高さ異常（`Extent.Z < 20` / `> 250`）を検知した場合は **自動で関節付き `Figure` へフォールバック** してプレイヤーが絶対に消えないように保護。

### 2. 地下落下・建物内スポーンによる「灰色の空間」からの自動脱出（`NRGameMode.cpp`）
- **原因**: 従来の `Tick` 境界クランプは X/Y のみで Z 方向（地面より下への落下）を救出せず、またスポーン/ワープ地点が建物内部と重なる場合も外へ逃がす処理がありませんでした。非同期クック中タイルや建物内スポーンでは、灰色空間の中から地面/歩道裏が見えて移動時に歩道が動いて見える状態になります。
- **対策**:
  - `P.Z < GroundHeight(P.X, P.Y) - 100.` を常時検知し、即座に地表 `HalfH + 25 cm` へ安全復帰（`NightRelay void rescue`）。
  - スポーン/ワープ直後にカプセル重なり・頭上遮蔽を検知（`NightRelay player check` ログ出力）し、建物内等の場合は周囲 `4m〜36m × 8 方向` の青空地表へ自動退避（`NightRelay spawn unstuck`）。

### 3. `[VSM] Non-Nanite Marking Job Queue overflow` の軽減（`NRGameMode.cpp`）
- 20 万頂点超の動的非 Nanite 地形タイルが VSM のシャドウマークキューを圧迫していたため、地形タイル自体の `SetCastShadow(false)` を設定（建物・車両・街路物から地面への影はそのまま維持）。

## 次の操作
- **`NightRelayManager.exe`** から `0.3.405` をビルド・起動し、改善をご確認ください。
- もし次回のテストでなお見え方に違和感がある場合は、`Logs\game-*.log` に新しく出る `NightRelay character bounds check` と `NightRelay player check` の 2 行を基準に即座に追加修正できます。
