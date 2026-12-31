# 地域データの操作ガイド

0.3.480 以降は[地域資料とローカル表示の手順](../NIGHTRELAY-0480.md)に従って、マネージャーの「操作」から変換ツールの実行、地形つきの書き出し、配信、停止ができます。

通常はマネージャーの「地域データの取得・取り込み」を使用します。上位の資料が局所的な場合も、範囲外の建物や標高は下位の資料で補います。[取得元一覧](open-sources.json) には地物の種類、参照範囲、各配布元のページを記載しています。

## 手元のファイルを使う

- CityGML、CityJSON、GeoJSON、GeoJSONL、GeoPackage、FileGDB、Shapefile、GeoParquet、OSM PBF、LAS/LAZ、GeoTIFF、HGT、OBJ、FBX、glTF/GLB、DXF、3D Tiles に読込経路があります。ファイルのバージョン、圧縮形式、属性や座標情報によって読み込める範囲が変わります。
- glTF のバッファと画像、OBJ の材質はモデルと同じフォルダー以下にまとめます。3D Tiles は tileset.json のあるディレクトリ、FileGDB は .gdb ディレクトリを選びます。CityGML や地理データの ZIP には形式と展開容量の制限があります。
- 国や地方の測量座標は資料にある EPSG コードを指定します。ローカル座標は軸の向きと倍率を適用後、原点の X,Y,Z を加えてから地理座標へ変換します。原点の区切りはカンマです。標高基準と取得年は元資料の値を使います。基準が不明な標高の高さ合わせは近似です。
- ファイルは `Data/World/open-earth-v1/imports/<取得元ID>` に登録されます。複数の資料をまとめて登録するときは、直下の `sources.json` の files 配列に追記します。登録済みの内容は残します。次は例です。

```json
{
  "files": [
    {
      "path": "local/blocks.gml",
      "role": "buildings",
      "crs": "EPSG:6697",
      "lod": 2,
      "year": 2024,
      "bounds": [129.83, 32.70, 129.93, 32.82],
      "attribution": "配布元が指定した出典",
      "license": "資料に記載された利用条件"
    }
  ]
}
```

bounds は西、南、東、北です。各ファイルで分かっている項目だけを指定し、自動判別できる LOD や座標系は省略できます。韓国とシンガポールは利用条件を確認した一般公開資料に限り、出典、ライセンスと open が必要です。

## コマンド操作

以下は NightRelay のインストール先を起点にした PowerShell の例です。地域データは実行用ビルドと独立して保存されます。

```powershell
$root = Join-Path $HOME 'Documents\NightRelay'
$active = Get-Content -LiteralPath (Join-Path $root 'active.json') -Raw | ConvertFrom-Json
$nrNode = Join-Path $root 'SDK\node\node.exe'
$atlas = Join-Path $root ("History\Versions\" + $active.id + "\game\tools\open-tools.mjs")
$world = Join-Path $root 'Data\World'
& $nrNode $atlas list
& $nrNode $atlas acquire --world $world --lat 32.7503 --lon 129.8779 --radius 0 --mb 250
& $nrNode $atlas report --world $world --lat 32.7503 --lon 129.8779
```

- `acquire` の `--radius` は 0、1、2 の順に中心、3×3、5×5 です。`--sources plateau,osm` のように対象を指定できます。`--mb` と `--seconds` は追加の地域資料ワーカーに対する区画ごとの上限です。既存の Overture・OSM 処理には別の上限があります。
- `--local` は登録ファイル、`--offline` は保存済み資料も使用します。`--force` で取得履歴による見送りを解除します。取得不能の場合も保存済みの形状を使います。
- `add --world $world --source plateau --input "D:\maps\buildings.gml" --role buildings` は資料を登録します。緯度経度も渡すと登録後に合成します。コマンドからは `--origin`、`--scale`、`--axis`、`--crs`、`--lod`、`--year`、`--layer`、`--bounds`、`--resolution`、`--datum`、`--license`、`--attribution` も渡せます。
- 自動取得の設定には環境変数 `NIGHTRELAY_OPEN_EARTH` を使えます。`offline` はキャッシュ利用、`local` は登録済みファイルの処理、`off` は追加階層の停止です。通常は未設定で使用します。
- `Data/World/open-earth-v1/tiles/14-X-Y/` の sources.json に取得元・試行・保留理由、atlas.json に地物と参照情報、マネージャーで作成した composition.json に合成結果を保存します。表面形状は models 以下に分けて保存します。

## 外部ツールと連携する

外部ツールは別途インストールされたローカル実行ファイルを指定して使う任意機能です。設定ファイルや地図に書かれたコマンドは実行しません。

| コマンド | 入力と設定 |
| --- | --- |
| plateau | PLATEAU GIS Converter の nusamai 実行ファイルを NIGHTRELAY_NUSAMAI に指定。CityGML を最大 LOD で 3D Tiles に変換して登録します。 |
| osm2world | NIGHTRELAY_OSM2WORLD に OSM2World の実行ファイルまたは JAR、JAR の場合は NIGHTRELAY_JAVA に Java を指定。OSM または PBF と投影座標系、原点を渡します。旧版の呼び出しには --legacy を指定します。 |
| blender | NIGHTRELAY_BLENDER に Blender を指定。BlenderGIS / Blosm の地理参照付き .blend を --source とともに渡し、メッシュを CityJSON の列に変換します。 |

いずれも `--input` と `--world` を指定します。自動取得と通常のファイル取り込みには外部変換ツールは不要です。

## ローカルで 3D Tiles を表示する

```powershell
& $nrNode $atlas export --world $world --lat 32.7503 --lon 129.8779 --radius 0
```

出力された directory を次のコマンドの入力に指定します。標高データのない建物には仮の地盤高を使い、件数を estimatedGround に表示します。出力の標高に補正が必要な場合は `--height-offset` でメートル単位の加算値を指定します。

```powershell
& $nrNode $atlas serve --input 'D:\maps\tiles'
```

配信中だけ [ローカルの tileset.json](http://127.0.0.1:47839/tiles/tileset.json) を Cesium Native、Cesium for Unreal / Unity の URL 入力へ指定できます。サーバーは同じコンピューターからの読み出し専用です。既存のローカル .3dtiles ファイルも指定できます。停止は Ctrl+C です。標準出力は地域の選定済み建物を対象とし、航空写真や人物のモデルは含みません。

地形を含む街全体を書き出す場合は次のように指定します。

```powershell
& $nrNode $atlas export --world $world --lat 32.7503 --lon 129.8779 --radius 0 --with-ground
```

地形資料のある範囲では、tileset.json が街と地形をまとめて参照します。建物と構造物は city.json、地形は terrain/tileset.json です。地形の高さを細かく取得できる地域では複数段階の詳細度を持ちます。準備できた出力にある .nr-view は、この PC のマネージャーが使う対応区画と開始地点です。このファイルに配信先や実行コマンドは記録しません。配信は端末内の読み取り専用で、マネージャー起動中だけ有効です。
