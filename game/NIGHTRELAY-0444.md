# Night Relay 0.3.444 — 統一道路コリドー基盤

分断されていた道路・地形造成・歩道・中央分離帯・路面電車軌道・歩道橋の生成系統を、実データに基づく単一の道路コリドー単位（`NRRoadCorridor`）へ統合し、競合・隙間・宙浮きを根本解消しました。

## 主な変更
1. **統一道路コリドー定義 (`NRRoadCorridor.h`)**
   - 対面分離車線ペア判定（最大離隔 16.5 m、中心間 42 m、緩やかなカーブ `|dot| >= 0.87` 対応）。
   - 隙間種別の単一判定（`FlushSeam` / `RaisedMedian` / `TramReservation` / `IntersectionFlush`）。
   - 歩道外側高さを道路端基準にクランプする `ClampedSidewalkOuterZ()` と急勾配歩道橋の階段昇格判定 `NeedsAutoStairs()`。
2. **分離車線の土工・縦断線形連動 (`NRRoadProfiles.inl`)**
   - `TieParallelCarriageways()` を追加し、上下線ペアの縦断高さを共通化しつつ中央帯・軌道敷の土工バッファを内側へ拡張して一体化。
3. **歩道宙浮きの根本解消 (`NRMappedLandscapeRuntime.inl`, `NRRoadScenery.inl`)**
   - `NRMappedLandscapeRuntime.inl` での独立・非連動な歩道メッシュ直接描画を廃止し、`StreetWalkCells` 経由で `NRRoadScenery` の統一パスへ一元化。
   - `PavingGeneration` を `Signature` に追加し、地形造成・道路更新と歩道/中央分離帯/軌道敷がアトミックに同期再構築されるよう改善。
   - 歩道内側を実舗装（`S.Pavement`）へ吸着、外側を道路端基準でクランプし、法面側には土留めスカート・道路側には縁石を付与。道路から 4.5 m 以上離れた独立歩道も地形追従・スカート付きで生成。
4. **中央分離帯・路面電車軌道敷の一体化 (`NRStreetMedian.inl`, `NRRoadScenery.inl`, `NRRoadFixturesRuntime.inl`)**
   - 路面電車軌道（1本・複線）を挟む分離車線の隙間全体を1枚の舗装軌道敷（`TramReservation`）で縁石から縁石まで隙間なく連続生成（バラスト軌道との二重生成・隙間を解消）。
   - 埋め込み軌道判定の上限を `440 → 2400`、キャリア探索幅を `1260/2120 → 2200/4000 cm` に拡大し、架線柱が他軌道や車道にめり込まないよう回避判定を追加。
   - 分離道路の片側車線では誤った中央オレンジ線を引かず、分離帯側オレンジ縁線・外側白縁線・破線車線へ適正化（`DividedMedianSide`）。
5. **歩道橋の歪み防止・階段自動生成 (`NRViaduct.inl`, `NRRoadRuntime.inl`, `NRRoadPublication.inl`)**
   - 接続スナップ格子を `5 cm → 25 cm`（近傍3×3探索）へ拡張し、デッキ・踊り場・階段の高さを完全一致化。
   - 歩道橋/階段の横方向地形ねじれを無効化、急角度マイターを `Width * 65 cm` にクランプ、ポータル着地部にコンクリート橋台スカートを追加。
   - 勾配 `12%` 以上・高低差 `24 cm` 以上の `footbridge`（OSM の `steps` 未設定区間を含む）を自動的に水平踏面＋蹴上げ＋ささら桁＋連続手すり付き階段として生成。
