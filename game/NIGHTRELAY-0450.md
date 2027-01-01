# Night Relay 0.3.450 — NearPhotoMesh 河床細分化の TArray 参照エイリアシング修正

## 変更内容
1. **`game/Source/NightRelay/NRGameMode.cpp`**: `PollNearPhoto()` 内の `EmitSub` が `Data.V` / `Data.UV` 要素を `const` 参照で受けたまま `Data.Vertex(...)` で同じ配列へ追加していたため発生したアサーションクラッシュ（`Array.h:2196`）を解消。引数を値渡しへ変更し、呼び出し元でもローカルコピーを作成するように修正。
