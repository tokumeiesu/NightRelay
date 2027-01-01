# Night Relay 0.3.457 — ワープ全消去再生成の解消・川岸固有オブジェクト撤去・道路/歩道/軌道のひとかたまり生成化

## 変更内容（全地域共通の構造改善）
1. **ワープ時の「全部消えてもう一回全体生成」を解消** (`NRGameMode.cpp`):
   - 徒歩（`ANRCharacter`）ワープ時も目的地が既に読み込み済み `3x3` リージョン内であれば、`map-worker` と `ClearRegion()` を一切呼ばずに既存ワールド上で即座にテレポート（0ms・再生成なし）。
   - 別リージョンへのワープ時も `fast`（1x1 を一時構築してから 18 秒後に全消去して 3x3 を再生成する経路）をやめ、最初から `auto`（3x3）を 1 回だけロードするよう変更。
2. **川岸特有のオブジェクトを一旦撤去 & 地形頂点肥大化を修正** (`NRRiverSections.inl`, `NRSlopeFurniture.inl`, `NRRiverTerrainRuntime.inl`, `NRGameMode.cpp`, `NRRoadScenery.inl`):
   - 護岸壁・笠石（`Embankment`）および河川境界 `900cm` 以内の `DressBank` を一時無効化。
   - 歩道タイルが川岸へ出ないよう河川チャンネル除外マージンを `120cm` へ拡大。
   - `0.3.456` の `EdgeLv=2` 追加分割で東京などのタイルが `764k 頂点 / 1.23M 三角形` に肥大化した問題を解消し、`Level=1` へ復帰。
3. **分離並列道路・中央軌道・歩道のひとかたまり（単一コリドー）化** (`NRRoadRuntime.inl`, `NRRoadFixturesRuntime.inl`, `NRRoadCorridor.h`, `NRStreetMedian.inl`, `NRRoadScenery.inl`, `NRGameMode.h`):
   - 個別に生成されて段差・浮き・めり込みを起こしていた `BridgeTramDeck` スラブを廃止。
   - `NRRoadRuntime.inl` の並列橋ペアリング（`A.A/Mid/B`、`AlongOff <= 650cm`）でガードレールの残り歯を解消し、中央床版 `PairedDeck` と道路に挟まれた路面電車軌道を **同一 `DeckBatch` メッシュ・同一標高・単一当たり判定** で一括生成（`UnifiedCorridorRailIds`）。
   - `NRRoadFixturesRuntime.inl` のフォールバックも独立スラブを作らず、実在する `NRRoadDeck` 上への直接スナップ・薄型レールのみに制限。
   - `NRRoadScenery.inl`: `DividedMedianSide` および軌道・信号（`HasTactile`）位置への赤煉瓦歩道漏れを遮断。併せて `Tile.Buildings.Num()` を `Signature` から除外し、`verts=760 ids=0` の 6 秒毎再構築ループを解消。
