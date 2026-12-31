# Night Relay 0.3.407 — ビルドエラー修正（`NRHumanAnimInstance.cpp` の `PI` マクロ衝突）

- `0.3.406` ビルドログ（`UE-windows-1798115147641.log`）で唯一発生していたコンパイルエラーを修正しました:
  - `NRHumanAnimInstance.cpp(155)`: ローカル変数名 `PI` が UE の `#define PI (3.1415926535897932)` マクロと衝突していたため `ParentI` に変更（`error C2106` 解消）。
- 他の全ファイル（`NRCharacter.cpp` / `NRNPCParts.h` / `NRGameMode.cpp` / 道路平滑化 `.inl` 群）はエラー 0 件で通過済みです。
- **`NightRelayManager.exe`** から `0.3.407` をビルド・起動してください（`NRHumanAnimInstance.cpp` 1 ファイルのみの増分リビルドで完了します）。
