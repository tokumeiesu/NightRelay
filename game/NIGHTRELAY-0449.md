# Night Relay 0.3.449 — M_NRAsphalt RoadAlpha シェーダー入力修正 & MaterialProject クリーン再生成

## 変更内容
1. **`game/BuildAssets/generate.py`**: `RoadData`（`VertexColor` RGB = `float3`）への `RoadData.a` 参照を、独立入力 `('RoadAlpha', data, 'A')`（`float1`）へ分離し、`M_NRAsphalt` の HLSL コンパイルエラー（`vector swizzle 'a' is out of bounds`）を解消。
2. **`manager/platform/build.mjs`**: `generateMaterials()` 実行前に `MaterialProject/Content/NightRelayGenerated` をクリーン削除し、増分ワークスペース上の既存アセット衝突（`The asset 'M_NRAsphalt' already exists`）を解消。
