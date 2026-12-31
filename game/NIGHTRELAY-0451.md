# Night Relay 0.3.451 — 橋の共通土台化・地形コブ解消・一発差分更新・電停消滅修正

## 変更内容
1. **共通の橋床版ベース土台 & 地形コブ除去** (`NRViaduct.inl`, `NRRoadFormation.h`, `NRRoadGradeSource.inl`, `NRRoadEarthwork.inl`): `bLowRiverBridge` 上限を `360cm` → `650cm` へ拡張（玉江橋 `4.00m`/`4.32m` を対象化）。中間頂点の地形押し上げを排除して両岸アバットメント間を直線補間し、並列上下線橋を単一標高へ同期、歩道橋の吸着幅を `900cm` に拡張。`NRRoadEarthwork.inl` で低・中橋下と中央帯の地形を橋高 `-54cm` 以下へ下向きのみ抑え込み、橋上へ飛び出す地面の山を除去。
2. **橋上の統一床版 & 路面電車軌道の当たり判定** (`NRRoadRuntime.inl`, `NRRoadFixturesRuntime.inl`): `DeckBatch` 内に並列橋の間隙を埋める一体型コンクリート床版（`Collision=true`）を生成し、内向きガードレールを除去。`SampleBridgeDeckForRail` をキャッシュ化し（`RoadFixtures` の 155ms ヒッチ解消）、端点許容 `1400cm`・片側橋フォールバックに対応。橋上路面電車床版を `BridgeTramDeck`（`NRRoadDeck`, `QueryAndPhysics`）へ分離して当たり判定を付与。
3. **道路・歩道・軌道・電停の一括切替 & 再読み込みループ停止** (`NRGameMode.h`, `NRRoadRuntime.inl`, `NRRoadScenery.inl`, `NRIndexPaving.inl`, `NRRoadFixturesRuntime.inl`): 96本ごとの `++PavingGeneration` 連打を廃止しタイル完了時1回に集約。`StreetScenery` の `S.Live`・`S.RailLive`・`RoadEmbeddedRailIds` を同一フレームでアトミック切替し、`RoadFixtures` の `670 < 788` による18秒無限再ビルドと途中破棄を停止。
4. **路面電車乗り場（電停）の消失修正** (`NRStationPlatform.inl`): `StreetScenery` 公開後に `Crossing` / 隣接レール余白 `116cm` で電停が最終ステップに除外されていた判定を是正（横断歩道許容・レール余白 `68cm`・コンパクト代替 `5.2m × 1.32m` 追加・ログ出力）。
