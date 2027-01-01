# Night Relay 0.3.395 — NRCharacter.cpp コンパイルエラー修正

`0.3.394` の UE 5.8 ビルドログ（`UE-windows-1798096447506.log`）で検出された `NRCharacter.cpp` のコンパイルエラー 2 点を修正しました。

## 修正内容
- [NRCharacter.cpp](Source/NightRelay/NRCharacter.cpp):
  - `#include "NRCharacter.h"` をファイルの先頭（1 行目）に移動し、`Misc/FileHelper.h` / `Misc/Paths.h` / `Serialization/JsonReader.h` / `Serialization/JsonSerializer.h` / `Animation/AnimSequence.h` をその後ろへ配置しました（UHT の先頭ヘッダ要件解消）。
  - `for(auto* MID:UserCharMIDs){` を `for(UMaterialInstanceDynamic* MID:UserCharMIDs){` に変更しました（UE 5.8 の `TObjectPtr<UMaterialInstanceDynamic>` における `auto*` 型推論エラー `C3535` / `C2440` 解消）。

ユーザーモデル 7 種（Panamera / Kara / ScaniaBus / Every / NBox / Ambulance / B737）の UE インポート処理は `0.3.394` のログ時点で 0 エラーで完了済みのため、モデル・インポーター側の変更はありません。
