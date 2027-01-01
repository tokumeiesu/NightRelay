# Night Relay 0.3.400 — 増分ビルドワークスペース・UserModels キャッシュ・差分実行フォルダ方式

毎回ゼロから新規 `BuildWork` 作成・全 C++ 再コンパイル・全 20 モデル再インポート（約 8 分）・毎回新規 `Releases` 複製を行っていた無駄を廃止し、**固定ワークスペース＋キャッシュ＋差分反映方式** に切り替えました。

## 主な変更点（[build.mjs](../manager/platform/build.mjs)）
1. **固定の増分ビルドワークスペース（`Data\BuildWorkspace\windows\`）**
   - `syncTreeIncremental` により、`game/` の追加・変更・削除ファイルだけを差分同期します（同一内容のファイルは `mtime` を保持）。
   - `Intermediate/`・`Binaries/`・`Saved/`・`DerivedDataCache/`・`Content/NightRelayGenerated/` をそのまま保持するため、**2 回目以降は変更した `.cpp` だけコンパイル＋増分 Cook** になります。
2. **UserModels 永続キャッシュ（`Data\BuildCache\UserModels\`）**
   - `user_models_import.py`・エンジン情報・`Data\UserModels\` 内全ファイル（`Optimized\` 含む）からキャッシュキーを算出。
   - **ワークスペース一致時は 0ms スキップ**、別ワークスペースでもキャッシュ一致時は **`UnrealEditor-Cmd`（約 8 分）を丸ごとスキップ** して差分同期のみ行います。
   - `materials` / `transit` もワークスペース `.cachekey` 一致で 0ms 再利用し、既存キャッシュの衝突エラーも解消しました。
3. **固定の実行フォルダへの差分ミラー（`Runtime\windows\`）**
   - パッケージ完了後、`StagedOut/` の追加・更新・削除差分だけを `Runtime\windows\` へミラー同期します（重複した数 GB の `Releases\UE-0.3.xxx-...` が増え続けません）。
   - `StagedOut/` を経由してから反映するため、ビルド途中失敗でも `Runtime\windows\` は壊れません。
   - ※ 完全にゼロから作り直したい場合のみ環境変数 `NIGHTRELAY_CLEAN_BUILD=1` を指定すれば従来方式で実行できます。
4. **注意（初回 1 回だけ）**
   - `0.3.400` の初回ビルドでは `Data\BuildWorkspace\windows\` と `Data\BuildCache\UserModels\` と `Runtime\windows\` が初期生成されます。**2 回目以降の更新ビルドから劇的に高速化・省容量化されます。**
