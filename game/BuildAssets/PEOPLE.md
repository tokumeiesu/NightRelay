# Night Relay の人物データ

近距離の顔の元データには [MakeHuman Community / MPFB のコア素材](https://github.com/makehumancommunity/mpfb2/tree/30c159e4632ce72a6c0c6ec9650987cf432608cc/src/mpfb/data) を使用しています。素材の公開条件は [CC0](https://static.makehumancommunity.org/about/license.html) です。元のプログラムコードは含みません。

NRPortraitData.h は base.obj の頭部だけを切り出し、macrodetails の成人・高齢者の12種類の形状を適用したものです。目の中心をそろえてセンチメートルに変換し、0.01cm 単位で格納します。ドレスアップ、髪、目、肌の色、眼鏡、服、装備、体の動きは実行時に生成します。実在の人物やプレイヤーの顔写真は使いません。

取得元の固定リビジョンは 30c159e4632ce72a6c0c6ec9650987cf432608cc です。再生成する場合は同リビジョンの src/mpfb/data/3dobjs/base.obj と src/mpfb/data/targets/macrodetails/ の成人および高齢者の .target.gz を同じ作業フォルダーに用意し、そこで Node.js から prepare-portraits.mjs を実行します。第1引数で出力ファイルを指定します。通常のゲーム起動・ビルドでは外部への取得は発生しません。
