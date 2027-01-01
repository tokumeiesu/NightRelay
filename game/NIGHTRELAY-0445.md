# Night Relay 0.3.445 — 高速ビルド経路・transit キャッシュ修復・起動 WorldDir フォールバック・NRGameMode.cpp 分割

## 変更内容

1. **`transit` アセットキャッシュ競合の解消 (`manager/platform/generated-cache.mjs`, `manager/platform/build.mjs`)**
   - `generated-cache.mjs` をサブディレクトリ再帰対応（`Foliage/`・`FoliageMaterialBases/` を安全な POSIX 相対パスで検証・保存・復元、`COPYFILE_EXCL` と破損検知を維持）。
   - `build.mjs` でキャッシュヒット復元を `syncOverlayTree` で再帰同期し、キャッシュミス時に `SM_Transit*.uasset` だけでなく残留 `SM_NR*.uasset`・`Foliage/`・`FoliageMaterialBases/`・`.transit.cachekey` を清掃（`M_Surface.uasset` や `UserModels/` は保護）。
   - `TransitProject/Content/NightRelayGenerated` を再生成前にクリアし、旧実行の残留アセット混入を防止。

2. **Manager 経由の正式 `fast-cpp` 高速ビルド経路 (`manager/platform/build.mjs`, `manager/platform/BuildEnvironment.ps1`)**
   - `computeCookInput` で `Config/`・`Content/`・`BuildAssets/`・`NightRelay.uproject`・`*.Build.cs`・`*.Target.cs`・`Plugins/`・`UserModels` キー・エンジン/機能フラグ・全 `.h` の UHT リフレクション宣言を SHA-256 化。
   - `cookInput` が `Runtime/windows/nightrelay-build.json` と一致し、調理済み Pak 群と `transitAssets.mode === "generated"` が揃っている C++ のみの変更では、`Turnkey` / `generated-assets` / `NightRelayEditor` / `Cook` / `Stage` / `Pak` を省略し、`UnrealBuildTool.dll NightRelay Win64 Development` のみ実行して `NightRelay.exe` / `.pdb` を `Runtime/windows/` へ差分ミラー同期（`NIGHTRELAY_FULL_BUILD=1` でフルビルド強制可）。
   - `BuildEnvironment.ps1` のビルド結果に `[full]` / `[fast-cpp]` / `[reused]` モードを表示。

3. **真っ白地平線の起動バグ対策 (`game/Source/NightRelay/NRGameModeInternal.h`)**
   - 環境変数 `NIGHTRELAY_WORLD_DIR` 未設定で直接起動された場合、`LaunchDir()` / `ProjectDir()` 相対の `Data/World`（`region.json` 優先）を自動検出するフォールバックを追加。
   - 検証起動も常に `Launcher.ps1 -Play`（全 `NIGHTRELAY_*` 環境変数付き）経由に統一。

4. **`NRGameMode.cpp` の `.cpp` 分割**
   - `NRGlobeCoast.inl` (83 KB) → `NRGlobeCoastData.h` / `NRGlobeCoastData.cpp`
   - `NRStartupProfiles.inl` (26 KB) → `NRGameModeStartup.cpp`
   - `NRGameModeInternal.h` に共通 `WorldDir()` と `NRStartup` 宣言を分離（`NRGameMode.h` は未変更のため UHT 再実行不要）。

5. **キャッシュ回帰テスト更新 (`manager/platform/test-generated-cache.mjs`)**
   - 現行 39 種の `materialNames` 一覧と、ネストされた `Foliage/` キャッシュの保存・復元・改ざん検出・ミス時清掃・衝突拒否を検証。
