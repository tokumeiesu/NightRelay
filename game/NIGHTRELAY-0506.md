# Night Relay 0.3.506　地域別の地物と立体モデル

ゲーム内で地域を読み込むと、既存の地図を先に使い、利用可能な公開資料をバックグラウンドで探します。ネットワークのない環境では取得済みの資料を使います。取得範囲やモデルの精度は公開状況によって変わります。

- [PLATEAU 配信サービス](https://docs.plateauview.mlit.go.jp/datasets/3d-tiles/) の自治体・都道府県ごとの配信先を読みます。建物では LOD4 から下位の資料まで順に候補に含め、屋内資料は別に扱います。東京の全建物に LOD4 があるという意味ではありません。
- 外壁の立体形状、測定された高さ、輪郭の順に重複を整理します。道路や鉄道、トンネル、水域、地形はそれぞれ別に取得します。道路では既存の接続関係を残して幅などを補い、地形は標高のある地点ごとに細かい資料を優先します。
- [ニューヨーク市の建物](https://data.cityofnewyork.us/City-Government/Building-Footprints/5zhs-2jue)、[パリ市の建物](https://opendata.paris.fr/explore/assets/volumesbatisparis/)、[バンクーバー市の2015年の輪郭](https://opendata.vancouver.ca/explore/dataset/building-footprints-2015/) を対象地域の候補に加えました。階数のみを持つ場所や平面図には実測高を付与しません。
- 韓国のように自治体資料を匿名で取得できない地域でも、利用できる世界共通の公開データとローカルの登録資料を使います。認証が必要な資料を自動で取得することはありません。

## 自動選択と優先設定

設定は任意です。ワールドの `open-earth-v1/selection.json` に既存の提供元 ID を指定すると、その種類の資料が実際にある範囲だけ、先に採用します。指定のない地物や未収録の範囲は自動選択を続けます。範囲は西、南、東、北の順で書き、読み込み区画ごとに適用されます。

```json
{
  "schema": 1,
  "prefer": {"terrain": ["swissalti3d", "usgs-3dep"]},
  "areas": [
    {
      "bbox": [139.5, 35.4, 140.0, 35.9],
      "prefer": {
        "buildings": ["plateau"],
        "roads": ["osm", "plateau"],
        "bridges": ["plateau", "osm"]
      }
    }
  ]
}
```

選べる提供元は [open-sources.json](tools/open-sources.json) に記載しています。`open-earth-v1/tiles/14-X-Y/sources.json` の `coverage` に、取り込み時の地物別件数、モデル件数、LOD の内訳と標高解像度を残します。画面内の表示数はカメラの位置や表示距離で変わります。

[地図の更新](NIGHTRELAY-0505.md) ／ [射撃・乗車・川岸の変更](NIGHTRELAY-0503.md) ／ [戦闘と持ち物の操作](NIGHTRELAY-0496.md)
