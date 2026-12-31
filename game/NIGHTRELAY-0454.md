# Night Relay 0.3.454 — 統一地形エンジン基盤改造（水辺基準の橋高・垂直露出コンクリート護岸・歩道クリップ解消）

## 変更内容（全地域共通の構造改造）
1. **水位・護岸天端の統一平滑フィールド** (`NRRiverTerrain.h`, `NRRiverSections.inl`, `NRLocalRoadGrade.inl`): `NRRiver::ReachField` に `bankLevels`（護岸天端の近傍平滑値）を追加し、`bankFactor` の岸辺フェード幅を `55..160cm` → `18..38cm`（護岸背後の急落と一致）へ短縮。コンクリート護岸壁を地形カットより `22cm` 川側へ露出配置し、幅 `145cm` の笠石＋深さ `220cm` の背面スカートで草斜面による埋没と白い三角形割れを解消。
2. **DSM 建物高スパイクを排した水辺基準の橋高＆土工統一** (`NRRoadFormation.h`, `NRRoadEarthwork.inl`, `NRRoadGradeSource.inl`, `NRGameMode.h`, `NRViaduct.inl`): `Survey->Channels` に平滑化 `WaterZ` を保持し、河川を跨ぐ橋で片岸のみ DSM スパイクで突出している場合（`high - waterZ > 4.2m && low - waterZ < 3.8m`）は最大勾配 `2.5%` のフラットな橋高へ自動クランプ（峡谷橋はそのまま維持）。橋下・中央帯および前後 `28m` アプローチを滑らかに下向き整地して橋台の三角山を除去し、算出済み `FlatBridgeDatums` を `NRViaduct.inl` がそのまま参照する単一データ源へ統合。
3. **橋床版の完全水平化 & 歩道クリッピング解消** (`NRRoadRuntime.inl`, `NRRoadScenery.inl`): 低・中橋は端部（`T=0/1`）も含め横断方向に完全水平（`Flat=1.0`）とし、並列橋間の床版トーンをアスファルト系へ調整。地上歩道は橋区間および河川ポリゴン内（余白 `60cm`）への進入を禁止し、横断勾配を `±4cm` に固定＋垂直擁壁スカート（`-150cm`）で河岸の斜めタイル化を根絶。
