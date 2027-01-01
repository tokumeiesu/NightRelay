# Night Relay 0.3.401 — NRUserModels.h ビルドエラー修正 & UserModels 完了結果の再利用対応

`0.3.400` の UE 5.8 ビルドログ（`UE-windows-1798108173277.log`）で出た 1 点のコンパイルエラーと、UserModels インポート結果がキャッシュされなかった問題を修正しました。

## 修正内容
1. **[NRUserModels.h](Source/NightRelay/NRUserModels.h)**:
   - `error C2665`: UE 5.8 の `FJsonObject::Values` のキー型が `UE::FSharedString` になっているため、`ManifestCache().Add(Pair.Key, MoveTemp(Info));` を `ManifestCache().Add(FString(*Pair.Key), MoveTemp(Info));` に修正しました（全 57 ファイル中、コンパイルエラーはこの 1 行のみでした）。
2. **[build.mjs](../manager/platform/build.mjs)**:
   - `UnrealEditor-Cmd` は一部の非致命的な Interchange メッシュ警告/エラー（`seg3_exterior` 等）でも終了コード `1` を返すため、`nightrelay-usermodels.ok` と `manifest.json` が両方揃っていれば正常取り込みとして採用・キャッシュ保存するよう改善しました（今回の 20 モデル全件インポート済み結果を即再利用します）。
   - `transit` 側もワークスペースの `.transit.cachekey` を記録して毎回の再インポートを回避します。
