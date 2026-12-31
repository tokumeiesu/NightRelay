# Night Relay 0.3.402 — 増分ワークスペースでの車両/キャラアセット重複チェック修正

`0.3.401` の `stage-project`（699ms）で発生した `Vehicle asset collision` を修正しました。

## 修正内容
- [vehicle-assets.mjs](../manager/platform/vehicle-assets.mjs): 固定の増分ビルドワークスペース（`Data\BuildWorkspace\windows\Project\Content\`）に既存ファイルがある場合、サイズ・内容が一致していればスキップ（`mtime` 維持）、差分がある場合のみ上書きするよう変更しました。`DefaultGame.ini` の `+DirectoriesToAlwaysCook` 重複追記も防止。
- [character-assets.mjs](../manager/platform/character-assets.mjs): 同様に `+DirectoriesToAlwaysCook` と `[NightRelay.Character]` の重複追記を防止しました。
