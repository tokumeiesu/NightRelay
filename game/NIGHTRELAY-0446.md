# Night Relay 0.3.446 — fast-cpp 実機検証 & キャッシュ回帰テスト修正

## 変更内容

1. **`manager/platform/test-generated-cache.mjs`**
   - テスト用プロジェクトに `architectural_materials.py` を追加し、`new-t` キーのキャッシュ改ざん検出を `.transit.cachekey` で正確に指定するよう修正。
2. **`game/Source/NightRelay/NRGameMode.cpp`**
   - `cookInput` を維持したまま `nativeInput` のみを変更する検証用コメントを追加し、Manager 経由の正式 `fast-cpp` 経路を実機確認。
