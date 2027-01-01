# Night Relay 0.3.406 — 人間モーション実装（Blender 視覚検証済み）・モジュラー3D NPC多様化・道路波打ち修正

## 1. 人間モーション（`NRHumanAnimInstance.h` / `NRHumanAnimInstance.cpp`）
- `0.3.405` ログ（`game-20261224-205849-676318.log`）で Kara がカプセル中心に正しく接地していることを確認（`meshOff=(0.5,2.6,3.0)`, `fallback=0`, `overlap=0`）。
- 吹き飛び原因だった未スケール GLB `IdleAnim` の代わりに、**純 C++ `UNRHumanAnimInstance`（`FAnimInstanceProxy`）** を実装し、`GetMesh()` および `SetLeaderPoseComponent` 接続の全 14 パーツを駆動します。
- 実行時に `FReferenceSkeleton` から基準軸 `(R, F, U)` を自動算出し、**Blender 5.3 で 12 ポーズ（待機・歩行 0/25/50/75%・走行 25/75%・ジャンプ・構え・水泳・シニア歩行・正面歩行）を描画・視覚検証した角度と位相**をそのまま移植：
  - **待機**: 呼吸・微細な体重移動・視線ターン
  - **歩行 / 走行**: 速度連動ストライド（足滑り防止）、膝の後屈、肘の自然な振り、骨盤上下動・左右スウェイ・骨盤/上半身の逆ひねり
  - **ジャンプ / 構え（エイム） / 水泳**: 状況に応じた自然なブレンド遷移
  - **性別・体型・年齢**: シアー（歪み）の出ない肩幅/腰幅オフセット・頭部スケール・高齢者の自然な前傾と歩幅制御

## 2. モジュラー 3D NPC 多様化（`npc_parts.nrp` + `NRNPCParts.h` + `NRCharacter.h/.cpp`）
- Blender 5.3 で Kara の実寸骨格にフィットさせた **25 種類の軽量モジュラー 3D パーツ**（合計 **584 KB**）を生成・視覚確認し、`game/BuildAssets/npc_parts.nrp` として同梱（`UserModels` の再インポート不要、増分コピーのみ）：
  - **髪型（10 種）**: 元のボブ / ショートクロップ / サイドパート / スパイキーフェード / バズ / ロングストレート / ポニーテール / ハイバン / カーリーアフロ / ミディアムウェーブ
  - **ひげ（3 種）**: なし / フルビアード / goatee+口ひげ
  - **帽子（4 種）**: なし / ベースボールキャップ / ビーニー / フェドラ
  - **眼鏡（3 種）**: なし / 眼鏡 / サングラス
  - **トップス（5 種）**: 元シャツ / ブレザー（フル袖・襟） / パーカー（フード・リブ裾） / ロングコート / ベスト
  - **ボトムス（4 種）**: 元ジーンズ / プリーツスカート（脚パーツ付き） / ロングスカート / ワイドスラックス
  - **バッグ（3 種）**: なし / バックパック / クロスボディバッグ
  - **カラー**: Interchange glTF の実パラメータ **`BaseColorFactor` / `DiffuseFactor`** へ正しく変更し、肌 8 色 × 髪 10 色（高齢者は銀髪/白髪）× トップス 12 色 × ボトムス 10 色 × 小物 8 色を反映。`Object_20`（LED）は通常市民では非表示。
  - **性別 3 種 × 体型 5 種 × 身長 5 種 × 年齢 4 種 × 各 3D パーツ × 配色** の膨大な組み合わせを `PersonSeed` から破綻なく生成（警察は紺ブレザー・スラックス・制帽等の制服系で統一）。
  - 頭部・バックパックはボーンアタッチで GPU 変換、ジャケット/コート/スカート/スラックス等は `GetComponentSpaceTransforms()` で軽量 2 ボーン CPU スキニング（画面外/遠方は自動間引き）。

## 3. 一部道路の波打ち修正（`NRTerrainEvidence.inl` / `NRRoadProfiles.inl` / `NRRoadGradeSource.inl` / `NRRoadEarthwork.inl`）
- 実データ `Data/World/region.json`（`Mapzen/AWS Terrain Tiles`, `step=33.01m`）の解析で、**局所スパイク/陥没（`> 1.0 m`）が 2,325 箇所（最大 `-10.35 m`）** 存在し、さらに `0.3.404` の `MaxDiv=4/2` が斜め道路下で `8.25 m` 単位の階段状エイリアシングを起こしていたことを確認。
- **修正内容**:
  - `NRTerrainEvidence.inl`: 道路設計ガイド `Guide` のみスパイク検出感度を改善し、1〜3.5 m 級の DEM 陥没/こぶを抑制（元 DEM 保持）。
  - `NRRoadProfiles.inl`: 3 スケール Winsorise（`75m / 36m / 16m`）・距離重み平滑化 `10 → 24` パス・縦断曲線緩和 `12 → 32` パス・緩和半径拡大。
  - `NRRoadGradeSource.inl`: 道路種別ごとの最大勾配を現実的な緩やかさに制限（`6.8%〜12.5%`）。
  - `NRRoadEarthwork.inl`: 頂点爆発を起こさない中解像度へ戻す（`MaxDiv 4/2 → 8/4`、`NeedsFinerBed 12 → 4.5 cm`、`Partition 6 → 2.2 cm`、`BorderDivision 4 → 1.5 cm`、`FarN 18 → 10 cm`、`Changed 1.5 → 0.8 cm`）。

## ビルド・確認
- **`NightRelayManager.exe`** から `0.3.406` をビルド・起動してください（`npc_parts.nrp` は `Content/NightRelayGenerated/NPCParts/` へ高速コピーされ、`UserModels` の再インポートは発生しません）。
