# Universal Manager — UE registry 0.3.1

## 0.3.515　玄関・窓の配置と屋外への退出

[玄関・窓の配置と屋外への退出](game/NIGHTRELAY-0515.md)。データ元が異なる窓と入口の重なりを避け、室内からの退出とワープに対応しました。

## 0.3.514　乗り口から座席までの視点と動作

[乗り口から座席までの視点と動作](game/NIGHTRELAY-0514.md)。バス・路面電車・鉄道の座席、通路、乗降カメラを車両の寸法に合わせました。

## 0.3.513　被弾動作と光刃剣の衝撃波

[被弾動作と光刃剣の衝撃波](game/NIGHTRELAY-0513.md)。攻撃予告と弾き、反撃、地面に沿う衝撃波と被弾動作を追加しました。

## 0.3.512　路面と車両・標識の接地

[路面と車両・標識の接地](game/NIGHTRELAY-0512.md)。道路と歩道の接地面を更新し、表示中の舗装をもとに交通車両や沿道の設備を配置します。

## 0.3.510　地下道の側壁と交差部の舗装

[地下道の側壁と交差部の舗装](game/NIGHTRELAY-0510.md)。地下道の側壁を路面の高さと道幅に合わせて部分的に切り欠きます。交差する歩道や道路標示は重なった範囲を調整します。

## 0.3.509　地下鉄の交差と乗降位置

[地下鉄の交差と乗降位置](game/NIGHTRELAY-0509.md)。駅と車両で参照する線路の階層と、高さの扱いをそろえました。

## 0.3.508　橋と川の高さ、装備表示

[橋と川の高さ、装備表示](game/NIGHTRELAY-0508.md)。水面の標高を道路と地形で共有し、持ち替え中の表示のコンパイルエラーを修正しました。

## 0.3.507　武器の持ち替えと乗降中の視線

[武器の持ち替えと乗降中の視線](game/NIGHTRELAY-0507.md)。武器と手の姿勢、スライドドアと目線のタイミングを連動させます。セーブ形式の変更はありません。

## 0.3.506　国内外の地物とモデルの自動選択

[地域ごとの取り込みと自動選択](game/NIGHTRELAY-0506.md) 。地物の種類ごとに優先する資料を指定できます。以前のモデルと取得履歴を引き継ぎます。

## 0.3.505　ワールドマップの地物と撮影範囲

[海外の地図、衛星写真と拡大表示](game/NIGHTRELAY-0505.md)。地図の輪郭は geography-v1 の .land に保存し、既存の道路・地名ファイルを引き続き利用します。

## 0.3.504　排莢の描画処理

薬莢の色の変数をプレイヤーのメンバーから区別し、Windows Shipping の C4458 を解消。

## 0.3.503　武器と運転席の動作、水域の更新

[今回の変更点](game/NIGHTRELAY-0503.md) を参照してください。従来の水域キャッシュは地域データ取得時に順次更新されます。

## 0.3.496　武器と運転席

[操作と更新内容](game/NIGHTRELAY-0496.md) を参照してください。発光マテリアル M_NRActionLight が生成対象に加わります。

## 0.3.480　地域資料と地形の 3D 表示

「地域データの取得・取り込み」に外部変換ツール、地形を含む書き出し、この PC での配信と停止を追加しました。中断した資料を同じ条件で再実行すると、保存済みの処理位置を使います。詳細は [0.3.480 の操作方法](game/NIGHTRELAY-0480.md) を参照してください。

## 0.3.479　地域資料を取得・合成する

「地域データの取得・取り込み」から現在地付近の公開資料を取得できます。手元の資料と組み合わせて中心から 1・9・25 区画を順に処理します。出典ごとの登録と状況表示、建物の 3D Tiles 書き出しに対応しています。過去の任意の Google 連携設定は廃止しました。

[変更点と操作方法](game/NIGHTRELAY-0479.md)　[取り込み形式とローカル変換](game/tools/OPEN-EARTH.md)

## 0.3.114 — 元写真の候補と校正済み入力を分ける

- 日本では国土地理院の公式単写真撮影地点カタログを位置に応じて自動照会します。提供側が応答しない場合、地図データの無い地域と混同しません。
- 撮影地点は原画像の視野、撮影姿勢、実在建物の深さを証明しません。候補数と読み込めたカタログ枚数は別に記録され、無校正写真を描画に投入しません。
- 写真ファイル自体は更新ZIPに含まないため、カタログ照合のために大量の画像を継続取得することはありません。

## 0.3.113 — 測量断片を建物単位につなぐ

- 接地照合を済ませた地域の測量面は、ばらばらの三角形として描画せず、同じ建物の輪郭内に十分分散した測量点から屋根の斜面・棟を復元します。
- 屋根と壁が同じ軒を共有する形にし、色は面ごとの観測を使用します。見えていない壁は推定と区別し、別の壁や屋根の写真から窓を作りません。
- 形状が確認できない候補を箱型の完成建物として表示しません。写真の不足した地点は未確認として残り、世界全域の復元を保証するものではありません。

## 0.3.112 — 海岸付近で測量建物を地表に合わせる

- 海岸の標高タイルに欠測があっても、有効な国土地理院の陸地の標高まで破棄しません。欠測は0mと解釈せず、周囲の地形とつなぐための境界を残します。
- 実際に描画する地表に対して従来どおり接地を検証します。許容値は緩めず、照合した点数・一致した点数・分布・高さ差をログで区別します。
- この更新は現地の測量面と地形の整合を改善するもので、写真がない壁や窓を画像として生成するものではありません。

## 0.3.111 — 元写真の棟線と測量高さを組み合わせる

- LiDARがある建物も写真から棟を探し、別に測った標高が形を支持する場合だけ傾斜や棟高を追加します。矛盾・不足時は測量面を維持し、既存の測量面の上には推定面を重ねません。
- 色がない測量データも、高さの検証だけには使用します。未確認の窓・バルコニーや斜め写真のない壁は実写として扱いません。
- 新しい更新ボタンや追加データの手動設定はありません。

## 0.3.110 — 上空写真の稜線を屋根の折れ目に反映

一枚の上空写真でも、明暗が連続して切り替わる線の位置から屋根面を分けます。中央から外れた稜線はその位置に置き、高さは元画像だけで確定しません。窓の色や出っ張りは、実際に写った壁面の画素や視差がある箇所を優先して調べます。

## 0.3.109 — 斜め・路上の元写真から側面を優先

元写真の撮影位置・姿勢と撮影範囲を使い、低い視点でも同じ場所を確認できる組を候補にします。上空用の広い地表条件とは別に、付近の独立した地表測量と光学的な一致を検証します。形状と色が確認できる元写真だけを使い、未観測を白い面で補いません。48枚は照合の上限です。

## 0.3.108 — 実在の屋根を確認できる範囲で地面につなぐ

実在の建物輪郭と支持できる高さがそろい、地表の位置が確認できた場合、未観測の側面をその建物の屋根の観測色から不透明に描画します。観測側面や既存衝突は置き換えず、推定側面の枚数はHUDで別表示します。地面と高さの条件を満たさない推定屋根は保留します。

## 0.3.107 — 斜め写真で細く写る側面を優先復元

通常の粗い三角形で拾えない部分では、両画像で対応が取れた画素の立体勾配から側面候補を探し、局所的に細かく復元します。屋根と路面の間をまたぐ面は採用せず、視差と元写真の画素色がそろう部分だけを表示します。白い仮アセットは追加しません。

## 0.3.106 — 同じ面の別写真と不透明な観測色
 
撮影年や提供元を固定せず、描画面に対応する元写真を照合します。別写真から高解像度の色を補う場合も、同じ向き・3頂点・色の並びが一致することを確認します。遮蔽や位置の不一致で細かな色を確定できない画素は、同じ面の観測色で不透明に描画します。出典のない色や近隣面の模様は転用しません。
 
## 0.3.105 — 同じ座標の複数年・複数提供元の写真を拡張

同じ区画の撮影情報付き元写真を最大24枚まで照合候補に登録できます。提供元や撮影年が違う候補にも機会を与え、実際の撮影角度、重複、同じ地物の対応を面ごとに検証します。20枚がそろうまで表示を待つことはありません。出典を確認できない既製アセットや白い仮素材は使いません。画面には登録・検証・復元に寄与した写真を区別して表示します。

スイスの公開アナログ原写真の探索は1998年からの複数期間を参照します。取得は対象区画の必要範囲に限定します。CNES SPOT World Heritageの原画像カタログも対象区画のメタデータのみ探します。登録が必要な画像は自動で取得せず、未取得の原画像を標定済みの観測数に加えません。写真の有無・撮影情報・許諾の範囲は地域により異なります。0.3.104から「ZIP更新（自動判別）」で適用し、「最新版を起動（UEビルド）」を実行します。

## 0.3.104 — 元写真の形状と色を同じ観測から確定

通常の写真測量で、元写真の画素と奥行きが同じ面で確認できた三角形だけを公開します。写真のテクスチャがまだ読み込めない場合も既定の白い材質には置き換えず、検証済みの写真RGBがある場合だけ表示します。元画像の白い面は白のままです。古い確認形式の写真メッシュはそのまま採用しません。独立した測量と登録済みの実写真は別経路で維持します。

年月の違いだけでは視差の証明になりません。同じ座標にある別年・別提供元の撮影は、撮影位置と角度、点の一致が確認できた場合に使います。0.3.103から「ZIP更新（自動判別）」で適用し、「最新版を起動（UEビルド）」を実行します。

## 0.3.103 — 元写真から復元した面と屋根色による補完を分離

撮影位置と姿勢が確認できる元写真を使い、座標と形状の検証済みの面に実写真を投影します。最初の一組が完成した時点でも、検証済みの画像を付けて表示用に渡し、追加視点は後から反映します。航空写真の屋根色だけを根拠とする補完では未観測の壁を不透明な箱で塞ぎません。登録写真・測量面・既存の衝突判定は維持します。

撮影角の記録がなく地表用に合成された写真タイルは、異なる視点の元写真とは扱いません。利用条件が確認できる元写真のみを使用し、Google Earth や Apple マップのデータは取り込みません。0.3.102から「ZIP更新（自動判別）」で適用し、「最新版を起動（UEビルド）」を実行します。

## 0.3.102 — 建物分析環境の復旧・水域除外の局所化

0.3.101からこのZIPを「ZIP更新（自動判別）」で適用し、「最新版を起動（UEビルド）」を実行します。通常起動が実際のPython画像・地理処理を検査し、必要な場合はManager管理下の環境を修復します。ユーザーのデータ、セーブ、ほかのPython環境には触れません。Visual Studioを入れ直す必要はありません。

- 主解析環境が壊れている場合は、使える別の管理対象Pythonを試します。未使用の写真・測量データ、既存の衝突判定および検証済みキャッシュはそのままです。キャッシュへの書き込みに失敗しても、検証済みの生成結果は表示経路に渡します。
- 複雑な海岸線や水域は対象区画に絞り、区画全体を除外せず、必要な水面・道路だけを避けます。提供データの複雑さが極端な場合は、未確定の領域に推定建物を置きません。
- 既知の外形と実写真・測量を使い、1枚でも確認できる範囲を補います。複数の観測は位置と面ごとに使い、測量された面を置き換えません。画面と診断ログには、写真がない場合、画像依存関係の不足、個別形状のエラーを区別して表示します。

## 0.3.101 — Windows UE 5.8 ビルド修正

0.3.100で停止したWin64のコンパイルを修正。路面標示・信号機等のコードでUEのメンバーと同名のローカル変数を避け、写真測量の照合で必要な三角形の範囲と、路面標示の地図座標変換を明示します。Visual StudioやSDKの再インストールは、このログのエラーには不要です。

0.3.100から「ZIP更新（自動判別）」でこの版へのZIPを指定し、「最新版を起動（UEビルド）」を実行します。地図・道路・写真測量の機能やセーブは維持します。開発環境で差分更新・ソース検査・移植可能なC++回帰を確認し、実際のWindows UEビルドと起動は未確認です。

## 0.3.100 — 建物が表示されない場合の復旧と写真の追加採用

現在の版が0.3.99なら0.3.99→0.3.100、0.3.98なら0.3.98→0.3.100のZIPを一つだけ「ZIP更新（自動判別）」へ指定し、「最新版を起動（UEビルド）」を実行します。道路・店名の0.3.99の変更は両方に入っています。追加のデータ取得ボタンはありません。

- 4枚のZ18航空写真が揃わなくても、検証済みのZ17航空写真1枚、または入手できたZ18の1枚からカバー範囲内の屋根色を取得し、既知の輪郭と公表高さ（なければ十分な画像証拠のある輪郭からの推定高さ）で欠けた形状を補います。この屋根色は外壁写真・標定済みステレオ・衝突判定ではありません。粗い背景モザイクは引き続き対象外です。写真がなくても独立した測量・登録済みの形状は使い、独立した視点のない写真1枚から奥行きを測定したとは扱いません。
- 採用済みの部分写真・測量面を保護し、写真のGPUアップロードや画像切り替えだけで他の立体を捨てません。別の標定済み元写真を見つけた場合は既存成果を保持しながら比較・再構成し、画面で使える屋根と壁を複数の組から選びます。同じ座標の独立した画像が色を裏付ける場合は両方使い、大きく食い違う画素は混ぜません。
- [国土地理院タイル](https://maps.gsi.go.jp/development/ichiran.html)・[SWISSIMAGE](https://www.swisstopo.admin.ch/en/orthoimage-swissimage-10)（提供地域のみ）、または許可及びSHAを確認した既存の外部航空画像を使用します。NASA・EOxの背景モザイクを異なる撮影角の写真とは扱いません。
- 地形との高さ検証、道路や水域への誤配置防止、管理済みデータおよび元写真の取得上限は維持されます。

## 0.3.99 — 道路の実在データと地図ラベル

0.3.98から「ZIP更新（自動判別）」で未展開ZIPを指定し、「最新版を起動（UEビルド）」を実行します。道路設備と標示は現在地の地図データにある座標で表示し、マップを拡大すると登録済み店舗・施設・建物名が見えます。実際の信号の点灯状態、器具の外観、標示の寸法は再現を保証しません。

## 0.3.98 — 複数年・複数提供元の写真測量

0.3.97から「ZIP更新（自動判別）」で未展開ZIPを指定して、「最新版を起動（UEビルド）」を実行します。切り出しサイズが異なる標定済み元写真も、実画素の境界と投影を維持して照合します。撮影時期や明るさによる相違は、独立した幾何の確認で判定します。建物補完、実測優先および取得上限は維持します。

## 0.3.97 — 建物3Dの補完

0.3.96から「ZIP更新（自動判別）」で未展開ZIPを指定して、「最新版を起動（UEビルド）」を実行します。ゲームは位置に応じ実在する外形と高解像度画像から、欠けた建物の立体を自動的に補います。実測の屋根・壁は維持し、補完した面と未生成を区別します。推定面には衝突判定を追加しません。

## 0.3.96 — Windows起動修復・写真の欠損補完

- 0.3.95のWindowsビルドでNPC処理のポーンがUEオブジェクトポインターになった際の型推論を修正。0.3.95から「ZIP更新（自動判別）」の後、「最新版を起動（UEビルド）」を実行します。
- 写真測量の承認済み提供元を複数調べ、同じ範囲・互換画像枠の標定済み元写真を、年が異なっても地理座標で照合します。利用可能なデータと観測角の条件は地域ごとに異なります。個別の取得ボタンは追加しません。
- 複数年・複数提供元の地表色補完は角度差のある実写3Dとは別です。既存の高解像度航空写真を低解像度の補完で上書きしません。

## 0.3.95 — 現在地と車の運転

従来どおり「ZIP更新（自動判別）」で未展開の0.3.94→0.3.95差分を指定し、「最新版を起動（UEビルド）」から起動します。新しい設定や車両データは不要です。ゲーム内のMで現在地を表示、Vで標準車を用意してEで乗降します。通常起動のNPC車は、検証済みの通行方向と走行面を取得できた道路で走ります。局所道路データが有効な場合はCesium表示でも利用できますが、未確認の路面や交差点を強行走行しません。オプションの実車両リグ、Mass、Chaosの設定は従来どおりです。

## 0.3.92 — ビルド容量整理

- 同じソース、UE・対象OS・ビルド条件と成果物の全検査が一致する場合は、検証済みパッケージを再度Cook・コピーせず再利用します。版や対象が変わる場合は通常どおりビルドします。
- 直前の管理版を、Windowsで既定のDownloadsまたは選択フォルダー下のManager専用サブフォルダーに、単独適用できるソースのバックアップZIPとして作成します。検査・復元用マニフェストが一致した後だけ、Managerが作成した一世代前より古いバックアップを整理します。その場所に手動で置いたZIPは対象外です。実行EXE、セーブ、取得地図はバックアップZIPに入りません。
- 最新Windowsビルドの正常終了後だけ、既知の管理済み旧生成物・作業コピーを整理します。それ以前の未記録作業コピーは、失敗ログと正規ソースを照合できたものだけ「容量整理（プレビュー）」に提示し、確認するまで移動・削除しません。未知のフォルダー、リンク、SDK、ユーザーデータ、ログ、手編集されたソースは保持します。起動中・別のManager処理中は整理を延期します。
- 復元ZIPは新規の管理フォルダーにも適用できます。現在の管理フォルダーに直前版が残っている場合、Managerの履歴からも戻せます。「正規差分ZIP」は古い版へ適用できません。
- test-storage-policy.mjs / test-storage-build.mjs / test-storage-ui.ps1は隔離フォルダーを用います。この更新でユーザーPCの削除を実行したわけではありません。実際の削減量は機器のプレビューで確認してください。

Existing launcher, core ZIP format, SHA-256 exact-base verification, history restore, handoff ZIP and full log copy are unchanged in behavior. Active managed source is immutable. The legacy package schema requires game/project.godot and game/Main.tscn; these are now inert compatibility markers excluded from UE staging. Do not delete until schema migration.

Install UE via Epic Games Launcher (recommended 5.8; 5.7–5.9 build candidates), C++ toolchain and requested platform support. Manager locates existing engine by NIGHTRELAY_UE_ROOT, Data/UE-root.txt, registry, standard path, or manual selection. No automated Epic sign-in or EULA acceptance. UE Turnkey VerifySdk then UAT BuildCookRun; Android ASTC; no silent installation or signing. Build per OS continues after errors, final status reports failures. macOS/iOS are blocked on Windows; use native Mac. Staging excludes markers and map tool; retained on failures. Successful packaging recorded by source/engine/target receipt; launch reuses matching Windows package. Engine/SDK, Data, Logs, Releases, BuildWork remain outside managed files. Copy all logs before sharing after checking personal info. No UE toolchain or Windows UI execution was available in this development environment.

## 0.3.1: Engine registry
Install each UE release under `SDK/UE/UE_<version>/` (folder names are not used to determine the version). Existing legacy SDK paths, Epic Launcher installations, registry entries, `NIGHTRELAY_UE_ROOT` and saved manual roots are also recognized. Actual `Engine/Build/Build.version` and the host's RunUAT are required. The environment button opens a version selector. The chosen root is persisted outside the managed source in `Data/UE-root.txt`; an environment override takes precedence. A missing or unsupported pinned engine requires a new choice rather than silently switching. Future majors are discoverable but not build-enabled until compatibility is updated. Current configured range remains UE 5.7–5.9; this is not a claim of tested compiler compatibility.
Build cache identities include source ID, engine root, full version, changelist, manifest and RunUAT fingerprint, and target. Old cache directories remain available but are not reused by the new key. This is not an exhaustive hash of the SDK or third-party plugins; re-run a forced build after modifying an installed engine/plugin in place. Existing disabled Cesium/EOS plugins remain disabled.
An already applied exact-base ZIP now produces an informational no-op after checking the installed target and supplied payload hashes (historical base inventory is checked when available). Different targets with mismatched bases still fail, with current version and expected base ID/version where known. No data or history is removed.
Tests: `node manager/platform/test-engine-registry.mjs`, `node manager/platform/test-ue.mjs`, `node manager/test-core.mjs`. Windows UI and UE compilation are not verified here.

## 0.3.2 map modes
Map dialog: cached local import, refresh, opt-in Cesium development preview, or return to local mode. Settings and cached regions live in Data/World, excluded from source handoffs. Matching installed Cesium plugin is required only for preview builds; staged project flag and plugin descriptor/module-manifest fingerprint separate preview/local build caches. No automatic plugin installation or API-key service. See game/README.md. Tests: game/tools/test-terrain.mjs and manager/platform/test-earth.mjs.

## 0.3.3 map window and generated materials
Map import defaults to nine adjacent z14 tiles. Optional one tile, offline-only, and GSI Japan photos (explicit confirmation) are provided. The manager uses `game/tools/window.mjs`; missing terrain does not replace the active region. Existing cache and handoffs are preserved. All new source passes the exact-base update checks. Build uses UnrealEditor commandlet with engine-provided PythonScriptPlugin and EditorScriptingUtilities to generate four material/texture assets in a separate content-only project, then copies them into staged Content. An editor/asset error is logged and packaging stops, without changing installed source. UE is not available in this container; verify the commandlet and native build on the actual device. New tests: `node game/tools/test-window.mjs`.

## 0.3.4 — Material commandlet hotfix
Real UE 5.9 diagnostic: `RecompileMaterial` failed under `-nullrhi` (return -1 / unsigned 4294967295). First attempt removes `-nullrhi` and passes `-AllowCommandletRendering`. If it fails, a separate content project retries without explicit Python material compilation and with `-nullrhi`; UAT Cook must then compile the saved material graphs. Each attempt requires successful exit, completion marker and all four nonempty assets. Both failures stop packaging, retain workspaces and full logs; source and map caches are unchanged. Build receipt records material generation mode. No actual UE run performed for this hotfix; mocked execution tests cover the retry and error handling.

Both Game and Editor target rules now use `BuildSettingsVersion.Latest` to avoid the observed UE 5.9 shared UnrealGame build-product settings mismatch (exit 6). Earlier logs also show missing UnrealGame rules (exit 8); this is a separate engine/rules issue, not proven fixed by the source update. Verify the installed engine if it recurs.

## 0.3.5
Map dialog: choose cached 5x5 only in offline mode; existing nine-tile online limit is unchanged. Detailed imagery adds up to 16 central z16 GSI photo requests only on explicit approval. External XYZ folder mode requires offline and detail selection (see game/tools/EXTERNAL-XYZ.md). Old landcover-less tile caches require explicit refresh if permitted. New generated materials are required in both primary and deferred material commandlet modes; integrity tests include detail.mjs fixtures. No runtime network fetch. 0.3.4 material/target build hotfix is preserved.

## 0.3.6
Launch/build status displays the current tool stage, elapsed time, animated progress and live tail of the UE log. A stale-log warning is informative, not a failure or a percentage. Full log copy remains usable during processing. Actual compile hang cause cannot be diagnosed from the screenshot alone. No automatic cancellation of a long legitimate build; collect log if it stalls. Map acquisition has moved into native gameplay; the former map button now opens the data directory only. Windows PowerShell/UE execution requires real-device verification.

### 0.3.7
Existing environment menu can optionally install the Overture Python CLI in SDK/Overture, detect GDAL from SDK/GDAL/bin or PATH, and enable/disable the compatible Cesium flight preview. No map-download button; imagery and region requests originate in game. Preview is optional and uses the separate UE cache identity. Progress/log copy, exact-base update and handoff remain unchanged. `node game/tools/test-atlas.mjs` tests image/vector adapters with fixtures; `g++ -std=c++17 game/tools/test-map-projection.cpp -o projection-test` compiles the same math used in the UE HUD (no UE runtime involved).

## 0.3.8 Windows NetFxSDK diagnostics
Checks both registry views before a fresh build and in environment inspection. Missing/invalid registration is reported as a warning, not a substitute for UnrealBuildTool. On the exact SwarmInterface/NetFxSDK failure, reports the Visual Studio individual SDK component to install. No registry edits, no engine source patches, no automatic Visual Studio install. Runtime and targeting pack alone do not replace SDK.

## 0.3.9: Rule-based Earth
On launch, the manager prepares the Overture and Sentinel-2 Rasterio/GDAL runtime in SDK/Overture using an existing Python installation. Errors are logged and do not block UE compilation. Existing GDAL commands are reused when present. Cesium mode now attempts ground collision landing rather than forcing flight continuously. No change to the exact-base update protocol. Existing 0.3.8 NetFxSDK diagnostic is retained; Visual Studio .NET Framework SDK may still need installation. Game source tests include ground conditioning and vector request budgets. UE real build remains unverified.

## 0.3.10: UE5.9 compiler hotfix
Fix pawn pointer type inference and inherited Owner/Mesh name collisions reported by the Windows compiler. Source integrity check now includes regression guards for these expressions. No SDK reinstall or warning suppression required.

## 0.3.11: Procedural City / Grade-separated roads
- Preserves 0.3.10 compiler/log fixes. Exact-base updates available from 0.3.9 and 0.3.10. No SDK/data migration required.
- City plans are produced in the runtime map worker; no dedicated service and no new automatic public MVT harvesting. Overture v2 vector cache retains road flags/roof metadata; v1 remains available offline. Existing imported tiles may need a fresh data fetch to gain attributes.
- UE renders inferred junction surfaces and bridge decks/piers, plus regional roof geometry and batched window/door decoration. Tunnel flags are retained and not drawn as surface roads; actual tunnel excavation/portals, surveyed bridge clearance, traffic graph and Epic PCG GPU compute are not implemented.
- Cesium preview: F/detail warp prepares the local world, then switches to it on success; no simultaneous Cesium/local surface blending or return-to-Cesium path until restart. Desktop map worker required.
- Node tests and mock package/asset checks only; actual UE compilation, rendering, collision and performance need device verification.

## 0.3.12: Reality-first map
Regional procedural visual synthesis disabled. Raw imagery and DEM remain authoritative; bounded collision-only repair of isolated road extrema. Missing 3D is explicit. See game/README.md for optional authorized observed tileset interface and limitations.

## 0.3.13: Observed 3D source selection
In experimental Cesium ground mode, initial landing, warps and selection-region boundary crossings select a verified public dataset URL (Luxembourg City trial photomesh or PLATEAU textured LoD2 candidate) without requiring a hand-authored config. Existing explicit buildings-only override takes precedence. Compatible Cesium plugin is still required and must be enabled via environment settings. The normal local mode remains available. See game/README.md for limits, credits and ground checks.

### 0.3.14 Observed surface fallback
Source-height-only local LoD1, aerial roof projection, official Swiss building tileset selection trial, GLB/b3dm audit and observed ground-loss guard. See game/README.md for limitations. Source and portable tests are not UE runtime validation.

## 0.3.15 — noncommercial data sources

Noncommercial Night Relay enables EOxCloudless, local FABDEM and GBA Part II by default. `NIGHTRELAY_NONCOMMERCIAL=0` before launching disables these adapters; NC active region is not reused on restart. See `game/tools/NONCOMMERCIAL-DATA.md` for individual source licensing, download links, and folder layout. Raw data and derived caches stay in `Data/World`; no source ZIP or handoff contains them. GBA input pairs are indexed on launch with optional Fiona/ijson; errors are recorded by the existing geodata fallback and do not block UE build. Large upstream data downloads are not automatic yet. No region-style generated assets.

## 0.3.16 — regional data acquisition
The geodata worker attempts bounded official FABDEM and GBA releases when NC is enabled, independently of UE's game thread. Fiona/ijson are checked at launch even without user-provided files. The new data, retry markers, and SQLite indexes remain in Data/World. No SDKs, caches or data included in source updates. Set NIGHTRELAY_NC_AUTO=0 to use only local NC files; NIGHTRELAY_NONCOMMERCIAL=0 disables NC sources.

## 0.3.17 – Regional Reality streaming
See game/tools/STREAMING-317.md. Adds Swiss imagery, independent MSFS cache-pack lookup, resumable GBA data acquisition, optional local Draco/Meshopt decode tool and bounded Cesium contact-triangle retention. UE/Cesium/GPU execution is not validated in the source-only build environment. Source updates remain exact-base; no external packages or cached imagery bundled.

## 0.3.18 – live repair bridge and integrated MSFS export
- The normal update ZIP includes `game/tools/msfs-exporter/` (separately licensed GPL-3.0 source, license included). No separate ZIP installation. Manager `航空写真・キャッシュ設定` registers the existing DiskCache directory and provider JSON once. Example schema: `{"allowGameUse":true,"license":"<actual provider permission>","attribution":"<actual provider credit>","keyTemplate":"https://example.invalid/{z}/{x}/{y}.jpeg"}`. The example is NOT a provider or license. Only explicitly authorized, already cached data is extracted by a separate process. No Google/Bing network interception. Delete the config and associated derived caches if permission changes. The runtime map/atlas worker automatically selects the current region and falls back on incomplete caches. The Python executable is supplied by the existing geodata environment.
- GBA indexing now runs in a detached worker with per-database OS locks and atomic publication. Logs for automatic bundles are next to the database (`*.index.log`); manual import worker logs are under Logs. Unfinished SQLite files are not used. On interruption the next regional job can retry indexing; this does not guarantee instant ingestion of multi-GB files or immediate refresh while standing still.
- RDG experiment: set `NIGHTRELAY_RDG=1` in the process environment before launching the manager to enable a separately keyed build with the NRRepairCompute runtime plugin. Default stays CPU to avoid blocking the normal UE build until compiled on a supported engine. It uses a global shader, structured buffers and asynchronous GPU readback on SM5-capable RHIs. Mobile feature levels and actual GPU execution are not verified. No performance claim.

### 0.3.19 — live enrichment / prepared observed collision
- Z18 regional detail: 16×16 children, up to 64 new tiles per detail request; complete set only, lower LOD fallback. Map viewport supports z18 on demand. Detail JPEG decode on worker, texture upload on game thread. 4096² BGRA is 64 MiB before upload; no performance guarantee.
- Desktop live-enrichment worker fetches Overture road/building data in Cesium mode (official CLI, cache-first), polls completed GBA SQLite revisions in local mode and replaces building tiles without replacing terrain. Defers updates close to existing/new buildings; GBA noncommercial mode respected.
- Prepare observed collision before source LOD disappears; enable only if old source is absent and backup contact verifies. Keep bounded snapshots, fall back to safe wait. No guaranteed uninterrupted vehicle motion.
- RDG road-hole candidates batch up to 25 around previously confirmed contact; independent height and source road/protection checks, CPU revalidation, untouched render geometry. No full-mesh GPU rewrite.
- Optional NIGHTRELAY_CHAOS=1 stages the official ChaosVehiclesPlugin and wheel-contact LOD adapter for a configured/possessed wheeled pawn. No car asset or driving/possession UI included. Standard CPU/character build unchanged.
- Unreal Engine / Cesium / RDG / Chaos runtime not tested here; tests are portable or simulated.

### 0.3.20 — asynchronous collision preparation / live photography / vehicle input
- Current ground snapshot remains separate from a candidate async PMC cook. Candidate is isolated from world collision, component-local trace verifies its contacts before replacing the inactive backup. Stale pawn/warp/time/distance results are discarded; emergency wait still available. Does not guarantee seamless high-speed travel.
- Observed-road repair evaluates up to 81 points over a 9x9 lattice, each road file parsed once per request. RDG classification distinguishes small isolated rises from holes; rises are diagnostics only, no deletion of original triangles/colliders. Certified holes still get CPU verification.
- Local ground mode: a dedicated current-tile worker acquires z18 photo tiles in batches of at most 64, bounded by byte/time budgets, reuses the cache and publishes only a complete atlas. Existing lower LOD stays while waiting. Japan/Swiss providers only, no automatic bulk prefetch. External approved photos retain priority.
- Optional Chaos build: configured, cooked AWheeledVehiclePawn with skeletal mesh, physics asset and wheels required. V spawns, E enters/exits (clear space and stopped vehicle), W/S throttle/brake, A/D steer, R reverse at rest, Space handbrake, M map. Exit before warp. Use NIGHTRELAY_CHAOS=1 and NIGHTRELAY_VEHICLE_CLASS=/Game/...BP_Car_C or [NightRelay.Vehicle] PawnClass. No rigged asset is bundled; a correctly configured vehicle Blueprint must already be present/cooked.
- UE, GPU shader, runtime physics cook and driving are not verified in this environment. Portable policy and worker tests are not UE compilation.

### 0.3.21 — observed mesh triangles and local vehicle templates
When the selected UE installation contains a supported TP_VehicleBP or TP_VehicleAdvBP Content tree and a recognized vehicle Pawn asset, staging copies the local template content and sets its cooked class automatically. The source update contains no Epic binary assets. Set NIGHTRELAY_CHAOS=0 to opt out; NIGHTRELAY_CHAOS=1 still enables the manual custom Pawn route. Templates absent, shared-feature-pack references, or unsupported layouts require a compatible installed template/custom Pawn. The runtime verifies skeletal mesh, physics asset, wheel classes and bone names. UE packaging/Blueprint input compatibility has not been tested here. Local template assets are subject to Epic's applicable terms, not the project's source license.

Vehicle LOD preparation probes at half and full predicted displacement (0.5 s, capped at 10 m) from measured wheel contacts, uses only actual observed triangles, and keeps the existing async Cook/contact verification. It does not extrapolate ground or certify uninterrupted driving. RDG receives original contact triangle XYZ plus query XYZ, rebased to each candidate, checks barycentric interpolation before classifying a hole. CPU remains the standard path until shader compilation is validated.

The offline semantic-mesh.py tool can make a collision-only filtered copy from independently supplied high-confidence transient-object annotations and underlying observed ground. It rejects shared vertices, protected objects and missing ground samples; it is not an automatic semantic segmentation model or live Cesium removal. Helsinki 2024 and Clermont-Ferrand source selectors use bounded trial regions; root JSON verified via public sources, streamed rendering unverified.

### 0.3.22 — UE compiler hotfix and observed traffic preparation
- UE 5.9 reported C4458 in `ClearPreparedGround` and `ClearRetainedGround`: rename the local pointers, preserving actor destruction. Regression guard scans member bodies. No compiler-warning suppression.
- Vehicle prediction samples up to 30 m (one second of measured speed), in steps no greater than 5 m, stopping on missing or incompatible observed geometry. Existing collision cook lifetime and conservative activation rules still apply; this is not a guarantee of uninterrupted high-speed driving.
- `traffic-graph.mjs` derives physical topology from official Overture segment connector IDs, including interior connectors. New vector downloads publish a SHA-256-checked traffic sidecar; old vector caches still work. Preview route candidates exclude segments with unhandled restrictions/structure rules. Not yet an NPC driving authorization or traffic simulation.
- `semantic-image.py` accepts a local SegFormer safetensors model and street-level image; optional torch/transformers are not bundled. Output is evidence only, not authorized removal. `recover_texture` copies pixels only from a separately registered, rights-confirmed observation with verified road and protection masks. No hallucinated inpainting, original unchanged. Model inference and Cesium UV integration remain untested/unconnected.
- CRAIG Aurillac and Issoire: root JSONs inspected, conservative inner region selection added; source credits and FEDER retained. UE/Cesium actual stream and rendering remain unverified.

## 0.3.23 — Semantic Evidence & Directed Traffic Preview

- Manager: `実写AI識別（試験）` chooses a registered, permitted street-level image and invokes `game/tools/semantic-setup.py` in an isolated `SDK/SemanticAI/venv`. The NVIDIA SegFormer-B0 Cityscapes 512x1024 safetensors model is pinned to revision `e2dbe0ff90e176977d6bc85bb0d946ebfbde8363`; official weights SHA-256 `3d1e7cbe1334f36c20cc9eea4ab4014539dd0f2ab36b314445120c7a591af437`. The model card/license must be reviewed and accepted before setup, and the NC disable switch is honored by the manager. No weights are redistributed. `semantic-setup.py` supports CPU/CUDA/MPS selection via CLI when the appropriate Torch device runtime is installed. CPU is the GUI default. Model downloads and actual pretrained inference have not been tested here (DNS unavailable, Transformers missing).
- `mesh-uv.mjs` extracts TEXCOORD_0, material-bound embedded image and SHA-256 from local decoded GLB/b3dm, rejects unsupported UV transforms. `semantic-uv.py` maps mask/confidence samples onto triangle candidates only with an independently registered street-photo domain and matching image hash. An arbitrary texture atlas is not a street photograph. `NRLoadedMesh::ContactTriangle` can snapshot matching Cesium contact UVs/material index, but material index is not a persistent texture identity. There is no live texture-to-model inference, no automatic semantic deletion, no modification to source mesh/texture, and no new certification of road ground.
- `traffic-rules.mjs`: directional access, linearly referenced ranges (an intersecting denied range blocks the whole connector-to-connector edge), simple prohibited transitions, mph/km/h speed caps; unsupported conditional restrictions, multi-segment turn sequences, min/variable speed, bridge/layer flags and unknown scopes are conservatively excluded. 20 km/h is a simulation cap, not an inferred legal limit. Graphs store `rulesVersion:2`. Old vector caches remain valid; a network refresh upgrades only graph sidecars when permitted, retaining geometry on failure. No inferred connectivity at crossing coordinates.
- `traffic-sim.mjs`: one-direction-per-link seed generation and abstract fixed-step traffic, 4,096 agents maximum, 8 m headway, stop before the connector. This is a data-level reference implementation; no traffic signal or lane choice is inferred. `NRTrafficRuntime.h` optionally spawns up to four rigged Chaos vehicles on short, straight local-road links with continuously sampled surface, obstacle sweep, speed cap 3 m/s, and no traversal of unverified intersections. Only enabled by explicit `NIGHTRELAY_NPC=1`; use manager traffic preview settings. No automatic NPC driving in Cesium mode; no road lane attribution or collision avoidance guarantee.
- `NRMassTraffic` optional UE module (`NIGHTRELAY_MASS=1`) uses FMassEntityManager entities/fragments, current local graph, capped fixed-step link following and headway/stop envelope; no actors or visuals are created for far entities. Separate build cache identity. Not a finished MassTraffic/ZoneGraph or MassRepresentation integration; no measured UE performance. Manager traffic settings persist under `Data/World/traffic-preview.json`. Default builds leave experimental Mass disabled.
- Tests: local JS/Python/C++ tests and mock staged builds; UE5.9/Chaos/Mass/Cesium actual build, model inference, and live collision behavior remain unverified. Reality-first data and original map caches preserved.

### 0.3.24 — Resident AI & multimodal transit
- Standard exact-base update from 0.3.23. The resident local semantic worker uses an OS file lock, atomic job/results, a single model per device queue, and a 180-second idle exit. Explicitly submitted street photographs only. Registered UV jobs may produce face candidates, never removal authorization. The opt-in `NIGHTRELAY_CESIUM_SNAPSHOT=1` path copies one bounded, uncompressed RGB texture and its verified contact triangle/UV to `Data/World/semantic-snapshot` (actual location follows NIGHTRELAY_WORLD_DIR); it requires permission to copy that source, refuses unsupported texture layouts and does not infer from unknown UV atlases. It is source-only, not runtime verified.
- Public transit: Manager `公共交通GTFSを追加` imports a local GTFS ZIP with user-confirmed source and license, and `世界の空港・滑走路を取得` retrieves OurAirports public-domain CSV. GTFS feeds remain separate by archive SHA. Calendar exceptions, service-day hours above 24, route shapes, schedule interpolation, bus/rail/ferry and extended aviation classes are handled. Frequency-only or invalid schedules are skipped; missing shape never becomes an invented route. Airport/runway geometry is infrastructure only, not live flights. The game invokes a separate local worker every 45 seconds and draws nearby schedule estimates, stops and airports on its globe (zoom >=8), using actual UTC converted to feed timezone. No train, bus or aircraft Pawn or boarding implementation yet. No feed is auto-selected by region, and no global data is bundled. Sources: https://gtfs.org/documentation/schedule/reference/ ; https://developers.google.com/transit/gtfs/reference/extended-route-types ; https://ourairports.com/data/ .
- Overture regional cache now emits a separate mobility sidecar for observed footways, rails, and water links. Pedestrian preview (same opt-in NPC setting) uses dedicated unrestricted footways, ground probes and collision sweep; six existing placeholder character models at most, no walking into crossings. NPC car preview follows the observed polyline with corner-speed reduction; still stops before unverified intersections. No assumed lane offsets or real signal phases. Reference traffic-control module tests explicit lane/phase evidence, junction reservations and Mass/Chaos state handoff hysteresis; native Mass-to-Chaos same-agent transfer and real signal data integration remain unimplemented. UE, Cesium, Chaos, GPU and trained-model execution remain unverified here.

### 0.3.25 — Scheduled transit previews and Mass/Chaos handoff
- Existing imported GTFS feeds retain map markers. Re-import the same GTFS ZIP to obtain per-stop pickup/drop-off rules; old records do not grant boarding permission. Enable NPC in the traffic preview settings. The worker emits bounded 61-second trajectories for nearby rail/bus services only with SHA-verified Overture surface geometry and directed-road evidence. They are timetable estimates, not live vehicles. Rail elevation, tunnels, elevated tracks, signals, actual bus lane offsets, vehicle interiors and transfer journeys are not fully modeled.
- Local terrain mode only: schematic train/bus scene, E at a permitted stop to board/alight; support checks and region bounds apply. If streaming interrupts a preview, an emergency exit may be attempted on a verified adjacent surface. Exit before changing region. NPC walkers prefer the end of existing dedicated footways nearer a stop or airport; no cross-road or complete terminal routing yet.
- Build-time original schematic bus/train/aircraft OBJ generation and optional UE import, fallback basic shape vehicles. No external commercial vehicle assets or actual liveries included. The flight component applies low-order SI aerodynamic/thrust forces to a configured physics root; no flyable aircraft Pawn, pilot controls or route simulation yet. It is not real aircraft training software.
- With NPC and Mass enabled and Chaos available, the same Mass entity is claimed on successful near-vehicle spawn, remains represented in the abstract graph as a physical reservation, and receives projected position/speed updates. Demotion returns the final state. Low-speed preview limits and existing no-unsignalled-intersection restrictions remain. No automatic runtime proof of UE compatibility.
- Tested pure Python motion/evidence/OBJ and C++ projection/flight math; UE Editor import, Chaos/Mass runtime and scene boarding require real UE validation.

### 0.3.26 — Automatic setup / transport dynamics

The Manager header now uses the actual active manifest version. Test-only AI and traffic buttons and the manual airport fetch are removed. Source integrity verifies the active source only; regression scripts remain in source. Both launch and build prepare the geodata Python environment, timezone data and asynchronously refresh public airport data. If Python is absent and winget exists, try Python 3.12 user installation. NPCs enabled by default; Mass build tried automatically, with logged retry without Mass if the first build fails. UE/Epic login, unavailable SDKs and provider-specific permissions may still need user action. AI models are not preloaded for unsupported input domains; the original semantic CLI remains available after license review. This version does not silently accept unrelated third-party image rights.

Regional GTFS refresh: HSL (Helsinki Region Transport, CC BY 4.0, https://www.hsl.fi/en/hsl/open-data), Nagasaki Prefectural Bus (CC BY 4.0, https://data.bodik.jp/dataset/420000_nagasakikeneibus). Local player coordinates select a fixed feed; they are not sent as query parameters. Per-source locks, daily TTL, 15-minute retry cooldown and atomic cache publication. Official network download not tested here. Other regions retain optional manual imports. Airport cache refreshed weekly. Journey CLI: `python -B game/tools/transit-data.py journey FEED.json ORIGIN_STOP_ID DEST_STOP_ID ISO_TIME OUTPUT.json` (same-stop transfers within one feed, scheduled only; no invented walking links; not wired into NPC AI yet).

Rail: schematic 2-car preview only where entire formation has observed rail evidence. Bogie positions and spacing from actual route, no claim of actual train consist; rear visual added to existing scheduled preview. No physical coupling or bogie dynamics. Cabin meshes have seat geometry and openings; doors toggle on permitted stops, no collision or character walking inside. Bus remains scheduled kinematic preview (no rigged Chaos bus). Flight control torque and multi-point buoyancy/thrust/rudder force components require configured simulated root, explicit water coverage and appropriate gameplay vehicle assets; no pilot Pawn, automatic takeoff/landing, navigable water integration or ship controls wired to player yet. UE5.9 compilation not available in this environment.

### 0.3.27 — Transport controls and reference-inspired HUD
- Game HUD follows supplied screenshots: north-up road-vector minimap at lower left (location-only if data absent), compass, stamina, speed, attribution, unarmed equipment panel (Tab), waypoint (open M, select point, G). No invented health/wanted/weapon values or turn-by-turn directions. Mini-map vector reads are throttled and clipped.
- F7: spawn schematic aircraft near a verified local runway (OurAirports width/length and ground traces); E board/exit, W/S change throttle, A/D roll, up/down pitch, Q/R yaw, Space ground brake. Flight/ground transitions are simple rigid-body physics, not full aircraft gear or a real aviation simulator. Current loaded region only; region transition while occupied is blocked. No real flight routes are inferred.
- F8: spawn a schematic vessel only when a locally supplied, licensed verified water-surface cache exists. `Data/World/water-surfaces.json` contains `{ "surfaces": [{"source":"...", "license":"...", "terrainSource":"<exact current terrain attribution, compatible vertical datum>", "surfaceHeightMeters":0, "polygon":[[lon,lat],...] }]}`. Polygon is a single verified water footprint without holes and must fit current region; do not use synthetic or guessed values. No default cache or automatic water-surface acquisition yet. W/S throttle, A/D rudder, E board/exit. Boat needs verified submerged terrain/clearance. Floating points outside the authorized polygon disable buoyancy; no fabricated water rendering. Aircraft/boat assets are original schematic geometry, not real branded craft.
- F9: spawn a separately rigged Chaos bus, only when the local licensed asset bundle is installed under `SDK/VehicleAssets/Bus/Content` (original /Game paths preserved; exactly one BP_NRBus/BP_BusPawn/Bus_Pawn). Build staging discovers it automatically and validates wheel bones/physics asset at runtime. No rig asset is bundled and no car substituted as bus. The scheduled transit bus is still kinematic.
- Train preview draws coupler between verified carriage endpoints. NRRailCouplerComponent additionally creates a real physics constraint for independently simulated rail bodies; not attached to kinematic scheduled trains, which still need physics bogies.
- NPC scheduled transfer: a bounded exact-stop two-leg plan from active GTFS with boarding/dropoff and minimum transfer time, an existing nearby pedestrian may board/exit/board by exact service ID, only within checked distance and with clear ground. No invented walking/platform links. Only one NPC transfer at a time; actual UE execution unverified.
- Added GTFS catalog Auckland Transport (CC BY 4.0) https://at.govt.nz/about-us/at-data-sources/general-transit-feed-specification and VBB (CC BY 4.0) https://unternehmen.vbb.de/digitale-services/datensaetze. Official links known; live feed downloads and provider redirects unverified. Cached old airport files refresh under a new cache key to include runway width. No test buttons added.

### 0.3.28 — Navigation and gameplay state

Normal build detects installed Third Person template character content and stages Manny plus Animation Blueprint only in the build workspace. Missing template retains the placeholder. Route requests use SHA-256 checked local graph cache, not paid APIs. G: set waypoint on map; 1/2: hands/flashlight; F: flashlight (map detail action remains on F when map open); H: use medkit; F10: route time trial in road vehicle. Regional water polygons are fetched by the normal runtime worker, independently of noncommercial toggles; no water elevation is inferred. No separate test UI. UE runtime compilation not tested here.

### 0.3.29 — UE Asset Recovery / transit isolation
- Exact-base from 0.3.28. The provided UE 5.9 log (0.3.27 launch) reports `UVs.IsValidIndex(VertexData.UVIndex)` in `InterchangeOBJTranslator.cpp:228` while importing `SM_TransitBus.obj`. The 0.3.28 source retained that vertex-only OBJ writer. Export now uses triangulated convex polygons with valid per-corner planar UV indices and explicit face normals for all four schematic vehicles.
- Required materials and optional transit meshes run in separate content-only projects and separate editor processes. Required material checks and render/deferred Cook fallback are unchanged. Optional import must exit zero, save all four meshes, produce its own marker and not collide with required assets; only then is its folder copied. Native ensures, missing meshes/marker or spawn failure yield a warning and runtime fallback, not a false success. Destination copy failures remain fatal. UAT Cook/package and artifact verification remain mandatory. Build receipt and Manager result report the optional transit mode; no new UI button or engine/SDK modification.
- Fallback buses and rail cars have hollow cabins, door openings and seats; aircraft/boat fallback visual scale is distinct and resets when configured. Physics and geographic data contracts unchanged. These are original schematic gameplay assets, not observed world data. Tests: `python -B game/tools/test-transit-obj.py`, `node manager/platform/test-transit-assets.mjs`, `node manager/platform/test-materials.mjs`. No UE/Windows runtime execution in this environment.

### 0.3.30 — Persistent player state and water providers
The existing Manager sets `NIGHTRELAY_SAVE_DIR` to `Data\SaveGames` under the installation root, independent of immutable version/build workspaces. No test controls were added. F5/F11 save/load in the game. Existing `water-regional.mjs` worker automatically requests ETOPO and HydroLAKES regional data in parallel; failures do not block launch or region vector retrieval. The provider caches remain under Data/World and are not bundled in updates or handoffs. Existing `NIGHTRELAY_NPC` opt-in for pedestrians is unchanged. Police vehicles and physical race opponents require the already supported cooked Chaos vehicle configuration. Optional `PolicePawnClass` and `RacePawnClass` settings override the standard `PawnClass`. 0.3.29 asset recovery and exact-base package protocol are retained.


## 0.3.31 — Build recovery
The 0.3.30 diagnostic shows successful material and four transit imports, then RunUAT exit 3221225794 (0xC0000142) before output. Windows retries that specific pre-output failure once in the same staging workspace, using the engine's bundled .NET host and AutomationTool.dll if the runtime configuration matches; otherwise retries the official wrapper. Logs record both exit codes, output length and mode. No general compiler or Cook failure is suppressed. Fix UE 5.9 TObjectPtr<APawn> deduction in transit and road AI using explicit APawn pointers. Windows/UE execution remains unverified in this environment.


## 0.3.32 — Character Compiler Hotfix
UE 5.9 build log: UAT reached UBT, which reported C4458 in `ANRCharacter::ApplyOutfit` (local `Mesh` hides `ACharacter::Mesh`). Rename to `SelectedOutfitAsset`; retain skeleton compatibility and all outfit behavior. Also remove C4457 local/parameter shadow in `NRTransitScene.h`. Source regression checks only; actual Windows UE compile and Cook remain unverified. No new manager buttons or SDK changes.

### 0.3.37 build reuse
Verified generated assets persist under `Data/BuildCache/GeneratedAssets` across source updates; receipt SHA-256s, generator files and engine identity gate reuse. Invalid entries are regenerated, not substituted into a release. Exact-base source validation, Turnkey, UBT, Cook and artifact validation remain mandatory. Mass-disabled retries require a concrete Mass diagnostic. No extra UI controls.

0.3.39: `compile-preflight.mjs` checks runtime Engine public header references in the staged NightRelay module before SDK verification and generated assets. Compiler diagnostics are collected only from the failing phase (not optional earlier asset work) and deduplicated, with full raw UAT log retained. Static preflight is deliberately not a substitute for real UBT/UHT compilation. No UI test button is added; normal build/launch runs the check automatically.

### 0.3.42 — Detailed imagery / MSFS exchange (direct update from 0.3.40)
Normal terrain loading prefers complete verified cached z18/z17/z16 imagery from an approved XYZ pack or regional provider, with a bounded first z16 pass at the center (fallback to base if incomplete), then warms z16 after base fringe data. Live imagery uses up to four bounded concurrent official regional requests, stages incomplete atlases, and can select a higher complete MSFS exchange atlas directly. Existing separate GPL offline exporter supports 16/64/256 cached children, with source permission and SHA checks. No Google unofficial requests, interception, TLS bypass or credentials. Existing aerial-photo/cache manager control configures the approved cache. Far terrain and draped road meshes do not cast redundant shadows; nearby building/player shadows and collision remain. Texture dimensions and credits logged. No Windows/UE build or actual MSFS/Google data test performed here.

### 0.3.43
0.3.479 以降の地域データ設定は game/tools/OPEN-EARTH.md を参照してください。

0.3.45: Existing normal Windows launch/build checks for matching official Cesium release using the existing geodata Python interpreter. No extra Manager button, no engine downgrade, no overwriting existing plugins. SHA-256 digest and exact descriptor version required. Official no-match cached 24 hours in Data/BuildCache/Cesium; regional build continues and logs Cesium status. Disable automatic acquisition with NIGHTRELAY_DISABLE_CESIUM_SETUP=1. A source-only or unavailable binary is not considered installed. UE 5.9 release binary was not available in official releases checked on 2026-12-15; use an already installed supported engine with matching binary or a separately validated 5.9 plugin. Source compilation and Windows execution are not verified here.

0.3.46: normal Windows launch/build attempts official Cesium source compilation for UE 5.9 when no exact official binary is available. Source and build log under `Data/BuildCache/Cesium/src-*`; the exact fetched commit is recorded in the installed plugin's receipt. CMake native install, isolated plugin input, UAT BuildPlugin, descriptor/runtime/header verification, then atomic install; existing plugin not overwritten. Git/CMake auto-install via winget if missing, VS C++ toolchain required. Failed attempts retain work and are throttled for one hour. Existing environment selection dialog offers automatic measured-3D priority (removes explicit local/preview selection) instead of forcing a fixed coordinate. `NIGHTRELAY_DISABLE_CESIUM_SOURCE=1` and `NIGHTRELAY_RETRY_CESIUM_SOURCE=1` are optional diagnostics, not needed for normal launch. This source build is experimental; Windows compilation not performed in the development container.

### 0.3.47 — Measured-world readiness gate
The user screenshot explicitly shows `Cesium plugin not built`. Windows auto/preview launch and build now require a verified installed Cesium runtime and headers, instead of silently packaging the regional renderer. Explicit local mode is still available through existing environment selection. The combined preparation reports official release and source results, tries source even if release metadata fails, exports a bounded native log tail into Logs/Cesium-setup-latest.log, and invalidates the previous failed-build cooldown once by recipe revision. Source builds select an installed UE-preferred MSVC family when recognizable, including the upstream vcpkg toolset setting; otherwise log the compiler-selection limitation. No global compiler config change. Runtime logs distinguish requested datasets from verified ground. No new buttons. Windows UE/Cesium compilation and actual photomesh coverage/rendering remain unverified.

### 0.3.48 — Exact-base package repair
Rebuilt using the canonical Manager writer from 0.3.47. Direct Windows CLI builds prepare missing Cesium before packaging, using the configured Python where available, with bytecode generation disabled. Explicit local mode and setup opt-out are retained. The source packager excludes Python interpreter caches; strict ZIP path and SHA checks remain enabled.

### 0.3.49 — Cesium Insiders toolchain discovery
Includes prerelease VS instances, checks real x64 compiler/linker and vcvars, prefers UE compiler family, verifies CMake generator capability, sets vcpkg VS instance, and retries tool-discovery errors without the expensive-build cooldown. Native Windows compilation remains to be verified.


### 0.3.50 — Cesium explicit x64 MSVC/Ninja build

- Fix the observed VS 2026 Insiders/MSB8020 failure: do not request a VS 2022 v143 MSBuild project generator for Cesium Native. Initialize the installed UE-preferred x64 compiler via vcvars and use Ninja with the selected cl.exe. Install Ninja if absent through the official package manager.
- Before expensive source retrieval, configure, compile, link and run a small x64 C/C++ Windows SDK executable. Reject a different compiler or missing SDK environment.
- Explicitly pass the selected UE installation to Cesium's extern CMake project and vcpkg, set the upstream x64-windows-unreal triplet and compatible MSVC family. Isolate ezvcpkg/binary caches by UE, compiler and SDK; preserve shared downloads and other applications' caches.
- Use a fresh, shorter build path, retain detailed phase and errors, verify native libraries before UAT and compare observed UBT compiler family before installing the plugin. Preflight/configure failures can retry on the next normal launch.
- The measured-world requirement remains enabled; no silent regional fallback or new Manager buttons. Windows compile, upstream dependency builds and actual 3D rendering remain to be verified on the target PC.


### 0.3.51 — Verified Cesium build checkpoints

Completed Cesium Native plugin input and completed UE BuildPlugin packages are checkpointed with SHA-256 inventories, upstream commit and toolchain identity (UE build metadata, editor module manifest, UBT, compiler, SDK and build tools). A later launch can resume after a UE plugin or installation failure without rebuilding completed stages. Invalid or incomplete checkpoint data is ignored; no unverified plugin is installed. Set NIGHTRELAY_RETRY_CESIUM_SOURCE=1 to bypass checkpoints for a clean source build. Source/native build failures before a completed checkpoint retain the existing cooldown. This is build infrastructure, not a new rendering feature; actual Windows build and measured scene rendering remain to be verified.

### 0.3.52 — Short-path Cesium build and launch recovery
Windows Cesium working files use a per-installation LocalAppData/NR directory with a temporary unused SUBST drive alias during the build (removed in finally). Original download and ABI-specific binary caches remain under Data/BuildCache/Cesium. The source configure/build stage can resume after a failure with the same verified Git checkout and toolchain; verified later-stage checkpoints remain supported. MSVC generated-object path length is bounded and native parallelism uses up to eight workers. GBA GeoJSON is read directly without Fiona, with ijson only for large input files; no GBA install/index work when no input pairs exist. The actual Windows compile and rendering still require verification.

### 0.3.53 — Resume completed Cesium configure

After a Native compile failure, reuse a complete Ninja configure in the same verified source/toolchain workspace. Keep the 0.3.52 dependency recipe and cache identity unchanged; never interrupt an ongoing build to apply this update. Missing or inconsistent CMake output triggers normal configure. Ninja still checks build inputs and may reconfigure when needed.

## 0.3.54 — Engine portability / migration
Recommended UE 5.8 latest patch as of 2026-12-15 (Cesium 2.32.0 official binaries support 5.6–5.8). Project build candidates remain 5.7–5.9; unknown versions discovered but gated until source compatibility is verified. 5.9 source fallback remains experimental. PLATEAU runtime 3D Tiles are streamed by Cesium, not the separately versioned PLATEAU SDK (v3.2.2 targets 5.5.4).
- Source .uproject has no fixed association. Manager sets association on the isolated stage; target rules use the selected UE defaults. Do not open or convert the managed source tree in the editor.
- Install UE 5.8 through Epic Games Launcher with editor and Windows C++ build components. Close running builds/game, apply the update, choose UE 5.8 under the existing environment/UE selector, then launch. Auto discovery favors complete SDKs, installed compatible Cesium, and the recommended stable release family. Existing pins and environment overrides are not silently changed.
- Check actual measured-world build and rendering before uninstalling 5.9 via Epic Games Launcher. Keep NightRelay Data, SDK tools, History, and Logs. No engine is uninstalled or downgraded by Manager. Engine-specific generated assets/build outputs are not reused across incompatible SDKs; UBT and editor module manifest participate in the fingerprint. Shared geographic data remain outside UE.
- Engine descriptor/readiness and Cesium archive checks are preflight only. Actual UE 5.8 compilation, plugin download and live original-color 3D rendering have not been tested in this container. First package still requires compilation/cook.

## 0.3.55 — Material graph compatibility
UE 5.8.4 log confirmed Cesium 2.32.0 and SDK readiness; the next failure was `Material wiring failed A`. Asset generation now discovers actual Lerp/Multiply input names and uses the documented default RGB/scalar output selector. Only the isolated editor commandlet uses English culture; the user UI is unchanged. Solid-color materials no longer create unused Lerp/texture nodes. A deterministic graph failure is reported immediately with pin details, not retried in NullRHI; actual render failures still retain the separate deferred Cook path. Run `python -B manager/platform/test-material-graph.py` and `node manager/platform/test-materials.mjs` for mock regression tests. Actual UE compilation remains required.

0.3.59: Manager launch/update remains unchanged; all added reconstruction and
registered-survey ingestion is runtime-only. Existing vector cache upgrades only
building attributes (stable ID, roof direction); traffic data remains reusable.

### 0.3.63 regional-first launch

Ordinary Auto/Local mode now packages the generic runtime compositor without a Cesium dependency. An explicit earth-preview.json with enabled: true or the opted-in Google visual-only environment still uses the compatible measured plugin and its preflight. No SDK or user map cache is deleted. The recommended engine policy continues to prefer 5.8 unless a user pin or build-readiness result specifies otherwise. The first launch of a new source manifest may still require UBT/Cook; identical repeat launch uses the existing verified package.

### 0.3.77 Windows .NET Framework SDK recovery

The recommended route is an explicit, one-time choice of the [Microsoft .NET Framework 4.8 Developer Pack](https://dotnet.microsoft.com/ja-jp/download/dotnet-framework/net48), not the Runtime. The [developer guide](https://learn.microsoft.com/ja-jp/dotnet/framework/install/guide-for-developers) describes the SDK and targeting pack. The user sees the installer and approves elevation; no silent fallback, license acceptance or forced restart is requested. The installer is not in this ZIP. The manager fetches the pinned HTTPS offline package, checks size, SHA-256 and Windows Authenticode publisher, and retains a read lock from verification through execution. A changed package fails closed.

Alternatively, signed vswhere selects an existing complete C++ instance. [Visual Studio Installer modify](https://learn.microsoft.com/en-us/visualstudio/install/command-line-parameter-examples?view=visualstudio) runs from a different working directory with that installation path, both 4.8 components and no bootstrapper-only --wait option. The manager waits for the actual exit code. [COR_E_OPERATIONCANCELED](https://raw.githubusercontent.com/dotnet/runtime/main/src/libraries/Common/src/System/HResults.cs) is a cancellation result, not evidence that the user clicked Cancel.

Both registry views are inspected for a root kit, Include/um and a nonempty Lib/um/x64/mscoree.lib. Missing, incomplete, inaccessible, cancelled, busy and restart-required states are differentiated. A successful exit alone is insufficient: one automatic build retry is permitted only after verification. Logs/NetFx-*.log records the selected channel and outcome without a VS installation path. test-netfx.mjs and test-netfx-recovery.ps1 use fixtures, not an elevated Windows installation or an Unreal build.
