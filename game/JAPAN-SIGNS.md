# 日本の道路標識

ゲームは地図上の標識地点と道路の方向指定を優先します。標識の情報が少ない場所では、道路の接続、カーブ、進入できる車種、駐車規制、踏切や施設の位置を使って補います。同じ方向の標識が重なる場合は、地図に明記されたものを優先します。推定配置を含むため、実際の交通規制の確認には使えません。

## 個別の図柄

[図柄の一覧](tools/jp-sign-sheets.mjs) には、提供資料の図柄ごとのキー、元画像内の範囲、板の輪郭、見本の地名等が入っています。[配置処理](tools/jp-road-signs.mjs) でキーと地図の属性を対応付けます。標識番号は国土交通省の[道路標識一覧](https://www.mlit.go.jp/road/sign/sign/douro/ichiran.pdf) と[四国地方整備局の一覧](https://www.skr.mlit.go.jp/road/hyousiki/h_annai/roadsign/files/dourohyousikiichiran.pdf) を参照しています。ドット以降の図柄選択子はゲーム内の指定です。

| 地図の属性 | ゲーム内の扱い |
| --- | --- |
| `traffic_sign=JP:323[50]` | 最高速度 50。収録図柄にない数値は文字で表示 |
| `traffic_sign=JP:321[3.3]` | 高さ制限 3.3 m |
| `traffic_sign=JP:330-B,JP:508` | 止まれと通学路の補助板 |
| `traffic_sign=JP:201-B` と `traffic_sign:variant=left` | 左側に枝道がある交差点 |
| `traffic_sign=JP:311-D.L` | 左折の指定 |
| `traffic_sign=JP:118-3[E1]` | 高速道路番号 E1 |
| `traffic_sign=JP:124-B` | バスのりばへの横型案内 |
| `traffic_sign=JP:327-7.LEFT-THROUGH` | 左折・直進の車線別案内 |
| `traffic_sign:direction=forward` | 道路の座標順に進む車に向ける。逆向きには `backward` を指定 |
| `traffic_sign:forward` と `traffic_sign:backward` | 各方向の標識を別に指定 |

主標識のほかに `traffic_sign:2`、`traffic_sign:3`、`traffic_sign:supplementary` を使用できます。同一キーの重複を省き、1 本の支柱につき最大 3 枚を表示します。

## 案内板と見本

通常の案内板には `destination`、`destination:en`、`destination:ref`、`destination:distance`、`ref`、`name:ja` などを使います。見本に書かれた地名や距離を無関係な道路に流用しないようにしています。

地図製作者が提供資料と同じ案内板をそのまま置く場合は、国内の地点に `nightrelay:face` を指定できます。`105-A.REF` は路線番号入りの方面案内、`121-A.COMPACT` はエレベーター案内の小型図柄です。`SMART.ENTRY`、`SMART.EXIT`、`SMART.SA` はスマート IC 関連、`FREE` と `TOLL` は料金区間、`CHAIN` はチェーン着脱場、`CHEVRON` は視線誘導、`RAIN` は雨量規制です。この指定には `JP:` を付けず、一覧と同じ大文字・記号を使います。見本の文字も含めて固定されます。

## ローカル地図への入力

道路設備データの保存先にある `road-fixture-inputs-v1/14-x-y.geojson` で、x と y はズーム 14 のタイル番号です。このファイルは当該タイルの元データとして扱われるため、同じ区画の道路や他の設備も含めます。既存キャッシュは更新時に切り替わります。

次は道路上の Point の properties に指定する例です。実際の向きが分かる場合は、道路の座標順に依存しない方位角も指定できます。

```json
{
  "addr:country": "JP",
  "traffic_sign": "JP:330-B",
  "traffic_sign:supplementary": "JP:508",
  "traffic_sign:direction": "forward"
}
```
