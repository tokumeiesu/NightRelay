# Night Relay 0.3.394 — ユーザーモデルの恒久組み込み（Downloads 非依存化）

`C:\Users\syumi\Downloads\フリーモデル` 内の全 18 個の GLB モデル（595.23 MiB）を SHA-256 検証付きで `C:\Users\syumi\Documents\NightRelay\Data\UserModels\` に格納し、ビルド時の読み込み元を `Data\UserModels\` 固定へ切り替えました。

## 変更点
- [build.mjs](../manager/platform/build.mjs): `NightRelay/Data/UserModels` を自動解決して UE 5.8 インポートへ渡すよう変更しました。
- [user_models_import.py](BuildAssets/user_models_import.py) / [optimize_user_models.py](BuildAssets/optimize_user_models.py) / [DefaultGame.ini](Config/DefaultGame.ini): デフォルト参照先を `C:\Users\syumi\Documents\NightRelay\Data\UserModels` に更新しました。

これで `C:\Users\syumi\Downloads\フリーモデル` を削除してもビルド・実行には影響しません。
（`manager/core.mjs` の ZIP 上限は 512 MiB のため、595.23 MiB のモデル群は永続データ領域 `Data/UserModels/` に保管する構成にしています。）
