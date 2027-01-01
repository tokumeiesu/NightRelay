# Surface fusion 0.3.66

The near-patch worker prefers registered facade imagery, mapped roof tags,
surveyed footprints, source heights and storey counts. A height fit tests both
axes for gable, shed and hip shapes against half-metre LAS samples. Reject
low coverage, flat data, large residuals and implausible rises. Only the
relative fitted rise is applied to the source height and local terrain.

Without reliable elevation coverage, high-resolution aerial contrast can
suggest a ridge direction. Height and pitch for this case are estimates.
Flat roof borders, windows, sills, lintels and reveals are visual estimates.
Wall color sampling uses intermediate RGB returns near the footprint. It can
pick up vegetation and shadows. Where missing, a palette can be inferred
from the source photo. A coarse satellite tile is never used to fit pitches.
The renderer uses the original collision shell. Floor-only Overture models
are visual-only, 3.15 metres per floor, without collision. Set
NIGHTRELAY_ESTIMATED_DETAIL=0 before launching to omit inferred facade
layout, floor-only volumes, palette, parapet and aerial-only shape estimates.

## Optional color point clouds

Run cloud-grid.py with the geodata Python interpreter. Arguments are output
folder Data/World/cloud-grid, metric projected EPSG number, a short credit
including licence, and one or more distinctively named ZIPs containing LAS
point format 3 with metric elevations. Use unique filename stems before the
first period. Index only data authorized for derivatives. This step is
independent of city or country. Normal play selects registered grids by
bounds. No per-city geometry is packaged into the executable.

For Tokyo only, import-tokyo-cloud.mjs accepts --accept-tokyo-terms LAT LON
after reviewing the published terms. It uses NIGHTRELAY_WORLD_DIR, fetches
at most four files for the requested patch and does not run at game launch.
Use EPSG 6677 and credit the Tokyo Metropolitan Government, Tokyo Digital
Twin project 2024 (CC BY, processed).
https://www.geospatial.jp/ckan/dataset/tokyopc-23ku-2024

The worker caches fitted evidence per patch in surface-cache-v1. Changes to
imagery, ordered footprints, source heights, script or grid timestamps trigger
reanalysis. Missing Python dependencies leave base geometry intact. Run
test-surface-fit.py and test-surface-fit.mjs for regression checks.

## 0.3.67 street-facing walls

frontage.mjs builds a local index of footprint edges and ground-level roads
in the resident Z14 parent. Three outward rays per edge estimate available
space, road exposure and obstructed lower floors. Candidate entrances are
limited to one visible street edge per building. At the outer parent border
a missing neighbour can cause a wrong classification. Adjacent heights are
relative to their foundations and the estimate does not model steep grades.

NRFrontage.h generates wall-local openings, trim, ledges and balcony relief
from these hints. Dimensions and glazing vary deterministically by source
identity, wall and floor. Registered image bindings override modelled details.
The camera distance tier is chosen when a patch is built. Farther buildings
keep simplified glass panels. The generated geometry has no collision.
For RGB point clouds, a wall needs at least three filtered returns on each
half for a two-ended color estimate. The result is a gradient, not a panorama.

Tests: node game/tools/test-frontage.mjs and the portable C++17 test-frontage.cpp.

<a id="scene-0368"></a>
## 0.3.68 近景合成と撮影データ

UE 起動時の既存の world-composite → surface-fit 経路で、近くの z17 パッチだけを処理します。個別の取得ボタンは不要です。データフォルダーは通常 Data/World です。環境変数 NIGHTRELAY_WORLD_DIR で変えた場合はそのディレクトリが基準です。

* 登録された外壁写真は専用の写真アトラスに残します。未登録面用の finish.jpg は 1024×1024、最大 2048 枠。外壁タグ・点群色・航空写真などを使った推定材質であり、現地で撮影した外壁写真ではありません。屋上の突出は平屋根の点群に局所的な高まりがある場合だけ、1 棟あたり最大 6 個。設備種類は判定しません。
* 樹冠は画像と、利用可能な場合は高さ情報から推定します。道路や建物のマスクは入力に収録された範囲に限られます。マスクが上限を超えた場合は樹冠を抑止します。上限 192 個/パッチ。道路や地表の物理判定には詳細形状を追加しません。NIGHTRELAY_ESTIMATED_DETAIL=0 で新規の推定表示を無効にできます。
* 高精細航空写真の 2×2 組がない場合は、ESA WorldCover 2021 v200 の 10 m 樹木クラス (10) を代替候補に使えます。セル中心は実測した一本ごとの位置ではありません。ローカルでは worldcover-v200/ESA_WorldCover_10m_2021_v200_N39W075_Map.tif など公式の該当タイル名で配置します。既定では未配置時に公開 COG の該当範囲を読みます。NIGHTRELAY_WORLDCOVER=local ならローカル限定、0 なら無効です。
  - © ESA WorldCover project 2021 / Contains modified Copernicus Sentinel data (2021) processed by ESA WorldCover consortium. [ESA WorldCover 10 m 2021 v200](https://doi.org/10.5281/zenodo.7254221), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). 本処理の変更点：樹木セルを抽出し、建物等を除去して簡易表示に変換。
* surface-cache-v2 は登録情報、画像、処理コード、設定、マスク、点群・土地被覆ファイルの属性を照合します。結果や JPEG が壊れた場合は再生成します。旧キャッシュの手動削除は不要です。

### 任意の多視点衛星入力

同一範囲を異なる角度から撮影し、事前に位置合わせと派生利用の許諾を確認した RGB8 GeoTIFF を 2～8 枚用意します。各画像に切り出し後の画素座標に対応する RPC が埋め込まれていること、各辺 128～2048 px、1 ファイル 12 MiB 以下。隣り合う地図タイルや同一画像の複製は不可。画像の自動購入・入手はしません。4枚以上、または撮影日を記す場合は全画像に `captureDate`（UTCのYYYY-MM-DD）が必要です。異なる年も使用でき、最新日の写真を含む3以上の独立視線で画素の構造を同じ座標・高さに対応させます。最新日の高さを上書きせず、屋根・外壁の色は最新日の元写真だけを使用します。以下は書式例です。実際の出典・利用条件・SHA-256 と撮影範囲に置き換えてください。許諾が不明な画像は登録しないでください。

satellite-rpc/17-116420-51589.json と同じフォルダーに 2 枚の画像を配置する例：

~~~json
{
  "schema": 1,
  "patch": {"z": 17, "x": 116420, "y": 51589},
  "datum": "WGS84-ellipsoid",
  "rightsConfirmed": true, "derivativesAllowed": true, "registered": true,
  "noncommercial": false,
  "source": "<出典>", "license": "<実際の許諾条件>",
  "minHeightM": 0, "maxHeightM": 60, "stepM": 2,
  "views": [
    {"file": "left.tif", "sha256": "<小文字の16進数64桁>"},
    {"file": "right.tif", "sha256": "<小文字の16進数64桁>"}
  ]
}
~~~

高さ範囲は WGS84 楕円体高のメートル値で指定します。刻みは 0.5～4 m、範囲を刻みで割った値は 4～32 です。NIGHTRELAY_NONCOMMERCIAL=0 の場合は非商用限定の入力は使いません。128×128 格子で相関・視差・曖昧さを検査し、採用された推定値のみを相対形状の補助に使います。絶対高を地盤高や衝突判定に代入しません。未登録、ハッシュ不一致、視差不足、模様が乏しい領域は既存データを優先します。

### 回帰テスト

game/tools で geodata 用 Python (NumPy、Rasterio、Shapely 2) を使い、python -B test-scene-features.py -v、node test-scene-features.mjs を実行。後者の Python は NR_TEST_PYTHON でも指定可。C++17 で test-scene-detail.cpp をコンパイルし、実行して形状・UV・範囲を確認します。node test-ue-compiler.mjs はソース接続検査です。これらは UE 本体のビルドや画面確認の代わりではありません。

<a id="scene-0369"></a>
## 0.3.69 RPC 面別外観復元

0.3.68 の satellite-rpc 入力をそのまま使います。正射化済みの地図タイルではなく、同じ建物を別角度から撮影し、各画素に対応する RPC を保持した画像が必要です。1枚ずつで見える面は変わります。北面が画像A、東面が画像Bのみに写っている場合でも、それぞれ該当する面に割り当てます。屋根や周囲に十分な共通の目印がない場合は、位置合わせが不確かな面を補完しません。

- 視差から得た高さを、輪郭・屋根形状・地表の高さと照合します。面の表裏、画像内の領域、隣棟・屋根による遮蔽、元画像の画素数、視点間の色の整合性を確認します。割当先は壁の辺と屋根の各面です。屋根の両斜面や隣棟の画素を無条件に混ぜません。
- 十分な解像と視角のある画素は一視点だけでも採用。同じ面を複数視点から確認できる部分は矛盾しない全視点（最大3枚）を融合し、食い違う部分は観測条件が明らかに優れる方を採用するか保留します。優先度は登録済み外壁写真・既存の屋根写真および測量面、RPC の再投影、従来の補完表現の順です。遮蔽や分解能不足などで観測できない部分は、他面の写真を流用せず、従来の推定表現に戻ります。
- 画像の細かな明暗差から見た目の粗さを4段階で補助推定します。コンクリート等の材質名・実際の物性を断定しません。両視点で一致度の改善が十分な場合のみ、壁の境界を固定した最大±0.8 mの表示用の緩い凹凸を適用します。既存の実測地形・建物位置・衝突判定は変更しません。
- 実行時の rpc-faces.png は1024×1024、1パッチ最大128面です。結果に rpcWalls/rpcRoof、撮影画像番号の viewMask、視点別の viewMasks、8×8 の観測マスク mask、coverage と pairCoverage を残すので、視点と未照合の部分を追跡できます。異なる撮影日の場合は `rpcGeometryEvidence.textureViewIds` がローカルの `viewMask` を登録JSONの写真番号（1始まり）へ対応づけます。生成物は surface-cache-v3 で画像のSHA-256とともに検証します。0.3.68のキャッシュを消す必要はありません。NIGHTRELAY_ESTIMATED_DETAIL=0 はこの補完も無効にします。

### 検証の再実行

- Node→Python→GeoTIFF→面ID・画像アトラス：NR_TEST_PYTHON を GeoData 用 Python にして node test-rpc-faces.mjs。
- 合成の正解データ、隣棟による遮蔽、反対側の壁、屋根形状、画像の不一致、既存写真の優先：python -B test-rpc-faces.py -v。2～3視点の模擬画像を生成して検証します。
- UE表示先と統合：test-scene-detail.cpp の C++17 テスト、node test-ue-compiler.mjs、manager/platform/test-material-graph.py。これらはビルド前の検証です。現地の画像を使った精度評価、Windows のUEビルドと見た目の評価とは別です。

## 0.3.70 処理効率と診断

面別アトラス処理で、同じ可視条件を保ちながらRGBの再投影、遮蔽バッファへの描画と入力画素数の集計を一括処理します。合成3視点の同一入力を旧版・新版で各8回比較し、色アトラスと面の割り当てのSHA-256は一致しました。処理時間の計測は試験環境でのもので、実ゲームの起動時間の測定ではありません。

入力ハッシュで一致を確認できた不適合（同一画像、視差不足、明確な仕様不適合）は、従来表現の結果と一緒に保存します。破損アトラスや一時的なI/O失敗は既存の整合性検査と再試行の対象です。開発ログの rpcStatus は supported または rejected:理由を表示します。

<a id="scene-0371"></a>
## 0.3.71 屋上構造物を屋根本体から分離

立ち上がりのある屋上、異なる色の傾斜屋根、陰側でも窓や外壁の面が分かれて見える街並みを品質基準とします。完成済みの地図・3Dビューのスクリーンショットは品質参考に限り、画像・メッシュの取り込み、抽出、同梱はしません。入力は従来と同じ許諾済みの複数視点RPC画像です。

今回は平らな屋根上の段差を対象にします。複数視点の高さ推定から基準となる平面を決め、独立した複数の観測セルが周囲より高い箇所をひとつの構造物として分離します。観測された幅・奥行き・相対高と同位置のRGBを使います。屋根の写真に構造物の色が引き伸ばされないよう、その部分の遮蔽を別に扱います。アンテナ等の細部や用途は推定しません。処理量を制限するため、近景の1パッチにつき最大36棟の候補を調べ、1棟につき最大6個を表示します。

採用条件は、近くに平らな屋根と周辺地表が確認できること、棟境界から分離できること、少なくとも4個の独立した高さセルと十分な色があることです。段差の周囲に一部欠測があっても、離れた周辺に平面が確認できる場合があります。なだらかな斜面、屋根縁、孤立点、遮蔽で判別できないものは従来の形状のままです。測量済みの屋上形状を上書きしません。

純粋な合成段差、斜面・誤形状の拒否、3視点の模擬GeoTIFFからの高さ復元と着色までを test-rpc-roof-detail.py で確認します。衛星の実写データとWindowsのゲーム画面での精度・見た目の確認は別です。

<a id="scene-0372"></a>
## 0.3.72 外壁の部分的な奥行き推定

低い視点で窓の周囲や壁の出入りが分かれて見えること、隣の壁・屋根への色のにじみがないこと、外壁と正しい屋根色が連続することが品質基準です。完成済み地図の参考画像は見た目の参照だけに使い、ピクセル・メッシュや画面の情報は取り込みません。

同じ壁面を明瞭に捉えた画像の組を選び、壁面を8×6区画に分けて、外壁の法線方向に0.4 m刻みで比較します。複数の隣接区画にまたがって2視点が一致し、移動前の面より画像のずれが小さくなる場合のみ、最大±1.2 mの局所形状を作ります。一枚のみから得た色、遮蔽が不明な箇所、孤立した形状、壁全体の位置ずれは新しい凹凸の根拠にしません。6層のサンプルは階数の意味ではありません。

受理した形状で画像を再投影し、境界の頂点は元の壁に固定します。壁のJSONに depthGrid（観測に基づく部分的な法線方向オフセット）、depthMask（候補区画）、depthViews（根拠となる視点）を保存します。表示はDepthGridの簡易補間で、実測形状や物理判定を置き換えません。見えないバルコニー裏面、ガラス反射、細い手すりなどは復元できません。CPU負荷を抑えるため、1パッチで最大18面を追加検査し、時間枠の超過時は旧来の処理に戻します。

test-rpc-wall-detail.py は3視点の既知形状を持つ模擬GeoTIFFを実際のRPCワーカーに通します。張り出しとくぼみの両方、単独視点は色のみ、平面を無根拠に変えないこと、登録面を優先することを検査します。独立正解に対する面の奥行き誤差（RMSE）はこの模擬条件で約0.63 mから約0.23 mでした。実写・Windows実機での精度やゲーム画面の検証ではありません。

<a id="scene-0373"></a>
## 0.3.73 地物の観測色と遮蔽

写真内で手前の地物と奥の壁が分離し、樹冠などの色が壁の窓列に転写されないことを基準にします。品質参考の完成3D画像はデータとして読み込まず、従来の許諾済みRPC画像だけを処理します。

同一地点のステレオで確認できた高さセルから、周りの地面より高く連続する領域を抽出します。道路や建物の範囲、建物境界にかかる領域、既存点群や測量済み地面のある場所、斜面や孤立点では新しい形状を作りません。観測できた上面をセル単位で色と高さ付きでつなぐため、L字形の欠けを四角い箱で埋めません。下側は地面に沿う表示上の推定で、樹木・設備など物体の種類は断定せず、衝突判定も変更しません。

撮影視点の奥行きマスクには、判別した地物の確認できた輪郭を使います。遮られた画素を外壁の色として使わず、色が見えている別画像を採用します。両方で隠れる範囲は従来の控えめな補完を残します。新しい形に重なる推定樹冠は抑えます。1パッチ最大16地物、最大64独立セル／地物、最大20 m程度の外周幅を上限に処理し、Unreal側は1フレームに1件ずつ表示します。

模擬の3視点GeoTIFFから既知の約5 m形状を色付きで生成する試験、L字輪郭、道路と建物の誤検出拒否、同じ壁を片側だけ遮る場合の視点別の採否を検証しています。test-rpc-street-objects.py および test-rpc-street-objects.mjs で再現できます。現地実写、実際のWindowsゲーム画面、車両等の完全な物体分類は検証・実装の対象ではありません。


<a id="scene-0374"></a>
## 0.3.74 面の継ぎ目と元色の保持

屋上と外壁について、視点の重なりで窓枠・模様が二重に見えず、撮影間の露出差があるときも、写真が切り替わる境目で色が急に変わらないことを品質基準にします。完成3Dの参考画像は見た目の基準で、画像やメッシュを入力・同梱しません。

- 遮蔽と面IDが一致する画素だけで画像を比較します。視角や元の画素数が十分な視点から面の基準写真を選び、基準写真の観測色をそのまま採用します。面の位置・壁の奥行きを比較する評価値は色の描画には使いません。
- 補助写真は視点間の露出差を複数の離れた区画で推定し、推定に使わなかった区画でも改善する場合にだけ、基準写真の明るさと色に近づけます。色味の変化と補正量には上限を設け、白飛び・黒つぶれ、写真間の強い影、位置ずれ、同じ写真の画素を補間で増やしただけのケースを補正の根拠にしません。複数画像の値は平均せず、一つずつの観測で埋めます。
- 基準写真に写らず、別の一枚にだけ十分写る領域も採用します。不一致の近傍では無理に継ぎ足さず、観測不足の画素は従来の表示へ戻します。面全体を通じて露出差を証明できないときは色合わせをしません。他の壁や屋根、登録写真、測量モデル、地物の形状、衝突判定は置き換えません。
- JSON の textureReference は基準写真番号（1〜3、選択なしは0）、exposureAdjustedViews は補正した画素を実際に使った写真のビットマスクです。従来の viewMask と pairCoverage は観測を支持する視点の情報で、画素値の平均を意味しません。

test-rpc-texture.py は模擬の同一地点を使い、露出差がある補助写真をつないだ際の色誤差、位置がずれた窓枠の二重像、異なる色や影の拒否、一視点の色、2視点の登録済みGeoTIFFと内蔵マスクから高さを復元しRPCアトラスを生成する処理を検証します。RPC屋上の補完領域で色誤差（RGB平均絶対誤差、0〜255）が約32.19から2.57、窓枠の重なり部分が約10.74から0.00でした。実写やWindows実機での精度は別途検証が必要です。


<a id="scene-0375"></a>
## 0.3.75 同じ面の模様を手掛かりにした微小位置合わせ

参考画像で外壁や屋根の模様が境界をまたいでにじまない点を品質基準とします。参考の完成3D・画像・メッシュは処理に使わず、従来どおり許諾済みRPC付き衛星画像だけを入力にします。

- 既に面IDと遮蔽の検査に通った二視点を使います。元画像の位置を0.5画素刻み、合計変位1画素以内で試し、同じ輪郭と模様の並びが合うものを探します。明るさの違いだけで候補を選ばないよう、明暗の境界の向きと強さを比較します。
- 候補を選んだ領域とは別に確保した検証領域でも、面に散らばる少なくとも3区画で改善する場合だけ使います。比較先は全候補で同じ画素集合です。模様のない面、縞が一方向の面、繰り返しで別候補も同程度の面、1視点しか十分に写らない面は動かしません。
- 基準写真には補正を掛けません。補助写真をずらした後にも、元画像の有効画素・同じ面IDと奥行きの条件を再確認します。元々見えなかった範囲を新しく見えた扱いにせず、採用できる画素の割合が落ちる場合は元の結果を優先します。壁や屋根の形状、建物の輪郭・位置、既存の測量・登録写真・衝突判定は変更しません。最大32面／近景パッチです。
- JSON の textureRegistrationPx は、採用した画像ごとの補正量を元画像の[x,y]ピクセルで記録します。補正なしの場合は未設定、個別の未補正写真はnullです。

test-rpc-registration.py は正しい投影と比較して水平・垂直に半画素ずつずれた模擬RPC画像、ずれなし、方向が不十分な模様、別の面と遮蔽マスクの拒否を検査します。内蔵マスク付きの模擬GeoTIFFを読み、高さ推定から補正済みアトラスまでを通す試験も含みます。屋上の補助写真が埋めた範囲では、真の対応画素に対するRGB平均絶対誤差（0〜255）が4.30から0.51になり、基準写真の画素値は変更されませんでした。実際の衛星写真またはWindows実機の見た目は別途検証が必要です。


<a id="scene-0376"></a>
## 0.3.76 屋上・外壁の輪郭をまたぐ混色を抑制

参考の完成3Dは、屋根と外壁、手前の樹冠などの色が境界を越えてにじまないことの品質基準です。参考画像は素材化せず、従来どおり利用許諾のあるRPC画像だけを処理します。

- 以前は投影点の周囲の面IDと奥行きを確認していましたが、写真と遮蔽バッファの解像度が異なる場合は、RGB補間に使う元画素がその外側まで広がることがありました。今版では、元画像の画素ごとの参照範囲を遮蔽バッファへ変換し、同じ面ID・合う奥行きの範囲だけから色を取ります。外壁と屋根、ひとつの屋根の別の斜面、手前の地物は別扱いです。
- 正常な面の内側では従来どおり色を補間します。輪郭では、補間の重みの過半が安全な元画素にあれば、その元画素だけを使います。それでも不確かなときは、同じ場所が見える別の写真に切り替えます。明確な観測がなければ従来の補完表現に戻します。一枚にだけ写った面は、十分な範囲が観測されていれば引き続き使います。
- 補助写真を微小にずらした場合にも、採用前に参照範囲を再確認します。写真に含まれるすべての樹木や設備を画像から新たに識別する機能ではありません。既存の登録写真、建物の形・位置、実測モデルや衝突判定は変更しません。

test-rpc-boundary.py は、元画像と遮蔽バッファを異なる解像度にし、別面・遮蔽・奥行き差で境界を区別します。2視点の合成では輪郭のRGB平均絶対誤差（0〜255）が43.61から0.00になり、面の内側の色は変化しませんでした。一視点で安全な画素が不足する部分は未観測として既存の補完色を使うことも検査します。実際の衛星画像やWindows実機での見え方は未検証です。
