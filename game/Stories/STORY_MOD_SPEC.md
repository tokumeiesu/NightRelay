# NightRelay ストーリーMOD仕様書（`.nrstory` Schema v1）

NightRelay では、**実測オープンワールド・移動・物理・無課金完結経済を共通基盤**とし、物語・座標付きアセット・キャラクター・怪異・依頼を **1つのストーリーパック（`.nrstory` ZIP または `Data/Stories/<modId>/`）** として独立管理します。

## フォルダ構成
```
<modId>/
  story.json            # 必須：メタデータ・前提地域・経済ルール区分
  anchors.json          # 任意：実世界座標（lat/lon）付きの地点・イベント・モデル配置
  characters.json       # 任意：登場人物 / パーティ切替対象（S2）
  entities.json         # 任意：怪異・お供キャラ定義（S3：捕獲・騎乗・労働）
  chapters/*.json       # 任意：章・目標・分岐会話（宣言型JSON）
  assets/               # 任意：GLB / PNG / OGG（実行可能ファイルは拒否）
```

## 安全・公平ルール（自動検証）
- `modId` は半角英数・`_`・`-` のみ（64文字以内）。
- 任意コード（`.dll` / `.exe` / `.ps1` / `.py` / `.js` / `.bat` / `.so` 等）やパストラバーサル（`..`）を含むパックは読み込み拒否。
- 外部課金・外部通貨・RMT に関するキー（`realMoney`, `iap`, `microtransaction`, `cryptoWallet` 等）を禁止。
- `economyPolicy: "standard"` の場合、会話報酬の上限を自動制限し、EOS マルチプレイ時はパッケージ SHA-256 一致で公平性を確保します。

## セーブ分離
進行状況は `slot-X-story-<modId>-v1.json` に保存されるため、別 MOD への切替やアンインストールで他ストーリーのセーブは壊れません。
